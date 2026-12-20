// NetClient — WebSocket client (RFC 6455) over Winsock with background thread.
#include "NetClient.h"

#ifdef _WIN32
// winsock2/ws2tcpip MUST be included before any windows.h header.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")
#endif

#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <chrono>
#include <random>
#include <algorithm>
#include <nlohmann/json.hpp>   // vendored in third_party/nlohmann/json.hpp

// ── Parameters ───────────────────────────────────────────────────────────────
static constexpr float  PEER_TIMEOUT  = 5.0f;   // expire peer after >5s without updates
static constexpr float  SEND_PERIOD   = 0.1f;   // 10x/s
static constexpr size_t MAX_OUT_QUEUE = 256;    // hard cap on outgoing queue

// ── ASCII helpers ────────────────────────────────────────────────────────────
static char asciiLower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
}

static std::string toLowerAscii(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = asciiLower(c);
    return out;
}

static bool hasCrlf(const std::string& s) {
    return s.find('\r') != std::string::npos || s.find('\n') != std::string::npos;
}

static bool hasControlOrSpace(const std::string& s) {
    for (unsigned char c : s) {
        if (c <= 0x20 || c == 0x7f) return true;
    }
    return false;
}

static bool parsePortStrict(const std::string& s, int& outPort) {
    if (s.empty() || s.size() > 5) return false;
    int val = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        val = val * 10 + (c - '0');
    }
    if (val < 1 || val > 65535) return false;
    outPort = val;
    return true;
}

// ── Strict ws:// URL parser ──────────────────────────────────────────────────
static bool parseWsUrl(const char* wsUrl, std::string& outHost, int& outPort, std::string& outPath) {
    if (!wsUrl || !*wsUrl) {
        outHost = "127.0.0.1";
        outPort = 9000;
        outPath = "/ws";
        return true;
    }

    std::string u(wsUrl);
    if (hasCrlf(u)) return false;

    size_t schemeSep = u.find("://");
    if (schemeSep == std::string::npos) return false;

    std::string scheme = toLowerAscii(u.substr(0, schemeSep));
    // Reject wss:// (no TLS in raw Winsock client) and any non-ws:// scheme.
    if (scheme == "wss" || scheme != "ws") return false;

    std::string rest = u.substr(schemeSep + 3);
    // Strip URL fragment if present.
    size_t hashPos = rest.find('#');
    if (hashPos != std::string::npos) rest.resize(hashPos);

    // Split host[:port] from path/query.
    size_t slashPos = rest.find('/');
    size_t queryPos = rest.find('?');
    std::string hostport;
    std::string path;
    if (slashPos == std::string::npos && queryPos == std::string::npos) {
        hostport = rest;
        path = "/";
    } else if (queryPos != std::string::npos && (slashPos == std::string::npos || queryPos < slashPos)) {
        hostport = rest.substr(0, queryPos);
        path = "/" + rest.substr(queryPos);
    } else {
        hostport = rest.substr(0, slashPos);
        path = rest.substr(slashPos);
    }

    std::string host;
    int port = 80; // RFC 6455 default port for ws://
    if (!hostport.empty() && hostport.front() == '[') {
        // Bracketed IPv6 literal: [::1] or [::1]:9000
        size_t closeBracket = hostport.find(']');
        if (closeBracket == std::string::npos) return false;
        host = hostport.substr(1, closeBracket - 1);
        if (closeBracket + 1 < hostport.size()) {
            if (hostport[closeBracket + 1] != ':') return false;
            if (!parsePortStrict(hostport.substr(closeBracket + 2), port)) return false;
        }
    } else {
        size_t colon = hostport.find(':');
        if (colon == std::string::npos) {
            host = hostport;
        } else {
            // Reject ambiguous multiple colons outside brackets.
            if (hostport.find(':', colon + 1) != std::string::npos) return false;
            host = hostport.substr(0, colon);
            if (!parsePortStrict(hostport.substr(colon + 1), port)) return false;
        }
    }

    if (host.empty() || hasCrlf(host) || hasCrlf(path) ||
        hasControlOrSpace(host) || hasControlOrSpace(path)) {
        return false;
    }

    outHost = host;
    outPort = port;
    outPath = path;
    return true;
}

// ── Public API (shared across platforms) ─────────────────────────────────────

NetClient::~NetClient() { shutdown(); }

bool NetClient::init(const char* myName, uint32_t myId, const char* wsUrl, const char* authToken) {
    return init(myName, std::to_string(myId), wsUrl, authToken);
}

#ifndef _WIN32

