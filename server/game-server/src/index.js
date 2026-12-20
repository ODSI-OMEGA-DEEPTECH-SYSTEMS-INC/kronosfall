// ─────────────────────────────────────────────────────────────────────────────
// DARKNET — CYBER STATION (game server)
// Auth (JWT) + premium store (gems) + Stripe (real payments) + inventory +
// real-time synchronization (authenticated WebSocket) + room matchmaking.
//
// Payments: the ONLY source of truth for crediting gems is the signed Stripe
// webhook (checkout.session.completed / checkout.session.async_payment_succeeded)
// with payment_status === "paid". The client NEVER credits gems directly.
// Webhook processing is idempotent via a UNIQUE index on (provider, provider_ref).
//
// Environment variables:
//   PORT                 HTTP/WS port (default 9000)
//   JWT_SECRET           JWT signing secret (required in docker-compose; in dev
//                        a random per-boot secret is generated if unset)
//   STRIPE_SECRET_KEY    enables real Stripe Checkout sessions
//   STRIPE_WEBHOOK_SECRET verifies Stripe webhook signatures
//   PUBLIC_URL           base URL for Checkout success/cancel redirects
//                        (default http://localhost:8080, public gateway port)
//   DATABASE_URL         enables Postgres persistence (fail-fast if unreachable;
//                        unset/empty runs in volatile memory mode for local dev)
//   ALLOW_DEV_GRANT=1    enables POST /store/dev-grant-gems (local tests ONLY)
// ─────────────────────────────────────────────────────────────────────────────
import express from "express";
import { WebSocketServer } from "ws";
import http from "http";
import jwt from "jsonwebtoken";
import crypto from "crypto";
import bcrypt from "bcryptjs";

const PORT = process.env.PORT || 9000;

// Without JWT_SECRET, generate a random secret per boot. Never use a fixed
// default: a known "dev-secret" would allow forging tokens for any player.
const JWT_SECRET = process.env.JWT_SECRET || crypto.randomBytes(48).toString("hex");
if (!process.env.JWT_SECRET) {
  console.warn(
    "[auth] JWT_SECRET not set — generated a random secret for this run. " +
      "Restarting the server invalidates existing tokens. Set JWT_SECRET in production."
  );
}

// Default: public nginx gateway port (8080), NOT the internal app port (9000).
const PUBLIC_URL = process.env.PUBLIC_URL || "http://localhost:8080";

const BCRYPT_ROUNDS = 12;
const DUMMY_HASH = await bcrypt.hash("dummy-timing-defense-password", BCRYPT_ROUNDS);
const XP_BOOST_DURATION_MS = 7 * 24 * 3600 * 1000;
const DEFAULT_INV_SLOTS = 20;

// ── Input sanitization (never trust the client) ──────────────────────────────
const cleanName = (s) =>
  String(s ?? "").replace(/[^\x20-\x7e]/g, "").trim().slice(0, 24) || "Operator";

const clamp = (n, lo, hi) => Math.min(hi, Math.max(lo, n));

const coord = (v) => {
  const n = Number(v);
  return Number.isFinite(n) ? clamp(Math.round(n * 10) / 10, -100000, 100000) : 0;
};

const uint = (v, lo = 0, hi = 0xffffffff) => {
  const n = Number.isInteger(v) ? v : parseInt(String(v), 10);
  return Number.isInteger(n) && n >= lo && n <= hi ? n : lo;
};

function isValidEmail(s) {
  const str = String(s);
  return str.length <= 254 && /^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(str);
}

function extractBearerToken(authHeader) {
  if (typeof authHeader !== "string") return null;
  const match = authHeader.match(/^Bearer\s+(.+)$/i);
  if (!match) return null;
  const token = match[1].trim();
  return token || null;
}

const asyncHandler = (fn) => (req, res, next) =>
  Promise.resolve(fn(req, res, next)).catch(next);

// ── Simple in-memory rate limit (fixed window per IP+path, bounded map) ──────
const RATE_LIMIT_MAX_KEYS = 20_000;
const rateHits = new Map();

function rateLimit(ms, max) {
  return (req, res, next) => {
    const key = `${req.ip || req.socket.remoteAddress || "?"}:${req.path}`;
    const now = Date.now();
    let entry = rateHits.get(key);
    if (!entry || now - entry.t > ms) {
      if (!entry && rateHits.size >= RATE_LIMIT_MAX_KEYS) {
        const oldestKey = rateHits.keys().next().value;
        rateHits.delete(oldestKey);
      }
      entry = { t: now, n: 0, ms };
      rateHits.set(key, entry);
    }
    entry.n++;
    if (entry.n > max) {
      return res.status(429).json({ error: "too_many_requests" });
    }
    next();
  };
}

setInterval(() => {
  const now = Date.now();
  for (const [k, v] of rateHits) {
    if (now - v.t > (v.ms || 60_000)) rateHits.delete(k);
  }
}, 60_000).unref();

// ── Stripe (dynamically loaded only when key is configured) ──────────────────
let stripe = null;
if (process.env.STRIPE_SECRET_KEY) {
  try {
    const Stripe = (await import("stripe")).default;
    stripe = new Stripe(process.env.STRIPE_SECRET_KEY);
    console.log("[stripe] enabled (real payments)");
  } catch (err) {
    console.warn("[stripe] package missing — run 'npm install'. Real payments disabled:", err.message);
  }
} else {
  console.log("[stripe] STRIPE_SECRET_KEY unset — dev mode (no real charges)");
}

// ── Postgres (fail-fast when DATABASE_URL is configured) ─────────────────────
let pool = null;

