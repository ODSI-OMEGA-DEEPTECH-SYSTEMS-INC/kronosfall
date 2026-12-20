// Game_PremiumStore.cpp — premium store (gems / Stripe via Node backend).
// Extracted from Game.cpp. Same class Game.
#include "Game.h"
#include <raylib.h>
#include <string>
#include <cstdlib>

// ─── Premium Store (Gems / Stripe via Node backend) ──────────────────────────

namespace {

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return s;
}

bool hasControlOrSpace(const std::string& s) {
    for (unsigned char c : s) {
        if (c <= 0x20 || c == 0x7f) return true;
    }
    return false;
}

bool parsePortStrict(const std::string& s, int& outPort) {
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

} // namespace

// REST API endpoint configuration. Default: direct local game-server (port 9000,
// plain HTTP, empty prefix). When KRONOSFALL_API_URL points at a gateway (e.g.
// "https://kronosfall.example.com" or "http://127.0.0.1:8080/api/"), normalize
// apiPrefix cleanly without double slashes and enforce valid port > 0.
static void applyApiConfig(StoreClient& store) {
    const char* raw = getenv("KRONOSFALL_API_URL");
    if (!raw || !*raw) return;

    std::string u = raw;
    size_t schemeSep = u.find("://");
    if (schemeSep == std::string::npos) return;

    std::string scheme = toLowerAscii(u.substr(0, schemeSep));
    if (scheme != "https" && scheme != "http") return;
    const bool tls = (scheme == "https");

    std::string rest = u.substr(schemeSep + 3);
    // Strip fragment and query string from base URL.
    size_t cut = rest.find_first_of("?#");
    if (cut != std::string::npos) rest.resize(cut);

    std::string path;
    size_t slash = rest.find('/');
    if (slash != std::string::npos) {
        path = rest.substr(slash);
        rest = rest.substr(0, slash);
    }

    std::string host;
    int port = tls ? 443 : 80;
    if (!rest.empty() && rest.front() == '[') {
        size_t closeBracket = rest.find(']');
        if (closeBracket == std::string::npos) return;
        host = rest.substr(1, closeBracket - 1);
        if (closeBracket + 1 < rest.size()) {
            if (rest[closeBracket + 1] != ':') return;
            if (!parsePortStrict(rest.substr(closeBracket + 2), port)) return;
        }
    } else {
        size_t colon = rest.find(':');
        if (colon == std::string::npos) {
            host = rest;
        } else {
            if (rest.find(':', colon + 1) != std::string::npos) return;
            host = rest.substr(0, colon);
            if (!parsePortStrict(rest.substr(colon + 1), port)) return;
        }
    }

    if (host.empty() || port <= 0 || hasControlOrSpace(host) || hasControlOrSpace(path)) return;

    // Strip trailing slashes from path so we never produce "//".
    while (!path.empty() && path.back() == '/') path.pop_back();

    // Normalize apiPrefix:
    //  - If URL already ends in /api or contains /api/... keep it as-is.
    //  - If pointing directly at dev game-server (:9000, HTTP, no path), prefix is "".
    //  - Otherwise assume nginx gateway and append "/api".
    std::string prefix;
    if (path == "/api" || path.rfind("/api/", 0) == 0) {
        prefix = path;
    } else if (path.empty() && !tls && port == 9000) {
        prefix = "";
    } else {
        prefix = path + "/api";
    }

    store.host      = host;
    store.port      = port;
    store.useTls    = tls;
    store.apiPrefix = prefix;
}

void Game::startStore() {
    if (storeStarted) return;
    storeStarted = true;
    applyApiConfig(store);

    const char* envEmail = getenv("KRONOSFALL_LOGIN_EMAIL");
    const char* envPass  = getenv("KRONOSFALL_LOGIN_PASSWORD");
    std::string email = envEmail ? envEmail : "player@kronosfall.local";
    std::string pass  = envPass  ? envPass  : "dummy123";
    store.loginAsync(email, pass);
    store.fetchStoreAsync();
}