bool NetClient::init(const char*, const std::string&, const char*, const char*) {
    shutdown();
    enabled = false;
    connected_ = false;
    return false;
}

void NetClient::shutdown() {
    running_ = false;
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    enabled = false;
    connected_ = false;
    std::lock_guard<std::mutex> lk(mtx_);
    peersShared_.clear();
    snapshot_.clear();
    outQueue_.clear();
    chatIn_.clear();
    enemyDeathIn_.clear();
    enemyHpIn_.clear();
    worldEventIn_.clear();
    reviveIn_.clear();
    allyProjIn_.clear();
}

void NetClient::sendState(float x, float y, int charClass, int facing, bool moving, bool downed) {
    (void)x; (void)y; (void)charClass; (void)facing; (void)moving; (void)downed;
}
void NetClient::joinParty(const std::string& room) {
    if (room.empty()) return;
    std::lock_guard<std::mutex> lk(mtx_);
    room_ = room;
    peersShared_.clear();
}
std::string NetClient::currentRoom() const {
    std::lock_guard<std::mutex> lk(const_cast<std::mutex&>(mtx_));
    return room_;
}
void NetClient::sendChat(const std::string&) {}
std::vector<std::pair<std::string,std::string>> NetClient::drainChats() { return {}; }
void NetClient::sendEnemyDeath(uint32_t) {}
std::vector<uint32_t> NetClient::drainEnemyDeaths() { return {}; }
void NetClient::sendEnemyHp(uint32_t, float, float, float) {}
std::vector<NetEnemyHp> NetClient::drainEnemyHps() { return {}; }
void NetClient::sendWorldEvent(int, float, float, float, bool) {}
std::vector<NetWorldEventSync> NetClient::drainWorldEvents() { return {}; }
void NetClient::sendRevive(const std::string&) {}
std::vector<NetReviveEvent> NetClient::drainRevives() { return {}; }
void NetClient::sendAllyProjectile(float, float, float, float, uint32_t) {}
std::vector<NetAllyProjectile> NetClient::drainAllyProjectiles() { return {}; }
void NetClient::poll(float) {}
void NetClient::netThreadMain() {}

#else // _WIN32

// ── JSON helpers (nlohmann/json) ─────────────────────────────────────────────
static bool jsonNumber(const nlohmann::json& j, const char* key, double& out) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_number()) return false;
    out = it->get<double>();
    return true;
}

static bool jsonString(const nlohmann::json& j, const char* key, std::string& out) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return false;
    out = it->get<std::string>();
    return true;
}

// Accepts an ID field as either string ("u_a1b2c3d4e5f6") or JSON number.
static bool jsonIdString(const nlohmann::json& j, const char* key, std::string& out) {
    auto it = j.find(key);
    if (it == j.end()) return false;
    if (it->is_string()) {
        out = it->get<std::string>();
        return !out.empty();
    }
    if (it->is_number_unsigned()) {
        out = std::to_string(it->get<uint64_t>());
        return true;
    }
    if (it->is_number_integer()) {
        out = std::to_string(it->get<int64_t>());
        return true;
    }
    if (it->is_number_float()) {
        double v = it->get<double>();
        if (!std::isfinite(v)) return false;
        out = std::to_string(static_cast<int64_t>(v));
        return true;
    }
    return false;
}

// ── Base64 (for Sec-WebSocket-Key / Sec-WebSocket-Accept) ────────────────────
static std::string base64(const unsigned char* data, int len) {
    static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int i = 0;
    while (i < len) {
        int b0 = data[i++];
        int b1 = (i < len) ? data[i++] : -1;
        int b2 = (i < len) ? data[i++] : -1;
        out.push_back(tbl[b0 >> 2]);
        out.push_back(tbl[((b0 & 0x03) << 4) | (b1 >= 0 ? (b1 >> 4) : 0)]);
        out.push_back(b1 >= 0 ? tbl[((b1 & 0x0f) << 2) | (b2 >= 0 ? (b2 >> 6) : 0)] : '=');
        out.push_back(b2 >= 0 ? tbl[b2 & 0x3f] : '=');
    }
    return out;
}