async function initPostgres(connectionString) {
  const pg = await import("pg");
  const maxAttempts = 5;
  const retryDelayMs = 1500;

  for (let attempt = 1; attempt <= maxAttempts; attempt++) {
    let candidate = null;
    try {
      candidate = new pg.default.Pool({ connectionString });
      // Single source of truth for DDL (runs idempotently on every boot).
      await candidate.query(`CREATE TABLE IF NOT EXISTS accounts (
        id TEXT PRIMARY KEY,
        name TEXT NOT NULL,
        email TEXT NOT NULL UNIQUE,
        pass_hash TEXT NOT NULL,
        gems INTEGER NOT NULL DEFAULT 0,
        inv_slots INTEGER NOT NULL DEFAULT ${DEFAULT_INV_SLOTS},
        xp_boost_until BIGINT NOT NULL DEFAULT 0,
        created_at TIMESTAMPTZ NOT NULL DEFAULT now()
      )`);
      await candidate.query(
        `ALTER TABLE accounts ADD COLUMN IF NOT EXISTS inv_slots INT NOT NULL DEFAULT ${DEFAULT_INV_SLOTS}`
      );
      await candidate.query(
        `ALTER TABLE accounts ADD COLUMN IF NOT EXISTS xp_boost_until BIGINT NOT NULL DEFAULT 0`
      );

      await candidate.query(`CREATE TABLE IF NOT EXISTS inventory (
        id BIGSERIAL PRIMARY KEY,
        account TEXT REFERENCES accounts(id),
        item_id TEXT NOT NULL,
        qty INTEGER NOT NULL DEFAULT 1
      )`);
      // Idempotent migration: consolidate legacy one-row-per-item inventory rows.
      await candidate.query(`UPDATE inventory i SET qty = s.total FROM (
        SELECT account, item_id, COUNT(*)::int AS total
        FROM inventory GROUP BY account, item_id) s
        WHERE i.account = s.account AND i.item_id = s.item_id`);
      await candidate.query(`DELETE FROM inventory a USING inventory b
        WHERE a.account = b.account AND a.item_id = b.item_id AND a.id > b.id`);
      await candidate.query(`CREATE UNIQUE INDEX IF NOT EXISTS inventory_account_item_uq
        ON inventory (account, item_id)`);

      await candidate.query(`CREATE TABLE IF NOT EXISTS transactions (
        id BIGSERIAL PRIMARY KEY,
        account TEXT REFERENCES accounts(id),
        provider TEXT NOT NULL,
        provider_ref TEXT NOT NULL,
        pack_id TEXT NOT NULL,
        amount_cents INTEGER NOT NULL,
        currency TEXT NOT NULL DEFAULT 'BRL',
        status TEXT NOT NULL DEFAULT 'pending',
        created_at TIMESTAMPTZ NOT NULL DEFAULT now()
      )`);
      await candidate.query(`CREATE UNIQUE INDEX IF NOT EXISTS transactions_provider_ref_uidx
        ON transactions (provider, provider_ref)`);

      await candidate.query(`CREATE TABLE IF NOT EXISTS progress (
        account TEXT PRIMARY KEY REFERENCES accounts(id),
        level INTEGER NOT NULL DEFAULT 1,
        credits INTEGER NOT NULL DEFAULT 0,
        char_class INTEGER NOT NULL DEFAULT 0,
        save_json JSONB
      )`);

      await candidate.query(`CREATE TABLE IF NOT EXISTS leaderboard (
        id SERIAL PRIMARY KEY,
        account TEXT NOT NULL,
        name TEXT NOT NULL,
        run_date TEXT NOT NULL,
        mode INTEGER NOT NULL,
        wave INTEGER NOT NULL,
        kills INTEGER NOT NULL,
        score INTEGER NOT NULL,
        created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
      )`);
      await candidate.query(`CREATE INDEX IF NOT EXISTS leaderboard_daily_idx
        ON leaderboard (run_date, mode, score DESC)`);

      // Safely remove legacy orphan accounts without email/pass_hash inside a
      // transaction after deleting any referencing child rows (FK-safe).
      const client = await candidate.connect();
      try {
        await client.query("BEGIN");
        const orphanSql = "SELECT id FROM accounts WHERE email IS NULL OR pass_hash IS NULL";
        await client.query(`DELETE FROM inventory WHERE account IN (${orphanSql})`);
        await client.query(`DELETE FROM transactions WHERE account IN (${orphanSql})`);
        await client.query(`DELETE FROM progress WHERE account IN (${orphanSql})`);
        await client.query(`DELETE FROM accounts WHERE email IS NULL OR pass_hash IS NULL`);
        await client.query("COMMIT");
      } catch (err) {
        try { await client.query("ROLLBACK"); } catch { /* ignore */ }
        throw err;
      } finally {
        client.release();
      }

      console.log("[db] Postgres connected (schema verified)");
      return candidate;
    } catch (err) {
      if (candidate) {
        try { await candidate.end(); } catch { /* ignore */ }
      }
      console.error(`[db] Postgres init attempt ${attempt}/${maxAttempts} failed:`, err.message);
      if (attempt === maxAttempts) throw err;
      await new Promise((resolve) => setTimeout(resolve, retryDelayMs));
    }
  }
}

if (process.env.DATABASE_URL) {
  try {
    pool = await initPostgres(process.env.DATABASE_URL);
  } catch (err) {
    console.error("[db] Fatal: DATABASE_URL is set but Postgres initialization failed:", err.message);
    process.exit(1);
  }
} else {
  console.log("[db] DATABASE_URL unset — running in volatile memory mode");
}

const memPlayers = new Map(); // dev-only in-memory fallback

function formatPlayer(p) {
  const invSlots = Number.isInteger(Number(p.inv_slots))
    ? Number(p.inv_slots)
    : DEFAULT_INV_SLOTS;
  const xpBoostUntil = Number(p.xp_boost_until) || 0;
  return {
    id: p.id,
    name: p.name,
    email: p.email,
    gems: Number(p.gems) || 0,
    inventory: Array.isArray(p.inventory) ? [...p.inventory] : [],
    invSlots,
    xpBoostUntil,
    xpBoostActive: xpBoostUntil > Date.now(),
  };
}

async function getPlayer(id) {
  if (pool) {
    const acc = await pool.query(
      "SELECT id, name, email, gems, inv_slots, xp_boost_until FROM accounts WHERE id = $1",
      [id]
    );
    if (!acc.rows.length) return null;
    const inv = await pool.query("SELECT item_id, qty FROM inventory WHERE account = $1", [id]);
    const row = acc.rows[0];
    const inventory = [];
    for (const r of inv.rows) {
      for (let i = 0; i < r.qty; i++) inventory.push(r.item_id);
    }
    return formatPlayer({ ...row, inventory });
  }
  const p = memPlayers.get(id);
  if (!p) return null;
  // Never expose pass_hash in authenticated responses.
  return formatPlayer(p);
}

