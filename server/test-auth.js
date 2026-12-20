// Automated auth, store, webhook, and WebSocket tests for KRONOSFALL game-server.
// Runs in isolated memory mode (DATABASE_URL="") on a random port.
import { spawn } from "child_process";
import crypto from "crypto";
import path from "path";
import { createRequire } from "module";
import { fileURLToPath } from "url";

const require = createRequire(import.meta.url);
const WebSocket = require("./game-server/node_modules/ws");

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PORT = 19000 + Math.floor(Math.random() * 1000);
const BASE = `http://127.0.0.1:${PORT}`;
const WS_BASE = `ws://127.0.0.1:${PORT}/ws`;
const WEBHOOK_SECRET = "whsec_test_local_secret_123456";

function post(route, body, token = null) {
  const headers = { "Content-Type": "application/json" };
  if (token) headers.Authorization = `Bearer ${token}`;
  return fetch(BASE + route, {
    method: "POST",
    headers,
    body: JSON.stringify(body),
  });
}

function get(route, token = null) {
  const headers = {};
  if (token) headers.Authorization = `Bearer ${token}`;
  return fetch(BASE + route, { headers });
}

function signStripePayload(rawBody, secret, ts = Math.floor(Date.now() / 1000)) {
  const sig = crypto
    .createHmac("sha256", secret)
    .update(`${ts}.${rawBody}`, "utf8")
    .digest("hex");
  return `t=${ts},v1=${sig}`;
}

function postWebhook(eventObj, secret = WEBHOOK_SECRET) {
  const raw = JSON.stringify(eventObj);
  return fetch(BASE + "/store/webhook", {
    method: "POST",
    headers: {
      "Content-Type": "application/json",
      "stripe-signature": signStripePayload(raw, secret),
    },
    body: raw,
  });
}

function openWs(token) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(WS_BASE, {
      headers: { Authorization: `Bearer ${token}` },
    });
    const msgs = [];
    ws.on("message", (data) => {
      try { msgs.push(JSON.parse(data.toString())); } catch {}
    });
    ws.once("open", () => resolve({ ws, msgs }));
    ws.once("error", (err) => reject(err));
  });
}

async function waitForMsg(msgs, predicate, timeoutMs = 1500) {
  const deadline = Date.now() + timeoutMs;
  while (Date.now() < deadline) {
    const found = msgs.find(predicate);
    if (found) return found;
    await new Promise((r) => setTimeout(r, 25));
  }
  return null;
}