// ── SHA1 (RFC 3174) — used to validate Sec-WebSocket-Accept ──────────────────
static void sha1(const unsigned char* msg, size_t len, unsigned char digest[20]) {
    uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE, h3 = 0x10325476, h4 = 0xC3D2E1F0;
    size_t total = ((len + 9 + 63) / 64) * 64;
    std::vector<unsigned char> buf(total);
    std::memcpy(buf.data(), msg, len);
    buf[len] = 0x80;
    uint64_t bits = (uint64_t)len * 8;
    for (int i = 0; i < 8; ++i) buf[total - 1 - i] = (unsigned char)(bits >> (i * 8));
    for (size_t off = 0; off < total; off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            w[i] = ((uint32_t)buf[off + i * 4] << 24) |
                   ((uint32_t)buf[off + i * 4 + 1] << 16) |
                   ((uint32_t)buf[off + i * 4 + 2] << 8) |
                   ((uint32_t)buf[off + i * 4 + 3]);
        }
        for (int i = 16; i < 80; ++i) {
            uint32_t x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
            w[i] = (x << 1) | (x >> 31);
        }
        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t t = ((a << 5) | (a >> 27)) + f + e + k + w[i];
            e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = t;
        }
        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }
    auto put = [&](int idx, uint32_t v) {
        digest[idx] = (unsigned char)(v >> 24);
        digest[idx + 1] = (unsigned char)(v >> 16);
        digest[idx + 2] = (unsigned char)(v >> 8);
        digest[idx + 3] = (unsigned char)v;
    };
    put(0, h0); put(4, h1); put(8, h2); put(12, h3); put(16, h4);
}

static const char WS_GUID[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

// ASCII case-insensitive HTTP header extraction (handles nginx/HTTP2 lowercase headers).
static std::string getHeader(const std::string& resp, const char* name) {
    if (!name || !*name) return "";
    size_t nameLen = std::strlen(name);
    size_t lineStart = resp.find("\r\n");
    while (lineStart != std::string::npos) {
        lineStart += 2; // skip "\r\n"
        size_t lineEnd = resp.find("\r\n", lineStart);
        if (lineEnd == std::string::npos || lineEnd == lineStart) break; // end of headers

        size_t lineLen = lineEnd - lineStart;
        if (lineLen > nameLen && resp[lineStart + nameLen] == ':') {
            bool match = true;
            for (size_t i = 0; i < nameLen; ++i) {
                if (asciiLower(resp[lineStart + i]) != asciiLower(name[i])) {
                    match = false;
                    break;
                }
            }
            if (match) {
                size_t valStart = lineStart + nameLen + 1;
                while (valStart < lineEnd && (resp[valStart] == ' ' || resp[valStart] == '\t'))
                    ++valStart;
                size_t valEnd = lineEnd;
                while (valEnd > valStart && (resp[valEnd - 1] == ' ' || resp[valEnd - 1] == '\t'))
                    --valEnd;
                return resp.substr(valStart, valEnd - valStart);
            }
        }
        lineStart = lineEnd;
    }
    return "";
}

// Cryptographic RNG for WebSocket masking keys and Sec-WebSocket-Key.
static void randomBytes(unsigned char* out, size_t len) {
    if (!out || len == 0) return;
    NTSTATUS st = BCryptGenRandom(nullptr, out, static_cast<ULONG>(len),
                                  BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (st == 0) return;
    // Fallback to std::random_device if BCrypt fails.
    std::random_device rd;
    for (size_t i = 0; i < len; ++i) {
        out[i] = static_cast<unsigned char>(rd() & 0xff);
    }
}

static bool sendAll(SOCKET s, const char* data, int len) {
    int sent = 0;
    while (sent < len) {
        int n = send(s, data + sent, len - sent, 0);
        if (n <= 0) {
            if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) continue;
            return false;
        }
        sent += n;
    }
    return true;
}

static bool wsSendText(SOCKET s, const std::string& payload) {
    std::string frame;
    frame.push_back((char)0x81); // FIN + opcode text
    size_t len = payload.size();
    if (len < 126) {
        frame.push_back((char)(0x80 | len));
    } else if (len < 65536) {
        frame.push_back((char)(0x80 | 126));
        frame.push_back((char)((len >> 8) & 0xff));
        frame.push_back((char)(len & 0xff));
    } else {
        frame.push_back((char)(0x80 | 127));
        for (int i = 7; i >= 0; --i) frame.push_back((char)((len >> (8 * i)) & 0xff));
    }
    unsigned char mask[4];
    randomBytes(mask, sizeof(mask));
    frame.append((const char*)mask, 4);
    size_t base = frame.size();
    frame.resize(base + len);
    for (size_t i = 0; i < len; ++i)
        frame[base + i] = (char)((unsigned char)payload[i] ^ mask[i % 4]);
    return sendAll(s, frame.data(), (int)frame.size());
}

static bool wsSendControl(SOCKET s, unsigned char opcode, const std::string& payload) {
    // RFC 6455 section 5.5: control frame payload MUST be <= 125 bytes.
    size_t plen = payload.size() > 125 ? 125 : payload.size();
    std::string frame;
    frame.push_back((char)(0x80 | opcode));
    frame.push_back((char)(0x80 | (plen & 0x7f)));
    unsigned char mask[4];
    randomBytes(mask, sizeof(mask));
    frame.append((const char*)mask, 4);
    size_t base = frame.size();
    frame.resize(base + plen);
    for (size_t i = 0; i < plen; ++i)
        frame[base + i] = (char)((unsigned char)payload[i] ^ mask[i % 4]);
    return sendAll(s, frame.data(), (int)frame.size());
}

// Non-blocking connect with select() polling so shutdown() interrupts promptly.
static bool connectInterruptible(SOCKET s, const sockaddr* addr, int addrLen,
                                 const std::atomic<bool>& running, int timeoutMs) {
    u_long nonBlocking = 1;
    if (ioctlsocket(s, FIONBIO, &nonBlocking) != 0) return false;

    int rc = connect(s, addr, addrLen);
    if (rc == 0) {
        u_long blocking = 0;
        ioctlsocket(s, FIONBIO, &blocking);
        return true;
    }
    if (WSAGetLastError() != WSAEWOULDBLOCK) return false;

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (running.load()) {
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return false;

        fd_set wfds, efds;
        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        FD_SET(s, &wfds);
        FD_SET(s, &efds);

        timeval tv{};
        tv.tv_sec  = 0;
        tv.tv_usec = 50 * 1000; // 50ms slices to notice shutdown() promptly

        int sel = select(0, nullptr, &wfds, &efds, &tv);
        if (sel > 0) {
            if (FD_ISSET(s, &efds)) return false;
            if (FD_ISSET(s, &wfds)) {
                int soErr = 0;
                int soLen = sizeof(soErr);
                if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&soErr, &soLen) != 0 || soErr != 0)
                    return false;
                u_long blocking = 0;
                ioctlsocket(s, FIONBIO, &blocking);
                return true;
            }
        } else if (sel == SOCKET_ERROR) {
            return false;
        }
    }
    return false;
}