async function savePlayer(p) {
  if (pool) {
    const client = await pool.connect();
    try {
      await client.query("BEGIN");
      const invSlots = p.inv_slots !== undefined ? p.inv_slots : DEFAULT_INV_SLOTS;
      const xpBoostUntil = p.xp_boost_until !== undefined ? p.xp_boost_until : 0;
      const upd = await client.query(
        "UPDATE accounts SET name = $2, gems = $3, inv_slots = $4, xp_boost_until = $5 WHERE id = $1",
        [p.id, p.name, p.gems, invSlots, xpBoostUntil]
      );
      if (!upd.rowCount) {
        await client.query("ROLLBACK");
        return false;
      }
      const counts = {};
      for (const itemId of p.inventory || []) counts[itemId] = (counts[itemId] || 0) + 1;
      const itemIds = Object.keys(counts);
      await client.query(
        "DELETE FROM inventory WHERE account = $1 AND item_id <> ALL($2::text[])",
        [p.id, itemIds]
      );
      for (const itemId of itemIds) {
        await client.query(
          `INSERT INTO inventory (account, item_id, qty) VALUES ($1, $2, $3)
           ON CONFLICT (account, item_id) DO UPDATE SET qty = EXCLUDED.qty`,
          [p.id, itemId, counts[itemId]]
        );
      }
      await client.query("COMMIT");
      return true;
    } catch (err) {
      try { await client.query("ROLLBACK"); } catch { /* ignore */ }
      throw err;
    } finally {
      client.release();
    }
  }

  const existing = memPlayers.get(p.id);
  if (!existing) return false;
  // Merge into existing record so email and pass_hash are NEVER wiped.
  memPlayers.set(p.id, {
    ...existing,
    name: p.name !== undefined ? p.name : existing.name,
    gems: p.gems !== undefined ? p.gems : existing.gems,
    inventory: Array.isArray(p.inventory) ? [...p.inventory] : existing.inventory,
    inv_slots: p.inv_slots !== undefined ? p.inv_slots : (existing.inv_slots ?? DEFAULT_INV_SLOTS),
    xp_boost_until: p.xp_boost_until !== undefined ? p.xp_boost_until : (existing.xp_boost_until ?? 0),
  });
  return true;
}

const memProgress = new Map();
const LEADERBOARD_MEM_MAX = 2000;
const memLeaderboard = [];
let memLeaderboardSeq = 1;

const todayUtc = () => new Date().toISOString().slice(0, 10);

function isValidDateStr(s) {
  if (typeof s !== "string" || !/^\d{4}-\d{2}-\d{2}$/.test(s)) return false;
  const d = new Date(`${s}T00:00:00.000Z`);
  return !Number.isNaN(d.getTime()) && d.toISOString().slice(0, 10) === s;
}

function parseStrictInt(v, lo, hi) {
  if (typeof v !== "number" || !Number.isInteger(v)) return null;
  if (v < lo || v > hi) return null;
  return v;
}

function parseQueryInt(v, lo, hi) {
  if (typeof v !== "string" || !/^\d+$/.test(v)) return null;
  const n = Number.parseInt(v, 10);
  if (!Number.isInteger(n) || n < lo || n > hi) return null;
  return n;
}

async function getPlayerProgress(accountId) {
  if (pool) {
    const res = await pool.query(
      "SELECT level, credits, char_class, save_json FROM progress WHERE account = $1",
      [accountId]
    );
    if (res.rows.length > 0) {
      const row = res.rows[0];
      return {
        account: accountId,
        level: row.level,
        credits: row.credits,
        char_class: row.char_class,
        save_json: row.save_json,
      };
    }
  } else if (memProgress.has(accountId)) {
    return memProgress.get(accountId);
  }
  return {
    account: accountId,
    level: 1,
    credits: 0,
    char_class: 0,
    save_json: {},
  };
}

async function savePlayerProgress(accountId, data) {
  const level = uint(data.level, 1, 9999);
  const credits = uint(data.credits, 0, 2000000000);
  const charClass = uint(data.char_class, 0, 63);
  let saveJson = {};
  if (data.save_json && typeof data.save_json === "object" && !Array.isArray(data.save_json)) {
    const s = JSON.stringify(data.save_json);
    if (s.length <= 100000) saveJson = data.save_json;
    else console.warn("[progress] save_json exceeds 100KB — ignored");
  } else if (typeof data.save_json === "string" && data.save_json.length <= 100000) {
    try {
      const parsed = JSON.parse(data.save_json);
      if (parsed && typeof parsed === "object" && !Array.isArray(parsed)) {
        saveJson = parsed;
      }
    } catch {
      /* invalid JSON falls back to {} */
    }
  }

  if (pool) {
    await pool.query(
      `INSERT INTO progress (account, level, credits, char_class, save_json)
       VALUES ($1, $2, $3, $4, $5)
       ON CONFLICT (account)
       DO UPDATE SET level = EXCLUDED.level, credits = EXCLUDED.credits,
                     char_class = EXCLUDED.char_class, save_json = EXCLUDED.save_json`,
      [accountId, level, credits, charClass, saveJson]
    );
  } else {
    memProgress.set(accountId, {
      account: accountId,
      level,
      credits,
      char_class: charClass,
      save_json: saveJson,
    });
  }
}

async function creditGems(userId, amount) {
  if (!Number.isInteger(amount) || amount < 0) return null;
  if (pool) {
    const upd = await pool.query(
      "UPDATE accounts SET gems = gems + $1 WHERE id = $2 RETURNING gems",
      [amount, userId]
    );
    if (!upd.rows.length) return null;
    const total = Number(upd.rows[0].gems);
    console.log(`[gems] +${amount} -> ${userId} (total ${total})`);
    return total;
  }
  const rec = memPlayers.get(userId);
  if (!rec) return null;
  rec.gems += amount;
  console.log(`[gems] +${amount} -> ${userId} (total ${rec.gems})`);
  return rec.gems;
}