async function run() {
  const server = spawn("node", [path.join(__dirname, "game-server/src/index.js")], {
    env: {
      ...process.env,
      PORT: String(PORT),
      DATABASE_URL: "",
      JWT_SECRET: "test-secret-48-bytes-long-string-abc123",
      ALLOW_DEV_GRANT: "1",
      STRIPE_SECRET_KEY: "sk_test_local_webhook_verification_only",
      STRIPE_WEBHOOK_SECRET: WEBHOOK_SECRET,
    },
    stdio: "pipe",
  });

  try {
    await new Promise((resolve, reject) => {
      server.stdout.on("data", () => {});
      server.stderr.on("data", (d) => console.error("[server err]", d.toString().trim()));
      let attempts = 0;
      const tryReady = async () => {
        attempts++;
        try {
          const r = await fetch(BASE + "/store");
          if (r.status === 200) return resolve();
        } catch {}
        if (attempts > 50) return reject(new Error("timeout waiting for server startup"));
        setTimeout(tryReady, 200);
      };
      tryReady();
    });

    let passed = 0, failed = 0;
    const check = async (name, fn) => {
      try {
        await fn();
        console.log(`PASS: ${name}`);
        passed++;
      } catch (err) {
        console.log(`FAIL: ${name}: ${err.message}`);
        failed++;
      }
    };

    const email = `test${Date.now()}@kronosfall.local`;
    const email2 = `peer${Date.now()}@kronosfall.local`;
    const password = "securePassword123";
    let token = null;
    let userId = null;
    let token2 = null;

    await check("register with valid credentials", async () => {
      const r = await post("/auth/register", { email, password, name: "TesterOne" });
      if (r.status !== 201) throw new Error(`status ${r.status}`);
      const j = await r.json();
      if (!j.token || !j.id) throw new Error("missing token/id");
      userId = String(j.id);
    });

    await check("login with valid credentials", async () => {
      const r = await post("/auth/login", { email, password });
      if (r.status !== 200) throw new Error(`status ${r.status}`);
      const j = await r.json();
      if (!j.token || !j.id) throw new Error("missing token/id");
      token = j.token;
    });

    await check("GET /me returns profile without pass_hash", async () => {
      const r = await get("/me", token);
      if (r.status !== 200) throw new Error(`status ${r.status}`);
      const j = await r.json();
      if (j.pass_hash) throw new Error("pass_hash exposed");
      if (j.email !== email.toLowerCase()) throw new Error("incorrect email");
    });

    await check("login with wrong password fails (401)", async () => {
      const r = await post("/auth/login", { email, password: "wrong" });
      if (r.status !== 401) throw new Error(`status ${r.status}`);
    });

    await check("duplicate email registration fails (409)", async () => {
      const r = await post("/auth/register", { email, password: "otherPassword123" });
      if (r.status !== 409) throw new Error(`status ${r.status}`);
    });

    await check("invalid email registration fails (400)", async () => {
      const r = await post("/auth/register", { email: "not-an-email", password });
      if (r.status !== 400) throw new Error(`status ${r.status}`);
    });

    await check("short password registration fails (400)", async () => {
      const r = await post("/auth/register", { email: `short${Date.now()}@kronosfall.local`, password: "123" });
      if (r.status !== 400) throw new Error(`status ${r.status}`);
    });

    await check("legacy name-only login payload fails (400)", async () => {
      const r = await post("/auth/login", { name: "TesterOne" });
      if (r.status !== 400) throw new Error(`status ${r.status}`);
    });

    await check("invalid and malformed JWT tokens are rejected (401)", async () => {
      const r1 = await get("/me", "invalid-token");
      if (r1.status !== 401) throw new Error(`invalid token status ${r1.status}`);
      const r2 = await fetch(BASE + "/me", { headers: { Authorization: "Bearer a b c" } });
      if (r2.status !== 401) throw new Error(`malformed Bearer status ${r2.status}`);
      const r3 = await fetch(BASE + "/me");
      if (r3.status !== 401) throw new Error(`missing token status ${r3.status}`);
    });

    await check("memory-mode buy-item updates inventory and preserves pass_hash on re-login", async () => {
      const g = await post("/store/dev-grant-gems", { amount: 700 }, token);
      if (g.status !== 200) throw new Error(`dev-grant status ${g.status}`);

      const b1 = await post("/store/buy-item", { itemId: "boost_xp_7d" }, token); // 300
      if (b1.status !== 200) throw new Error(`boost buy status ${b1.status}`);
      const b2 = await post("/store/buy-item", { itemId: "inv_slots_20" }, token); // 200
      if (b2.status !== 200) throw new Error(`inv_slots buy status ${b2.status}`);

      const meRes = await get("/me", token);
      const me = await meRes.json();
      if (me.gems !== 200) throw new Error(`expected 200 gems, got ${me.gems}`);
      if (!me.xpBoostActive) throw new Error("expected xpBoostActive=true");
      if (me.invSlots !== 40) throw new Error(`expected invSlots=40 (20 default + 20 bought), got ${me.invSlots}`);

      const relogin = await post("/auth/login", { email, password });
      if (relogin.status !== 200) throw new Error(`re-login failed with status ${relogin.status}`);
    });

    await check("concurrent buy-item race cannot double-spend gems", async () => {
      // User currently has 200 gems; inv_slots_20 costs 200. Only 1 of 5 should succeed.
      const results = await Promise.all(
        Array.from({ length: 5 }, () => post("/store/buy-item", { itemId: "inv_slots_20" }, token))
      );
      const ok = results.filter((r) => r.status === 200).length;
      const denied = results.filter((r) => r.status === 402).length;
      if (ok !== 1 || denied !== 4) {
        throw new Error(`expected 1x200 + 4x402, got ${ok}x200 + ${denied}x402`);
      }
      const me = await (await get("/me", token)).json();
      if (me.gems !== 0) throw new Error(`expected 0 gems after race, got ${me.gems}`);
    });

    await check("Stripe webhook verifies signature, credits once, ignores replay/unpaid/other events", async () => {
      const paidEvent = {
        id: "evt_paid_1",
        type: "checkout.session.completed",
        data: {
          object: {
            id: "cs_test_paid_once_001",
            payment_status: "paid",
            amount_total: 1990,
            currency: "brl",
            metadata: { userId, packId: "gems_550" },
          },
        },
      };

      const badSig = await postWebhook(paidEvent, "whsec_wrong_secret");
      if (badSig.status !== 400) throw new Error(`bad sig status ${badSig.status}`);

      const first = await postWebhook(paidEvent);
      if (first.status !== 200) throw new Error(`first webhook status ${first.status}`);
      let me = await (await get("/me", token)).json();
      if (me.gems !== 550) throw new Error(`expected 550 gems after paid webhook, got ${me.gems}`);

      const replay = await postWebhook(paidEvent);
      if (replay.status !== 200) throw new Error(`replay status ${replay.status}`);
      me = await (await get("/me", token)).json();
      if (me.gems !== 550) throw new Error(`replay double-credited gems: ${me.gems}`);

      const unpaidEvent = {
        id: "evt_unpaid_1",
        type: "checkout.session.completed",
        data: {
          object: {
            id: "cs_test_unpaid_002",
            payment_status: "unpaid",
            metadata: { userId, packId: "gems_550" },
          },
        },
      };
      const unpaid = await postWebhook(unpaidEvent);
      if (unpaid.status !== 200) throw new Error(`unpaid status ${unpaid.status}`);
      me = await (await get("/me", token)).json();
      if (me.gems !== 550) throw new Error(`unpaid event credited gems: ${me.gems}`);

      const otherEvent = {
        id: "evt_other_1",
        type: "payment_intent.succeeded",
        data: { object: { id: "pi_test_003", payment_status: "paid", metadata: { userId, packId: "gems_550" } } },
      };
      const other = await postWebhook(otherEvent);
      if (other.status !== 200) throw new Error(`other event status ${other.status}`);
      me = await (await get("/me", token)).json();
      if (me.gems !== 550) throw new Error(`ignored event credited gems: ${me.gems}`);
    });

    await check("two-client WebSocket relays state('a'+string id), chat, blocks lobby edeath, relays party edeath", async () => {
      const reg2 = await post("/auth/register", { email: email2, password, name: "TesterTwo" });
      if (reg2.status !== 201) throw new Error(`peer register status ${reg2.status}`);
      token2 = (await reg2.json()).token;

      const c1 = await openWs(token);
      const c2 = await openWs(token2);
      try {
        c1.ws.send(JSON.stringify({ t: "state", x: 123.5, y: 456.25, a: "rw", c: 2 }));
        const peerMsg = await waitForMsg(c2.msgs, (m) => m.t === "peer");
        if (!peerMsg) throw new Error("peer state not received");
        if (peerMsg.a !== "rw") throw new Error(`expected state.a='rw', got '${peerMsg.a}'`);
        if (typeof peerMsg.id !== "string" || peerMsg.id !== userId) {
          throw new Error(`expected string peer id '${userId}', got ${typeof peerMsg.id}:${peerMsg.id}`);
        }

        c1.ws.send(JSON.stringify({ t: "chat", text: "Hello Kronosfall" }));
        const chatMsg = await waitForMsg(c2.msgs, (m) => m.t === "chat");
        if (!chatMsg || chatMsg.text !== "Hello Kronosfall") {
          throw new Error("chat relay failed");
        }

        // In default 'lobby' room, edeath must NOT be relayed.
        c1.ws.send(JSON.stringify({ t: "edeath", id: 42 }));
        const lobbyDeath = await waitForMsg(c2.msgs, (m) => m.t === "edeath", 300);
        if (lobbyDeath) throw new Error("lobby edeath should have been blocked");

        // Join shared party room -> edeath MUST be relayed.
        c1.ws.send(JSON.stringify({ t: "join", room: "squad_alpha" }));
        c2.ws.send(JSON.stringify({ t: "join", room: "squad_alpha" }));
        await new Promise((r) => setTimeout(r, 100));
        c1.ws.send(JSON.stringify({ t: "edeath", id: 77 }));
        const partyDeath = await waitForMsg(c2.msgs, (m) => m.t === "edeath" && m.id === 77);
        if (!partyDeath) throw new Error("party edeath was not relayed");
      } finally {
        c1.ws.close();
        c2.ws.close();
      }
    });

    console.log(`\nResult: ${passed} passed, ${failed} failed`);
    process.exitCode = failed > 0 ? 1 : 0;
  } finally {
    server.kill("SIGTERM");
  }
}

run().catch((err) => {
  console.error(err);
  process.exit(1);
});