// ─── Public API ──────────────────────────────────────────────────────────────

bool NetClient::init(const char* myName, const std::string& myId,
                     const char* wsUrl, const char* authToken) {
    // Guard against re-init while a thread is still running (prevents std::terminate).
    if (thread_.joinable() || running_.load()) shutdown();

    std::string host, path;
    int port = 80;
    if (!parseWsUrl(wsUrl, host, port, path)) {
        enabled = false;
        return false;
    }

    std::string tok = authToken ? authToken : "";
    if (hasCrlf(tok)) {
        enabled = false;
        return false;
    }

    {
        std::lock_guard<std::mutex> lk(mtx_);
        myId_ = myId;
        std::memset(myName_, 0, sizeof(myName_));
        if (myName) std::strncpy(myName_, myName, sizeof(myName_) - 1);
        host_  = host;
        port_  = port;
        path_  = path;
        token_ = tok;
        lastSend_ = std::chrono::steady_clock::now() - std::chrono::seconds(1);
    }

    running_ = true;
    enabled  = true;
    try {
        thread_ = std::thread(&NetClient::netThreadMain, this);
    } catch (...) {
        running_ = false;
        enabled  = false;
        return false;
    }
    return true;
}

void NetClient::shutdown() {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        running_ = false;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    enabled    = false;
    connected_ = false;
    std::lock_guard<std::mutex> lk(mtx_);
    peersShared_.clear();
    snapshot_.clear();
    outQueue_.clear();
    chatIn_.clear();
    enemyDeathIn_.clear();
    enemyHpIn_.clear();
    worldEventIn_.clear();
    reviveIn_.clear();
    allyProjIn_.clear();
}

void NetClient::sendState(float x, float y, int charClass, int facing, bool moving, bool downed) {
    if (!enabled) return;
    auto now = std::chrono::steady_clock::now();
    float elapsed = std::chrono::duration<float>(now - lastSend_).count();
    if (elapsed < SEND_PERIOD) return;
    lastSend_ = now;

    const char* a = moving ? (facing < 0 ? "wl" : "wr") : "i";
    nlohmann::json j = {
        {"t", "state"},
        {"id", myId_},
        {"x", std::round(x * 10.0f) / 10.0f},
        {"y", std::round(y * 10.0f) / 10.0f},
        {"a", a},
        {"c", charClass},
        {"n", myName_}
    };
    if (downed) j["down"] = true;

    std::lock_guard<std::mutex> lk(mtx_);
    if (outQueue_.size() < MAX_OUT_QUEUE) outQueue_.push_back(j.dump());
}