const app = express();
// Behind nginx gateway, trust the first proxy hop for accurate client IPs.
app.set("trust proxy", 1);

// ── Store catalog ────────────────────────────────────────────────────────────
const STORE = {
  gemPacks: [
    { id: "gems_100",  gems: 100,  priceBRL: 4.90 },
    { id: "gems_550",  gems: 550,  priceBRL: 19.90 },
    { id: "gems_1200", gems: 1200, priceBRL: 39.90 },
    { id: "gems_3500", gems: 3500, priceBRL: 99.90 },
  ],
  items: [
    { id: "skin_neon",     name: "Neon Skin",          gems: 250, type: "cosmetic" },
    { id: "skin_dragon",   name: "Dragon Skin",        gems: 600, type: "cosmetic" },
    { id: "pet_drone",     name: "Pet Drone",          gems: 400, type: "cosmetic" },
    { id: "boost_xp_7d",   name: "XP Boost 7 Days",    gems: 300, type: "boost" },
    { id: "inv_slots_20",  name: "+20 Inventory Slots", gems: 200, type: "account" },
  ],
};

const server = http.createServer(app);

// FIFO-bounded in-memory webhook deduplication cache (used when pool is null).
const WEBHOOK_SEEN_MAX = 5000;
const webhookSeen = new Set();
function markWebhookSeen(ref) {
  if (webhookSeen.has(ref)) return;
  webhookSeen.add(ref);
  if (webhookSeen.size > WEBHOOK_SEEN_MAX) {
    const oldest = webhookSeen.values().next().value;
    webhookSeen.delete(oldest);
  }
}

// IMPORTANT: Stripe webhook requires the RAW request body to verify signatures,
// so it must be registered BEFORE express.json().
app.post(
  "/store/webhook",
  express.raw({ type: "*/*", limit: "256kb" }),
  asyncHandler(async (req, res) => {
    let event;
    if (stripe && process.env.STRIPE_WEBHOOK_SECRET) {
      try {
        event = stripe.webhooks.constructEvent(
          req.body,
          req.headers["stripe-signature"],
          process.env.STRIPE_WEBHOOK_SECRET
        );
      } catch (err) {
        console.warn("[webhook] invalid signature:", err.message);
        return res.status(400).send(`Webhook Error: ${err.message}`);
      }
    } else {
      // Refuse webhooks when Stripe verification is not configured.
      return res.status(400).json({ error: "webhook_not_configured" });
    }

    if (
      event.type !== "checkout.session.completed" &&
      event.type !== "checkout.session.async_payment_succeeded"
    ) {
      return res.status(200).json({ received: true, ignored: true });
    }

    const obj = event.data && event.data.object ? event.data.object : {};
    if (obj.payment_status !== "paid") {
      return res.status(200).json({ received: true, ignored: true });
    }

    const meta = obj.metadata || {};
    const userId = typeof meta.userId === "string" ? meta.userId.trim() : "";
    const ref = typeof obj.id === "string" ? obj.id.trim() : "";
    const packId = typeof meta.packId === "string" ? meta.packId.trim() : "";

    if (!userId || !ref) {
      return res.status(400).json({ error: "invalid_webhook_metadata" });
    }

    let gems = 0;
    let resolvedPackId = packId;
    if (packId) {
      const pack = STORE.gemPacks.find((pk) => pk.id === packId);
      if (!pack) {
        console.warn(`[webhook] unknown packId '${packId}' for ref ${ref}`);
        return res.status(400).json({ error: "invalid_pack" });
      }
      gems = pack.gems;
    } else {
      const parsed = Number.parseInt(String(meta.gems || ""), 10);
      const validPack = STORE.gemPacks.find((pk) => pk.gems === parsed);
      if (!Number.isInteger(parsed) || parsed <= 0 || !validPack) {
        console.warn(`[webhook] invalid gems metadata '${meta.gems}' for ref ${ref}`);
        return res.status(400).json({ error: "invalid_gems" });
      }
      gems = parsed;
      resolvedPackId = validPack.id;
    }

    if (pool) {
      const client = await pool.connect();
      try {
        await client.query("BEGIN");
        const ins = await client.query(
          `INSERT INTO transactions (account, provider, provider_ref, pack_id, amount_cents, currency, status)
           VALUES ($1, 'stripe', $2, $3, $4, $5, 'paid')
           ON CONFLICT (provider, provider_ref) DO NOTHING
           RETURNING id`,
          [
            userId,
            ref,
            resolvedPackId,
            Number(obj.amount_total) || 0,
            String(obj.currency || "brl").toUpperCase().slice(0, 8),
          ]
        );
        if (!ins.rows.length) {
          await client.query("ROLLBACK");
          console.log(`[webhook] ${ref} already processed — ignoring duplicate`);
          return res.status(200).json({ received: true, duplicate: true });
        }

        const upd = await client.query(
          "UPDATE accounts SET gems = gems + $1 WHERE id = $2 RETURNING gems",
          [gems, userId]
        );
        if (!upd.rows.length) {
          await client.query("ROLLBACK");
          console.error(`[webhook] account ${userId} not found for ref ${ref}`);
          return res.status(404).json({ error: "account_not_found" });
        }

        await client.query("COMMIT");
        console.log(`[gems] +${gems} -> ${userId} (total ${upd.rows[0].gems}, ref ${ref})`);
        return res.status(200).json({ received: true });
      } catch (err) {
        try { await client.query("ROLLBACK"); } catch { /* ignore */ }
        if (err && err.code === "23503") {
          console.error(`[webhook] missing account FK for ${userId} (ref ${ref})`);
          return res.status(404).json({ error: "account_not_found" });
        }
        console.error("[webhook] error processing payment:", err.message);
        // Return 500 so Stripe retries delivery.
        return res.status(500).json({ error: "webhook_processing_failed" });
      } finally {
        client.release();
      }
    }

    // Memory mode: check, record, and credit synchronously (no await in between).
    if (webhookSeen.has(ref)) {
      console.log(`[webhook] ${ref} already processed (memory) — ignoring duplicate`);
      return res.status(200).json({ received: true, duplicate: true });
    }
    const rec = memPlayers.get(userId);
    if (!rec) return res.status(404).json({ error: "account_not_found" });
    markWebhookSeen(ref);
    rec.gems += gems;
    console.log(`[gems] +${gems} -> ${userId} (total ${rec.gems}, ref ${ref})`);
    return res.status(200).json({ received: true });
  })
);