void Game::updatePremiumStore(float dt) {
    // Refresh gems/inventory/boost state periodically while logged in.
    storeRefreshT -= dt;
    if (store.loggedIn() && storeRefreshT <= 0.0f) {
        storeRefreshT = 8.0f;
        store.refreshAsync();
    }

    // Premium tab is only available while the NPC shop is open.
    if (!shopSystem.open) { premiumView = false; return; }

    if (IsKeyPressed(KEY_P)) premiumView = !premiumView;
    if (!premiumView) return;

    auto items = store.items();
    int n = (int)items.size();
    if (n > 0) {
        if (IsKeyPressed(KEY_DOWN)) premiumSel = (premiumSel + 1) % n;
        if (IsKeyPressed(KEY_UP))   premiumSel = (premiumSel - 1 + n) % n;
        premiumSel = premiumSel % n;
        if (IsKeyPressed(KEY_ENTER) && store.loggedIn())
            store.buyItemAsync(items[premiumSel].id);
    }

    // Gem packs (Stripe Checkout). Keys 1..4 select pack.
    auto packs = store.packs();
    for (int i = 0; i < (int)packs.size() && i < 4; ++i) {
        if (IsKeyPressed(KEY_ONE + i) && store.loggedIn())
            store.buyGemsAsync(packs[i].id);
    }
}

void Game::drawPremiumStore() const {
    if (!shopSystem.open) return;

    if (!premiumView) {
        const char* hint = "[P]  LOJA PREMIUM (Gems)";
        int w = UiFont::measure(hint, 16);
        DrawRectangle(screenWidth/2 - w/2 - 10, 34, w + 20, 24, ColorAlpha(BLACK, 0.7f));
        UiFont::draw(hint, screenWidth/2 - w/2, 38, 16, Color{225,120,255,255});
        return;
    }

    Color C_mag  = {225,120,255,255};
    Color C_cyan = {0,235,255,255};
    int pw = 520, ph = 420;
    int px = screenWidth/2 - pw/2, py = screenHeight/2 - ph/2;
    DrawRectangle(0, 0, screenWidth, screenHeight, ColorAlpha(BLACK, 0.55f));
    DrawPanel(px, py, pw, ph, C_mag, 0.95f);

    UiFont::draw("LOJA PREMIUM", px + 18, py + 14, 24, C_mag);
    const char* gemsTxt = TextFormat("GEMS: %d", store.gems());
    UiFont::draw(gemsTxt, px + pw - UiFont::measure(gemsTxt, 18) - 18, py + 18, 18, C_mag);
    if (store.xpBoostActive()) {
        UiFont::draw("XP BOOST ATIVO", px + pw - 140, py + 42, 11, Color{0,255,140,255});
    }
    UiFont::draw(store.loggedIn() ? "[P] voltar  [SETAS] escolher  [ENTER] comprar  [1-4] comprar gems"
                              : "Conectando ao servidor da loja...",
             px + 18, py + 46, 11, ColorAlpha(WHITE, 0.6f));

    auto items = store.items();
    int y = py + 78;
    for (int i = 0; i < (int)items.size(); ++i) {
        bool sel   = (i == premiumSel);
        bool owned = store.ownsItem(items[i].id);
        if (sel) DrawRectangle(px + 12, y - 2, pw - 24, 26, ColorAlpha(C_mag, 0.18f));
        UiFont::draw(items[i].name.c_str(), px + 20, y, 16,
                 owned ? ColorAlpha(WHITE, 0.4f) : WHITE);
        const char* tag = owned ? "ADQUIRIDO" : TextFormat("%d gems", items[i].gems);
        UiFont::draw(tag, px + pw - UiFont::measure(tag, 14) - 20, y + 1, 14,
                 owned ? C_cyan : C_mag);
        y += 28;
    }

    y += 10;
    UiFont::draw("COMPRAR GEMS (pagamento seguro - Stripe):", px + 18, y, 13, C_cyan);
    y += 22;
    auto packs = store.packs();
    for (int i = 0; i < (int)packs.size() && i < 4; ++i) {
        UiFont::draw(TextFormat("[%d] %d gems  -  R$ %.2f", i + 1, packs[i].gems, packs[i].priceBRL),
                 px + 24, y, 14, ColorAlpha(WHITE, 0.9f));
        y += 22;
    }

    std::string msg = store.lastMessage();
    if (!msg.empty())
        UiFont::draw(msg.c_str(), px + 18, py + ph - 26, 12, C_cyan);
}