void NetClient::joinParty(const std::string& room) {
    if (room.empty()) return;
    std::lock_guard<std::mutex> lk(mtx_);
    room_ = room;
    peersShared_.clear();
    if (outQueue_.size() < MAX_OUT_QUEUE) {
        outQueue_.push_back(nlohmann::json{{"t", "join"}, {"room", room}}.dump());
    }
}

std::string NetClient::currentRoom() const {
    std::lock_guard<std::mutex> lk(const_cast<std::mutex&>(mtx_));
    return room_;
}

void NetClient::sendChat(const std::string& text) {
    if (!enabled || text.empty()) return;
    nlohmann::json j = {
        {"t", "chat"},
        {"id", myId_},
        {"text", text.substr(0, 200)}
    };
    std::lock_guard<std::mutex> lk(mtx_);
    if (outQueue_.size() < MAX_OUT_QUEUE) outQueue_.push_back(j.dump());
}

std::vector<std::pair<std::string,std::string>> NetClient::drainChats() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<std::pair<std::string,std::string>> out(chatIn_.begin(), chatIn_.end());
    chatIn_.clear();
    return out;
}

void NetClient::sendEnemyDeath(uint32_t enemyId) {
    if (!enabled) return;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "{\"t\":\"edeath\",\"id\":%u}", enemyId);
    std::lock_guard<std::mutex> lk(mtx_);
    if (outQueue_.size() < MAX_OUT_QUEUE) outQueue_.push_back(buf);
}

std::vector<uint32_t> NetClient::drainEnemyDeaths() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<uint32_t> out(enemyDeathIn_.begin(), enemyDeathIn_.end());
    enemyDeathIn_.clear();
    return out;
}

void NetClient::sendEnemyHp(uint32_t enemyId, float hp, float x, float y) {
    if (!enabled) return;
    nlohmann::json j = {
        {"t", "ehp"},
        {"id", enemyId},
        {"hp", std::round(hp * 10.0f) / 10.0f},
        {"x", std::round(x * 10.0f) / 10.0f},
        {"y", std::round(y * 10.0f) / 10.0f}
    };
    std::lock_guard<std::mutex> lk(mtx_);
    if (outQueue_.size() < MAX_OUT_QUEUE) outQueue_.push_back(j.dump());
}

std::vector<NetEnemyHp> NetClient::drainEnemyHps() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<NetEnemyHp> out(enemyHpIn_.begin(), enemyHpIn_.end());
    enemyHpIn_.clear();
    return out;
}

void NetClient::sendWorldEvent(int eventType, float x, float y, float progress, bool done) {
    if (!enabled) return;
    nlohmann::json j = {
        {"t", "wevent"},
        {"type", eventType},
        {"x", std::round(x * 10.0f) / 10.0f},
        {"y", std::round(y * 10.0f) / 10.0f},
        {"progress", std::round(progress * 100.0f) / 100.0f},
        {"done", done}
    };
    std::lock_guard<std::mutex> lk(mtx_);
    if (outQueue_.size() < MAX_OUT_QUEUE) outQueue_.push_back(j.dump());
}

std::vector<NetWorldEventSync> NetClient::drainWorldEvents() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<NetWorldEventSync> out(worldEventIn_.begin(), worldEventIn_.end());
    worldEventIn_.clear();
    return out;
}

void NetClient::sendRevive(const std::string& targetId) {
    if (!enabled || targetId.empty()) return;
    nlohmann::json j = {
        {"t", "revive"},
        {"from", myId_},
        {"target", targetId}
    };
    std::lock_guard<std::mutex> lk(mtx_);
    if (outQueue_.size() < MAX_OUT_QUEUE) outQueue_.push_back(j.dump());
}

std::vector<NetReviveEvent> NetClient::drainRevives() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<NetReviveEvent> out(reviveIn_.begin(), reviveIn_.end());
    reviveIn_.clear();
    return out;
}

void NetClient::sendAllyProjectile(float x, float y, float vx, float vy, uint32_t col) {
    if (!enabled) return;
    nlohmann::json j = {
        {"t", "proj"},
        {"x", std::round(x * 10.0f) / 10.0f},
        {"y", std::round(y * 10.0f) / 10.0f},
        {"vx", std::round(vx * 10.0f) / 10.0f},
        {"vy", std::round(vy * 10.0f) / 10.0f},
        {"col", col & 0xFFFFFFu}
    };
    std::lock_guard<std::mutex> lk(mtx_);
    if (outQueue_.size() < MAX_OUT_QUEUE) outQueue_.push_back(j.dump());
}