// Standard JSON parsing for all other routes.
app.use(express.json({ limit: "256kb" }));

// ── Auth: email + password + bcrypt ──────────────────────────────────────────
async function findAccountByEmail(email) {
  const normalized = String(email).toLowerCase().trim();
  if (pool) {
    const r = await pool.query(
      "SELECT id, name, pass_hash FROM accounts WHERE email = $1",
      [normalized]
    );
    return r.rows[0] || null;
  }
  for (const p of memPlayers.values()) {
    if (p.email === normalized) return p;
  }
  return null;
}

async function createAccount(name, email, password) {
  const id = "u_" + crypto.randomBytes(6).toString("hex");
  const hash = await bcrypt.hash(password, BCRYPT_ROUNDS);
  const acc = {
    id,
    name,
    email: String(email).toLowerCase().trim(),
    gems: 0,
    inventory: [],
    inv_slots: DEFAULT_INV_SLOTS,
    xp_boost_until: 0,
    pass_hash: hash,
  };
  if (pool) {
    await pool.query(
      "INSERT INTO accounts (id, name, email, pass_hash, gems, inv_slots, xp_boost_until) VALUES ($1, $2, $3, $4, 0, $5, 0)",
      [acc.id, acc.name, acc.email, acc.pass_hash, DEFAULT_INV_SLOTS]
    );
  } else {
    memPlayers.set(id, acc);
  }
  return acc;
}

app.post(
  "/auth/register",
  rateLimit(60_000, 20),
  asyncHandler(async (req, res) => {
    const body = req.body || {};
    const email = String(body.email || "").trim();
    const password = String(body.password || "");
    const name = cleanName(body.name);
    if (!isValidEmail(email)) return res.status(400).json({ error: "invalid email" });
    if (password.length < 8) {
      return res.status(400).json({ error: "password too short (minimum 8 characters)" });
    }
    if (Buffer.byteLength(password, "utf8") > 72) {
      return res.status(400).json({ error: "password too long (maximum 72 bytes)" });
    }
    const existing = await findAccountByEmail(email);
    if (existing) return res.status(409).json({ error: "email already registered" });

    let acc;
    try {
      acc = await createAccount(name, email, password);
    } catch (err) {
      if (err && err.code === "23505") {
        return res.status(409).json({ error: "email already registered" });
      }
      throw err;
    }

    const token = jwt.sign(
      { id: acc.id, name: acc.name },
      JWT_SECRET,
      { algorithm: "HS256", expiresIn: "30d" }
    );
    console.log(`[auth] register: ${acc.email} -> ${acc.id}`);
    return res.status(201).json({ token, id: acc.id, name: acc.name });
  })
);

app.post(
  "/auth/login",
  rateLimit(60_000, 20),
  asyncHandler(async (req, res) => {
    const body = req.body || {};
    const email = String(body.email || "").trim();
    const password = String(body.password || "");
    if (!isValidEmail(email) || !password || Buffer.byteLength(password, "utf8") > 72) {
      return res.status(400).json({ error: "invalid credentials" });
    }
    const acc = await findAccountByEmail(email);
    // Always run bcrypt.compare to mitigate account-enumeration timing leaks.
    const ok = await bcrypt.compare(password, acc ? acc.pass_hash : DUMMY_HASH);
    if (!acc || !ok) return res.status(401).json({ error: "invalid credentials" });
    const token = jwt.sign(
      { id: acc.id, name: acc.name },
      JWT_SECRET,
      { algorithm: "HS256", expiresIn: "30d" }
    );
    console.log(`[auth] login: ${email} -> ${acc.id}`);
    return res.json({ token, id: acc.id, name: acc.name });
  })
);

function auth(req, res, next) {
  const token = extractBearerToken(req.headers.authorization);
  if (!token) return res.status(401).json({ error: "not_authenticated" });
  try {
    req.user = jwt.verify(token, JWT_SECRET, { algorithms: ["HS256"] });
    next();
  } catch {
    res.status(401).json({ error: "not_authenticated" });
  }
}

// ── Store ────────────────────────────────────────────────────────────────────
app.get("/store", (_req, res) => res.json(STORE));

// Purchase gems with real money -> creates Stripe Checkout Session and returns URL.
// Gems are credited ONLY by the signed Stripe webhook once paid.
app.post(
  "/store/buy-gems",
  rateLimit(60_000, 30),
  auth,
  asyncHandler(async (req, res) => {
    const pack = STORE.gemPacks.find((p) => p.id === (req.body || {}).packId);
    if (!pack) return res.status(400).json({ error: "invalid_pack" });

    const player = await getPlayer(req.user.id);
    if (!player) return res.status(401).json({ error: "account_not_found" });

    if (!stripe) {
      return res.json({
        ok: false,
        needsPaymentProvider: true,
        message: "Configure STRIPE_SECRET_KEY on the server to enable real payments.",
        pack,
      });
    }

    const session = await stripe.checkout.sessions.create({
      mode: "payment",
      line_items: [
        {
          quantity: 1,
          price_data: {
            currency: "brl",
            unit_amount: Math.round(pack.priceBRL * 100),
            product_data: { name: `${pack.gems} Gems — DARKNET` },
          },
        },
      ],
      metadata: { userId: req.user.id, gems: String(pack.gems), packId: pack.id },
      success_url: `${PUBLIC_URL}/store/success?session_id={CHECKOUT_SESSION_ID}`,
      cancel_url: `${PUBLIC_URL}/store/cancel`,
    });
    return res.json({ ok: true, url: session.url });
  })
);

