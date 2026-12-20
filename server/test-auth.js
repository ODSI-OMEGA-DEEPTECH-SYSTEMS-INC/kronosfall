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

    await check("ehp blocked in lobby, relayed in private party room with clamped hp", async () => {
      const c1 = await openWs(token);
      const c2 = await openWs(token2);
      try {
        // Blocked in lobby.
        c1.ws.send(JSON.stringify({ t: "ehp", id: 101, hp: 500, x: 10, y: 20 }));
        const lobbyEhp = await waitForMsg(c2.msgs, (m) => m.t === "ehp", 300);
        if (lobbyEhp) throw new Error("lobby ehp should have been blocked");

        // Join shared party room.
        c1.ws.send(JSON.stringify({ t: "join", room: "squad_ehp" }));
        c2.ws.send(JSON.stringify({ t: "join", room: "squad_ehp" }));
        await new Promise((r) => setTimeout(r, 100));

        // Negative hp clamps to 0.
        c1.ws.send(JSON.stringify({ t: "ehp", id: 102, hp: -42, x: 11.2, y: 22.8 }));
        const negEhp = await waitForMsg(c2.msgs, (m) => m.t === "ehp" && m.id === 102);
        if (!negEhp) throw new Error("party ehp (negative hp) not relayed");
        if (negEhp.hp !== 0) throw new Error(`expected negative hp clamped to 0, got ${negEhp.hp}`);

        // Oversized hp clamps to 1e7.
        c1.ws.send(JSON.stringify({ t: "ehp", id: 103, hp: 999999999, x: 1, y: 2 }));
        const hiEhp = await waitForMsg(c2.msgs, (m) => m.t === "ehp" && m.id === 103);
        if (!hiEhp) throw new Error("party ehp (oversized hp) not relayed");
        if (hiEhp.hp !== 1e7) throw new Error(`expected oversized hp clamped to 1e7, got ${hiEhp.hp}`);

        // Valid hp passes through.
        c1.ws.send(JSON.stringify({ t: "ehp", id: 104, hp: 2500, x: 5.5, y: 6.5 }));
        const okEhp = await waitForMsg(c2.msgs, (m) => m.t === "ehp" && m.id === 104);
        if (!okEhp || okEhp.hp !== 2500) {
          throw new Error(`expected valid hp=2500, got ${JSON.stringify(okEhp)}`);
        }
      } finally {
        c1.ws.close();
        c2.ws.close();
      }
    });

    await check("wevent blocked in lobby, relayed in private party room with clamped prog", async () => {
      const c1 = await openWs(token);
      const c2 = await openWs(token2);
      try {
        // Blocked in lobby.
        c1.ws.send(JSON.stringify({ t: "wevent", et: 2, x: 100, y: 200, prog: 0.5, done: false }));
        const lobbyEv = await waitForMsg(c2.msgs, (m) => m.t === "wevent", 300);
        if (lobbyEv) throw new Error("lobby wevent should have been blocked");

        // Join shared party room.
        c1.ws.send(JSON.stringify({ t: "join", room: "squad_wevent" }));
        c2.ws.send(JSON.stringify({ t: "join", room: "squad_wevent" }));
        await new Promise((r) => setTimeout(r, 100));

        // Out-of-range prog clamps to [0, 1].
        c1.ws.send(JSON.stringify({ t: "wevent", et: 3, x: 10, y: 20, prog: -0.75, done: false }));
        const lowEv = await waitForMsg(c2.msgs, (m) => m.t === "wevent" && m.et === 3);
        if (!lowEv) throw new Error("party wevent (negative prog) not relayed");
        if (lowEv.prog !== 0) throw new Error(`expected negative prog clamped to 0, got ${lowEv.prog}`);

        c1.ws.send(JSON.stringify({ t: "wevent", et: 4, x: 30, y: 40, prog: 2.5, done: true }));
        const hiEv = await waitForMsg(c2.msgs, (m) => m.t === "wevent" && m.et === 4);
        if (!hiEv) throw new Error("party wevent (prog > 1) not relayed");
        if (hiEv.prog !== 1 || hiEv.done !== true) {
          throw new Error(`expected prog=1 and done=true, got ${JSON.stringify(hiEv)}`);
        }
      } finally {
        c1.ws.close();
        c2.ws.close();
      }
    });

    await check("revive blocked in lobby, relayed in private party room with verified JWT from", async () => {
      const c1 = await openWs(token);
      const c2 = await openWs(token2);
      try {
        // Blocked in lobby.
        c1.ws.send(JSON.stringify({ t: "revive", from: "spoofed_admin", target: "peer_id" }));
        const lobbyRev = await waitForMsg(c2.msgs, (m) => m.t === "revive", 300);
        if (lobbyRev) throw new Error("lobby revive should have been blocked");

        // Join shared party room.
        c1.ws.send(JSON.stringify({ t: "join", room: "squad_revive" }));
        c2.ws.send(JSON.stringify({ t: "join", room: "squad_revive" }));
        await new Promise((r) => setTimeout(r, 100));

        // Spoofed `from` MUST be overwritten with verified JWT ws.user.id.
        const longTarget = "t_" + "x".repeat(100);
        c1.ws.send(JSON.stringify({ t: "revive", from: "spoofed_admin", target: longTarget }));
        const revMsg = await waitForMsg(c2.msgs, (m) => m.t === "revive");
        if (!revMsg) throw new Error("party revive was not relayed");
        if (revMsg.from !== userId) {
          throw new Error(`expected verified JWT from='${userId}', got '${revMsg.from}'`);
        }
        if (revMsg.target.length !== 64) {
          throw new Error(`expected target truncated to 64 chars, got ${revMsg.target.length}`);
        }
      } finally {
        c1.ws.close();
        c2.ws.close();
      }
    });

    await check("POST /leaderboard auth/anti-cheat and GET /leaderboard/daily sorting", async () => {
      const today = new Date().toISOString().slice(0, 10);

      // Unauthenticated request must return 401.
      const unauth = await post("/leaderboard", { date: today, mode: 3, wave: 5, kills: 20, score: 1000 });
      if (unauth.status !== 401) throw new Error(`expected 401 unauth, got ${unauth.status}`);

      // Inflated score above anti-cheat bound (wave*100 + kills*25 + wave*500) must return 400.
      const inflated = await post(
        "/leaderboard",
        { date: today, mode: 3, wave: 2, kills: 10, score: 2 * 600 + 10 * 25 + 1 },
        token
      );
      if (inflated.status !== 400) throw new Error(`expected 400 inflated score, got ${inflated.status}`);

      // Submit two valid runs (higher score second to verify DESC sorting).
      const ok1 = await post(
        "/leaderboard",
        { date: today, mode: 3, wave: 3, kills: 40, score: 1500 },
        token
      );
      if (ok1.status !== 200) throw new Error(`expected 200 valid run 1, got ${ok1.status}`);
      const j1 = await ok1.json();
      if (!j1.ok || !j1.entry || j1.entry.score !== 1500) {
        throw new Error(`unexpected leaderboard response 1: ${JSON.stringify(j1)}`);
      }

      const ok2 = await post(
        "/leaderboard",
        { date: today, mode: 3, wave: 6, kills: 80, score: 3200 },
        token2
      );
      if (ok2.status !== 200) throw new Error(`expected 200 valid run 2, got ${ok2.status}`);

      const dailyRes = await get(`/leaderboard/daily?date=${today}&mode=3`);
      if (dailyRes.status !== 200) throw new Error(`expected 200 daily leaderboard, got ${dailyRes.status}`);
      const daily = await dailyRes.json();
      if (!daily.ok || daily.date !== today || daily.mode !== 3 || !Array.isArray(daily.entries)) {
        throw new Error(`unexpected daily payload: ${JSON.stringify(daily)}`);
      }
      if (daily.entries.length < 2) {
        throw new Error(`expected at least 2 entries, got ${daily.entries.length}`);
      }
      if (daily.entries[0].score !== 3200 || daily.entries[1].score !== 1500) {
        throw new Error(`expected DESC sort [3200, 1500], got [${daily.entries[0].score}, ${daily.entries[1].score}]`);
      }
    });

    await check("GET /rooms returns valid public room listing without PII", async () => {
      const c1 = await openWs(token);
      try {
        c1.ws.send(JSON.stringify({ t: "join", room: "public_check_room" }));
        await waitForMsg(c1.msgs, (m) => m.t === "joined" && m.room === "public_check_room");

        const r = await get("/rooms");
        if (r.status !== 200) throw new Error(`expected 200 /rooms, got ${r.status}`);
        const j = await r.json();
        if (!j.ok || !Number.isInteger(j.totalRooms) || !Array.isArray(j.rooms)) {
          throw new Error(`invalid /rooms payload: ${JSON.stringify(j)}`);
        }
        const found = j.rooms.find((rm) => rm.id === "public_check_room");
        if (!found || found.players !== 1 || found.isPrivate !== true) {
          throw new Error(`expected active room metadata, got ${JSON.stringify(j.rooms)}`);
        }
        const serialized = JSON.stringify(j);
        if (serialized.includes(email) || serialized.includes(email2) || serialized.includes("pass_hash")) {
          throw new Error("PII leaked in /rooms response");
        }
      } finally {
        c1.ws.close();
      }
    });

    await check("WS proj blocked in lobby, relayed in private party room with verified JWT from", async () => {
      const c1 = await openWs(token);
      const c2 = await openWs(token2);
      try {
        // Blocked in lobby.
        c1.ws.send(JSON.stringify({ t: "proj", from: "spoofed_id", x: 10, y: 20, vx: 300, vy: -150, col: 0x00ebff }));
        const lobbyProj = await waitForMsg(c2.msgs, (m) => m.t === "proj", 300);
        if (lobbyProj) throw new Error("lobby proj should have been blocked");

        // Join shared party room.
        c1.ws.send(JSON.stringify({ t: "join", room: "squad_proj" }));
        c2.ws.send(JSON.stringify({ t: "join", room: "squad_proj" }));
        await waitForMsg(c1.msgs, (m) => m.t === "joined" && m.room === "squad_proj");
        await waitForMsg(c2.msgs, (m) => m.t === "joined" && m.room === "squad_proj");

        // Spoofed `from` MUST be overwritten with verified JWT ws.user.id.
        c1.ws.send(JSON.stringify({ t: "proj", from: "spoofed_id", x: 10.5, y: 20.25, vx: 400, vy: -200, col: 0xff00aa }));
        const projMsg = await waitForMsg(c2.msgs, (m) => m.t === "proj");
        if (!projMsg) throw new Error("party proj was not relayed");
        if (projMsg.from !== userId) {
          throw new Error(`expected verified JWT from='${userId}', got '${projMsg.from}'`);
        }
        if (projMsg.col !== 0xff00aa) {
          throw new Error(`expected col=${0xff00aa}, got ${projMsg.col}`);
        }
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