std::vector<NetAllyProjectile> NetClient::drainAllyProjectiles() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<NetAllyProjectile> out(allyProjIn_.begin(), allyProjIn_.end());
    allyProjIn_.clear();
    return out;
}

void NetClient::poll(float dt) {
    std::lock_guard<std::mutex> lk(mtx_);
    for (auto& p : peersShared_) p.lastSeen += dt;
    for (size_t i = 0; i < peersShared_.size();) {
        if (peersShared_[i].lastSeen > PEER_TIMEOUT)
            peersShared_.erase(peersShared_.begin() + i);
        else ++i;
    }
    snapshot_ = peersShared_;
}

// ─── Network thread ──────────────────────────────────────────────────────────

void NetClient::netThreadMain() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { connected_ = false; return; }

    auto waitReconnect = [this]() {
        std::unique_lock<std::mutex> lk(mtx_);
        cv_.wait_for(lk, std::chrono::seconds(2), [this]() { return !running_.load(); });
    };

    std::string host, path, token, myId;
    int port = 80;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        host  = host_;
        port  = port_;
        path  = path_;
        token = token_;
        myId  = myId_;
    }

    while (running_) {
        // ── Resolve + non-blocking TCP connect ────────────────────────────────
        char portStr[16];
        std::snprintf(portStr, sizeof(portStr), "%d", port);
        addrinfo hints{};
        hints.ai_family   = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* res = nullptr;
        if (getaddrinfo(host.c_str(), portStr, &hints, &res) != 0 || !res) {
            waitReconnect();
            continue;
        }

        SOCKET s = INVALID_SOCKET;
        for (addrinfo* ai = res; ai != nullptr && running_; ai = ai->ai_next) {
            s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
            if (s == INVALID_SOCKET) continue;

            // Set send/receive timeouts immediately after socket creation (before handshake).
            DWORD ioTo = 5000;
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ioTo, sizeof(ioTo));
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&ioTo, sizeof(ioTo));

            if (connectInterruptible(s, ai->ai_addr, (int)ai->ai_addrlen, running_, 4000)) {
                break;
            }
            closesocket(s);
            s = INVALID_SOCKET;
        }
        freeaddrinfo(res);

        if (s == INVALID_SOCKET) {
            if (running_) waitReconnect();
            continue;
        }

        // ── WebSocket handshake ───────────────────────────────────────────────
        unsigned char keyBytes[16];
        randomBytes(keyBytes, sizeof(keyBytes));
        std::string key = base64(keyBytes, 16);

        std::string authHeader;
        if (!token.empty()) authHeader = "Authorization: Bearer " + token + "\r\n";

        std::string hostHdr = (port == 80) ? host : (host + ":" + portStr);
        int baseSize = 256 + (int)path.size() + (int)hostHdr.size() +
                       (int)authHeader.size() + (int)key.size();
        std::vector<char> req(baseSize);
        int reqLen = std::snprintf(req.data(), req.size(),
            "GET %s HTTP/1.1\r\n"
            "Host: %s\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "%s"
            "Sec-WebSocket-Key: %s\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n",
            path.c_str(), hostHdr.c_str(), authHeader.c_str(), key.c_str());
        if (reqLen <= 0 || reqLen >= (int)req.size() || !sendAll(s, req.data(), reqLen)) {
            closesocket(s);
            if (running_) waitReconnect();
            continue;
        }

        std::string resp;
        bool ok = false;
        {
            char tmp[1024];
            for (int tries = 0; tries < 100 && running_; ++tries) {
                int n = recv(s, tmp, sizeof(tmp), 0);
                if (n <= 0) break;
                resp.append(tmp, n);
                if (resp.size() > 65536) break;
                if (resp.find("\r\n\r\n") != std::string::npos) { ok = true; break; }
            }
        }
        if (!ok || resp.find(" 101") == std::string::npos) {
            closesocket(s);
            if (running_) waitReconnect();
            continue;
        }

        // Validate Sec-WebSocket-Accept (RFC 6455, case-insensitive header lookup).
        {
            std::string accept = getHeader(resp, "Sec-WebSocket-Accept");
            std::string concat = key + WS_GUID;
            unsigned char digest[20];
            sha1((const unsigned char*)concat.data(), concat.size(), digest);
            std::string expected = base64(digest, 20);
            if (accept != expected) {
                closesocket(s);
                if (running_) waitReconnect();
                continue;
            }
        }

        // ── Connected ─────────────────────────────────────────────────────────
        connected_ = true;
        DWORD rcvTo = 50;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&rcvTo, sizeof(rcvTo));
        {
            std::string r;
            { std::lock_guard<std::mutex> lk(mtx_); r = room_; }
            wsSendText(s, nlohmann::json{{"t", "join"}, {"room", r}}.dump());
        }

        std::string rx;
        size_t hdrEnd = resp.find("\r\n\r\n");
        if (hdrEnd != std::string::npos && hdrEnd + 4 < resp.size())
            rx.append(resp.substr(hdrEnd + 4));

        auto lastPing = std::chrono::steady_clock::now();
        bool alive = true;

        while (running_ && alive) {
            // 1) Flush outgoing queue
            {
                std::deque<std::string> out;
                { std::lock_guard<std::mutex> lk(mtx_); out.swap(outQueue_); }
                for (auto& m : out) {
                    if (!wsSendText(s, m)) { alive = false; break; }
                }
            }
            if (!alive) break;

            // 2) Periodic ping
            auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration<float>(now - lastPing).count() > 15.0f) {
                lastPing = now;
                if (!wsSendControl(s, 0x9, "")) { alive = false; break; }
            }

            // 3) Receive and parse WebSocket frames
            char tmp[2048];
            int n = recv(s, tmp, sizeof(tmp), 0);
            if (n == 0) { alive = false; break; }
            if (n == SOCKET_ERROR) {
                int e = WSAGetLastError();
                if (e == WSAETIMEDOUT || e == WSAEWOULDBLOCK) continue;
                alive = false;
                break;
            }
            rx.append(tmp, n);
            static constexpr size_t MAX_RX = 8 * 1024 * 1024;
            if (rx.size() > MAX_RX) { alive = false; break; }

            for (;;) {
                if (rx.size() < 2) break;
                unsigned char b0 = (unsigned char)rx[0];
                unsigned char b1 = (unsigned char)rx[1];
                bool fin = (b0 & 0x80) != 0;
                unsigned char opcode = b0 & 0x0f;
                bool masked = (b1 & 0x80) != 0;
                uint64_t len = b1 & 0x7f;
                size_t pos = 2;
                if (len == 126) {
                    if (rx.size() < 4) break;
                    len = ((unsigned char)rx[2] << 8) | (unsigned char)rx[3];
                    pos = 4;
                } else if (len == 127) {
                    if (rx.size() < 10) break;
                    len = 0;
                    for (int i = 0; i < 8; ++i) len = (len << 8) | (unsigned char)rx[2 + i];
                    pos = 10;
                }
                unsigned char mk[4] = {0, 0, 0, 0};
                if (masked) {
                    if (rx.size() < pos + 4) break;
                    for (int i = 0; i < 4; ++i) mk[i] = (unsigned char)rx[pos + i];
                    pos += 4;
                }
                if (len > rx.size() - pos) break; // incomplete frame or malicious length

                std::string payload = rx.substr(pos, (size_t)len);
                if (masked) {
                    for (size_t i = 0; i < payload.size(); ++i)
                        payload[i] = (char)((unsigned char)payload[i] ^ mk[i % 4]);
                }
                rx.erase(0, pos + (size_t)len);

                if (opcode == 0x8) { alive = false; break; }                 // close
                else if (opcode == 0x9) { wsSendControl(s, 0xA, payload); }  // ping -> pong
                else if (opcode == 0xA) { /* pong */ }
                else if (opcode == 0x1 && fin) {                             // complete text frame
                    nlohmann::json j = nlohmann::json::parse(payload, nullptr, false);
                    if (!j.is_discarded() && j.is_object()) {
                        std::string tt;
                        jsonString(j, "t", tt);
                        std::string pid;
                        if (tt == "peer" && jsonIdString(j, "id", pid)) {
                            double xd = 0, yd = 0, cd = 0;
                            std::string a, nm;
                            jsonNumber(j, "x", xd);
                            jsonNumber(j, "y", yd);
                            jsonNumber(j, "c", cd);
                            jsonString(j, "a", a);
                            jsonString(j, "n", nm);
                            bool down = false;
                            auto dit = j.find("down");
                            if (dit != j.end() && dit->is_boolean()) down = dit->get<bool>();
                            if (pid != myId) {
                                std::lock_guard<std::mutex> lk(mtx_);
                                NetPeer* peer = nullptr;
                                for (auto& p : peersShared_) {
                                    if (p.id == pid) { peer = &p; break; }
                                }
                                if (!peer) {
                                    peersShared_.push_back(NetPeer{});
                                    peer = &peersShared_.back();
                                    peer->id = pid;
                                }
                                peer->x = (float)xd;
                                peer->y = (float)yd;
                                peer->charClass = (int)cd;
                                peer->moving = (a != "i" && !a.empty());
                                peer->facing = (a == "wl") ? -1 : 1;
                                peer->downed = down;
                                std::strncpy(peer->name, nm.c_str(), sizeof(peer->name) - 1);
                                peer->name[sizeof(peer->name) - 1] = 0;
                                peer->lastSeen = 0.0f;
                            }
                        } else if (tt == "chat" && jsonIdString(j, "id", pid)) {
                            std::string txt;
                            jsonString(j, "text", txt);
                            if (pid != myId && !txt.empty()) {
                                std::lock_guard<std::mutex> lk(mtx_);
                                chatIn_.push_back({ pid, txt });
                                if (chatIn_.size() > 32) chatIn_.pop_front();
                            }
                        } else if (tt == "edeath") {
                            double idd = 0;
                            if (jsonNumber(j, "id", idd)) {
                                std::lock_guard<std::mutex> lk(mtx_);
                                enemyDeathIn_.push_back((uint32_t)idd);
                                if (enemyDeathIn_.size() > 256) enemyDeathIn_.pop_front();
                            }
                        } else if (tt == "ehp") {
                            double idd = 0, hpd = 0, xd = 0, yd = 0;
                            if (jsonNumber(j, "id", idd) && jsonNumber(j, "hp", hpd)) {
                                jsonNumber(j, "x", xd);
                                jsonNumber(j, "y", yd);
                                std::lock_guard<std::mutex> lk(mtx_);
                                enemyHpIn_.push_back(NetEnemyHp{ (uint32_t)idd, (float)hpd, (float)xd, (float)yd });
                                if (enemyHpIn_.size() > 256) enemyHpIn_.pop_front();
                            }
                        } else if (tt == "wevent") {
                            double typed = 0, xd = 0, yd = 0, progd = 0;
                            if (jsonNumber(j, "type", typed)) {
                                jsonNumber(j, "x", xd);
                                jsonNumber(j, "y", yd);
                                jsonNumber(j, "progress", progd);
                                bool done = false;
                                auto doneIt = j.find("done");
                                if (doneIt != j.end() && doneIt->is_boolean()) done = doneIt->get<bool>();
                                std::lock_guard<std::mutex> lk(mtx_);
                                worldEventIn_.push_back(NetWorldEventSync{
                                    (int)typed, (float)xd, (float)yd, (float)progd, done
                                });
                                if (worldEventIn_.size() > 64) worldEventIn_.pop_front();
                            }
                        } else if (tt == "revive") {
                            std::string fromId, targetId;
                            if (jsonIdString(j, "from", fromId) && jsonIdString(j, "target", targetId)) {
                                if (fromId != myId) {
                                    std::lock_guard<std::mutex> lk(mtx_);
                                    reviveIn_.push_back(NetReviveEvent{ fromId, targetId });
                                    if (reviveIn_.size() > 32) reviveIn_.pop_front();
                                }
                            }
                        } else if (tt == "proj") {
                            std::string fromId;
                            double xd = 0, yd = 0, vxd = 0, vyd = 0, cold = 0x00EBFF;
                            if (jsonIdString(j, "from", fromId) && fromId != myId) {
                                jsonNumber(j, "x", xd);
                                jsonNumber(j, "y", yd);
                                jsonNumber(j, "vx", vxd);
                                jsonNumber(j, "vy", vyd);
                                jsonNumber(j, "col", cold);
                                uint32_t col = (cold >= 0.0 && cold <= 16777215.0)
                                                   ? static_cast<uint32_t>(cold)
                                                   : 0x00EBFFu;
                                std::lock_guard<std::mutex> lk(mtx_);
                                allyProjIn_.push_back(NetAllyProjectile{
                                    fromId, (float)xd, (float)yd, (float)vxd, (float)vyd, col
                                });
                                if (allyProjIn_.size() > 128) allyProjIn_.pop_front();
                            }
                        }
                    }
                }
                // Continuation frames (opcode == 0x0) and non-FIN text frames are safely ignored.
            }
        }

        connected_ = false;
        closesocket(s);
        if (running_) waitReconnect();
    }

    WSACleanup();
}

#endif // _WIN32