// Spend gems on an item — atomic server-side validation and balance deduction.
app.post(
  "/store/buy-item",
  rateLimit(60_000, 30),
  auth,
  asyncHandler(async (req, res) => {
    const item = STORE.items.find((i) => i.id === (req.body || {}).itemId);
    if (!item) return res.status(400).json({ error: "invalid_item" });

    if (pool) {
      const client = await pool.connect();
      try {
        await client.query("BEGIN");
        const deduct = await client.query(
          `UPDATE accounts
           SET gems = gems - $1
           WHERE id = $2 AND gems >= $1
           RETURNING gems, inv_slots, xp_boost_until`,
          [item.gems, req.user.id]
        );
        if (!deduct.rows.length) {
          const exists = await client.query("SELECT 1 FROM accounts WHERE id = $1", [req.user.id]);
          await client.query("ROLLBACK");
          if (!exists.rows.length) return res.status(401).json({ error: "account_not_found" });
          return res.status(402).json({ error: "insufficient_gems" });
        }

        const gems = Number(deduct.rows[0].gems);
        let invSlots = Number(deduct.rows[0].inv_slots);
        let xpBoostUntil = Number(deduct.rows[0].xp_boost_until) || 0;
        const now = Date.now();

        if (item.id === "boost_xp_7d") {
          const upd = await client.query(
            `UPDATE accounts
             SET xp_boost_until = GREATEST(xp_boost_until, $1::bigint) + $2::bigint
             WHERE id = $3
             RETURNING xp_boost_until`,
            [now, XP_BOOST_DURATION_MS, req.user.id]
          );
          xpBoostUntil = Number(upd.rows[0].xp_boost_until) || 0;
        } else if (item.id === "inv_slots_20") {
          const upd = await client.query(
            `UPDATE accounts
             SET inv_slots = inv_slots + 20
             WHERE id = $1
             RETURNING inv_slots`,
            [req.user.id]
          );
          invSlots = Number(upd.rows[0].inv_slots);
        }

        await client.query(
          `INSERT INTO inventory (account, item_id, qty) VALUES ($1, $2, 1)
           ON CONFLICT (account, item_id) DO UPDATE SET qty = inventory.qty + 1`,
          [req.user.id, item.id]
        );

        const inv = await client.query(
          "SELECT item_id, qty FROM inventory WHERE account = $1",
          [req.user.id]
        );
        await client.query("COMMIT");

        const inventory = [];
        for (const r of inv.rows) {
          for (let i = 0; i < r.qty; i++) inventory.push(r.item_id);
        }

        return res.json({
          ok: true,
          gems,
          inventory,
          invSlots,
          xpBoostUntil,
          xpBoostActive: xpBoostUntil > now,
        });
      } catch (err) {
        try { await client.query("ROLLBACK"); } catch { /* ignore */ }
        throw err;
      } finally {
        client.release();
      }
    }

    // Memory mode: synchronous atomic check-and-deduct (no await between check and write).
    const rec = memPlayers.get(req.user.id);
    if (!rec) return res.status(401).json({ error: "account_not_found" });
    if (rec.gems < item.gems) return res.status(402).json({ error: "insufficient_gems" });

    rec.gems -= item.gems;
    rec.inventory = Array.isArray(rec.inventory) ? rec.inventory : [];
    rec.inventory.push(item.id);
    const now = Date.now();
    if (item.id === "boost_xp_7d") {
      rec.xp_boost_until = Math.max(now, Number(rec.xp_boost_until) || 0) + XP_BOOST_DURATION_MS;
    } else if (item.id === "inv_slots_20") {
      rec.inv_slots = (Number.isInteger(rec.inv_slots) ? rec.inv_slots : DEFAULT_INV_SLOTS) + 20;
    }
    const invSlots = Number.isInteger(rec.inv_slots) ? rec.inv_slots : DEFAULT_INV_SLOTS;
    const xpBoostUntil = Number(rec.xp_boost_until) || 0;

    return res.json({
      ok: true,
      gems: rec.gems,
      inventory: [...rec.inventory],
      invSlots,
      xpBoostUntil,
      xpBoostActive: xpBoostUntil > now,
    });
  })
);

// DEV-ONLY: grant gems without payment for local testing.
if (process.env.ALLOW_DEV_GRANT === "1") {
  app.post(
    "/store/dev-grant-gems",
    rateLimit(60_000, 10),
    auth,
    asyncHandler(async (req, res) => {
      const amount = uint(req.body && req.body.amount, 0, 1000000);
      const gems = await creditGems(req.user.id, amount);
      if (gems === null) return res.status(404).json({ error: "account_not_found" });
      return res.json({ ok: true, gems });
    })
  );
  console.log("[dev] /store/dev-grant-gems ENABLED (testing only)");
}

app.get(
  "/me",
  auth,
  asyncHandler(async (req, res) => {
    const p = await getPlayer(req.user.id);
    if (!p) return res.status(401).json({ error: "account_not_found" });
    return res.json(p);
  })
);

app.get(
  "/progress",
  auth,
  asyncHandler(async (req, res) => {
    const p = await getPlayer(req.user.id);
    if (!p) return res.status(401).json({ error: "account_not_found" });
    const prog = await getPlayerProgress(req.user.id);
    return res.json(prog);
  })
);

app.post(
  "/progress",
  rateLimit(60_000, 60),
  auth,
  asyncHandler(async (req, res) => {
    const p = await getPlayer(req.user.id);
    if (!p) return res.status(401).json({ error: "account_not_found" });
    const { level, credits, char_class, save_json } = req.body || {};
    await savePlayerProgress(req.user.id, { level, credits, char_class, save_json });
    return res.json({ success: true });
  })
);

// ── Leaderboard & public room listing ────────────────────────────────────────
app.post(
  "/leaderboard",
  rateLimit(60_000, 30),
  auth,
  asyncHandler(async (req, res) => {
    const body = req.body || {};
    const mode = parseStrictInt(body.mode, 1, 3);
    const wave = parseStrictInt(body.wave, 1, 500);
    const kills = parseStrictInt(body.kills, 0, 100000);
    const score = parseStrictInt(body.score, 0, 5000000);
    if (mode === null || wave === null || kills === null || score === null) {
      return res.status(400).json({ error: "invalid_leaderboard_payload" });
    }

    let runDate = todayUtc();
    if (body.date !== undefined && body.date !== null && body.date !== "") {
      if (!isValidDateStr(body.date)) {
        return res.status(400).json({ error: "invalid_date" });
      }
      runDate = body.date;
    }

    // Anti-cheat upper bound for score given wave and kills.
    const maxAllowedScore = wave * 100 + kills * 25 + wave * 500;
    if (score > maxAllowedScore) {
      return res.status(400).json({ error: "score_out_of_bounds" });
    }

    const account = req.user.id;
    const name = cleanName(req.user.name || req.user.id);

    if (pool) {
      const ins = await pool.query(
        `INSERT INTO leaderboard (account, name, run_date, mode, wave, kills, score)
         VALUES ($1, $2, $3, $4, $5, $6, $7)
         RETURNING id, account, name, run_date AS date, mode, wave, kills, score, created_at`,
        [account, name, runDate, mode, wave, kills, score]
      );
      return res.json({ ok: true, entry: ins.rows[0] });
    }

    const entry = {
      id: memLeaderboardSeq++,
      account,
      name,
      date: runDate,
      mode,
      wave,
      kills,
      score,
      created_at: new Date().toISOString(),
    };
    memLeaderboard.push(entry);
    if (memLeaderboard.length > LEADERBOARD_MEM_MAX) {
      memLeaderboard.splice(0, memLeaderboard.length - LEADERBOARD_MEM_MAX);
    }
    return res.json({ ok: true, entry });
  })
);

app.get(
  "/leaderboard/daily",
  rateLimit(60_000, 60),
  asyncHandler(async (req, res) => {
    const qDate = req.query.date;
    let runDate = todayUtc();
    if (qDate !== undefined && qDate !== "") {
      if (!isValidDateStr(String(qDate))) {
        return res.status(400).json({ error: "invalid_date" });
      }
      runDate = String(qDate);
    }

    const qMode = req.query.mode;
    let mode = 3;
    if (qMode !== undefined && qMode !== "") {
      const parsedMode = parseQueryInt(String(qMode), 1, 3);
      if (parsedMode === null) {
        return res.status(400).json({ error: "invalid_mode" });
      }
      mode = parsedMode;
    }

    if (pool) {
      const rows = await pool.query(
        `SELECT name, run_date AS date, mode, wave, kills, score, created_at
         FROM leaderboard
         WHERE run_date = $1 AND mode = $2
         ORDER BY score DESC, id ASC
         LIMIT 20`,
        [runDate, mode]
      );
      return res.json({ ok: true, date: runDate, mode, entries: rows.rows });
    }

    const entries = memLeaderboard
      .filter((r) => r.date === runDate && r.mode === mode)
      .sort((a, b) => (b.score - a.score) || (a.id - b.id))
      .slice(0, 20)
      .map((r) => ({
        name: r.name,
        date: r.date,
        mode: r.mode,
        wave: r.wave,
        kills: r.kills,
        score: r.score,
        created_at: r.created_at,
      }));
    return res.json({ ok: true, date: runDate, mode, entries });
  })
);

app.get("/rooms", rateLimit(60_000, 60), (_req, res) => {
  const list = [];
  for (const [id, clients] of rooms.entries()) {
    list.push({
      id,
      players: clients.size,
      isPrivate: id !== "lobby",
    });
    if (list.length >= 50) break;
  }
  return res.json({ ok: true, totalRooms: rooms.size, rooms: list });
});

app.get("/healthz", (_req, res) =>
  res.json({
    ok: true,
    service: "cyber-station",
    stripe: !!stripe,
    db: pool ? "postgres" : "memory",
  })
);

app.get("/store/success", (_req, res) =>
  res.send("Payment completed! Return to the game.")
);
app.get("/store/cancel", (_req, res) => res.send("Payment canceled."));

// Global Express error handler — ensures DB or async errors never crash Node.
// eslint-disable-next-line no-unused-vars
app.use((err, _req, res, _next) => {
  if (err && (err.type === "entity.parse.failed" || err.status === 400)) {
    return res.status(400).json({ error: "invalid_json" });
  }
  console.error("[http] unhandled error:", err && err.message ? err.message : err);
  if (res.headersSent) return;
  return res.status(500).json({ error: "internal_error" });
});

// ── Realtime: player sync + room matchmaking ─────────────────────────────────
// Authenticated on HTTP upgrade (Authorization: Bearer <jwt>).
const wss = new WebSocketServer({ noServer: true, maxPayload: 4096 });

const WS_HEARTBEAT_MS = 30_000;
const WS_MAX_MSG_PER_SEC = 120;
const WS_MAX_PER_USER = 4;
const WS_MAX_PER_IP = 16;
const WS_MAX_ROOMS = 1000;

const wsUserCounts = new Map();
const wsIpCounts = new Map();
const rooms = new Map();

function getUpgradeClientIp(req) {
  const xff = req.headers["x-forwarded-for"];
  if (typeof xff === "string" && xff.trim()) {
    return xff.split(",")[0].trim();
  }
  return req.socket.remoteAddress || "?";
}

server.on("upgrade", (req, socket, head) => {
  if (!req.url || !req.url.startsWith("/ws")) {
    socket.destroy();
    return;
  }
  const token = extractBearerToken(req.headers.authorization);
  let user = null;
  if (token) {
    try {
      user = jwt.verify(token, JWT_SECRET, { algorithms: ["HS256"] });
    } catch {
      /* invalid or expired token */
    }
  }
  if (!user) {
    socket.write("HTTP/1.1 401 Unauthorized\r\n\r\n");
    socket.destroy();
    return;
  }

  const clientIp = getUpgradeClientIp(req);
  if (
    (wsUserCounts.get(user.id) || 0) >= WS_MAX_PER_USER ||
    (wsIpCounts.get(clientIp) || 0) >= WS_MAX_PER_IP
  ) {
    socket.write("HTTP/1.1 429 Too Many Requests\r\n\r\n");
    socket.destroy();
    return;
  }

  wss.handleUpgrade(req, socket, head, (ws) => {
    wsUserCounts.set(user.id, (wsUserCounts.get(user.id) || 0) + 1);
    wsIpCounts.set(clientIp, (wsIpCounts.get(clientIp) || 0) + 1);
    ws.clientIp = clientIp;
    wss.emit("connection", ws, req, user);
  });
});

function releaseWsLimits(ws) {
  if (ws.limitsReleased) return;
  ws.limitsReleased = true;

  const userId = ws.user && ws.user.id;
  if (userId) {
    const uCount = (wsUserCounts.get(userId) || 1) - 1;
    if (uCount <= 0) wsUserCounts.delete(userId);
    else wsUserCounts.set(userId, uCount);
  }
  if (ws.clientIp) {
    const ipCount = (wsIpCounts.get(ws.clientIp) || 1) - 1;
    if (ipCount <= 0) wsIpCounts.delete(ws.clientIp);
    else wsIpCounts.set(ws.clientIp, ipCount);
  }
}

wss.on("connection", (ws, _req, user) => {
  ws.isAlive = true;
  ws.user = user; // identity comes strictly from verified JWT
  ws.roomId = "lobby";
  ws.msgWindow = Date.now();
  ws.msgCount = 0;
  console.log(`[ws] client connected (${user.id})`);

  joinRoom(ws, "lobby");

  ws.on("pong", () => {
    ws.isAlive = true;
  });
  ws.on("error", () => {}); // TCP errors must not crash the process

  ws.on("message", (buf) => {
    if (buf.length > 4096) return;
    const now = Date.now();
    if (now - ws.msgWindow >= 1000) {
      ws.msgWindow = now;
      ws.msgCount = 0;
    }
    if (++ws.msgCount > WS_MAX_MSG_PER_SEC) return;

    let msg;
    try {
      msg = JSON.parse(buf.toString());
    } catch {
      return;
    }
    if (!msg || typeof msg !== "object") return;

    switch (msg.t) {
      case "join": {
        const room = String(msg.room || "lobby").replace(/[^\w-]/g, "").slice(0, 32) || "lobby";
        joinRoom(ws, room);
        break;
      }
      case "state": {
        broadcast(
          ws.roomId,
          {
            t: "peer",
            id: ws.user.id,
            x: coord(msg.x),
            y: coord(msg.y),
            a: String(msg.a || "i").slice(0, 4),
            c: uint(msg.c, 0, 5),
            n: ws.user.name || ws.user.id,
            down: !!msg.down,
          },
          ws
        );
        break;
      }
      case "chat": {
        const text = String(msg.text || "").slice(0, 200).replace(/[\r\n]/g, " ");
        if (text.trim()) {
          broadcast(ws.roomId, { t: "chat", id: ws.user.id, text }, ws);
        }
        break;
      }
      case "edeath": {
        // Restrict enemy sync events to private party rooms (never broadcast to lobby).
        if (ws.roomId === "lobby") break;
        broadcast(ws.roomId, { t: "edeath", id: uint(msg.id) }, ws);
        break;
      }
      case "espawn": {
        if (ws.roomId === "lobby") break;
        broadcast(
          ws.roomId,
          { t: "espawn", id: uint(msg.id), et: uint(msg.et), x: coord(msg.x), y: coord(msg.y) },
          ws
        );
        break;
      }
      case "ehp": {
        if (ws.roomId === "lobby") break;
        broadcast(
          ws.roomId,
          {
            t: "ehp",
            id: uint(msg.id),
            hp: Number.isFinite(Number(msg.hp)) ? Math.max(0, Math.min(1e7, Number(msg.hp))) : 0,
            x: coord(msg.x),
            y: coord(msg.y),
          },
          ws
        );
        break;
      }
      case "wevent": {
        if (ws.roomId === "lobby") break;
        broadcast(
          ws.roomId,
          {
            t: "wevent",
            et: uint(msg.et, 0, 16),
            x: coord(msg.x),
            y: coord(msg.y),
            prog: Number.isFinite(Number(msg.prog)) ? Math.max(0, Math.min(1, Number(msg.prog))) : 0,
            done: !!msg.done,
          },
          ws
        );
        break;
      }
      case "revive": {
        if (ws.roomId === "lobby") break;
        broadcast(
          ws.roomId,
          {
            t: "revive",
            from: ws.user.id,
            target: String(msg.target || "").slice(0, 64),
          },
          ws
        );
        break;
      }
      case "proj": {
        if (ws.roomId === "lobby") break;
        broadcast(
          ws.roomId,
          {
            t: "proj",
            from: ws.user.id,
            x: coord(msg.x),
            y: coord(msg.y),
            vx: coord(msg.vx),
            vy: coord(msg.vy),
            col: uint(msg.col, 0, 16777215),
          },
          ws
        );
        break;
      }
    }
  });

  ws.on("close", () => {
    leaveRoom(ws);
    releaseWsLimits(ws);
  });
});

// Server heartbeat: drop clients that do not answer ping within ~30s.
const heartbeat = setInterval(() => {
  for (const ws of wss.clients) {
    if (!ws.isAlive) {
      leaveRoom(ws);
      releaseWsLimits(ws);
      ws.terminate();
      continue;
    }
    ws.isAlive = false;
    ws.ping();
  }
}, WS_HEARTBEAT_MS);
heartbeat.unref();

function joinRoom(ws, roomId) {
  if (!rooms.has(roomId) && roomId !== "lobby" && rooms.size >= WS_MAX_ROOMS) {
    if (ws.readyState === 1) {
      ws.send(JSON.stringify({ t: "error", error: "room_limit_reached" }));
    }
    return;
  }
  leaveRoom(ws);
  ws.roomId = roomId;
  if (!rooms.has(roomId)) rooms.set(roomId, new Set());
  rooms.get(roomId).add(ws);
  if (ws.readyState === 1) {
    ws.send(JSON.stringify({ t: "joined", room: roomId, count: rooms.get(roomId).size }));
  }
}

function leaveRoom(ws) {
  const r = rooms.get(ws.roomId);
  if (r) {
    r.delete(ws);
    if (r.size === 0) rooms.delete(ws.roomId);
  }
}

function broadcast(roomId, obj, except) {
  const r = rooms.get(roomId);
  if (!r) return;
  const data = JSON.stringify(obj);
  for (const c of r) {
    if (c !== except && c.readyState === 1) c.send(data);
  }
}

server.listen(PORT, () => console.log(`[CYBER STATION] online on port ${PORT}`));
