// Game_Network.cpp — multiplayer (NetClient), remote players, and party rooms.
// Extracted from Game.cpp. Same class Game.
#include "Game.h"
#include "../integration/steam/SteamIntegration.h"
#include <raylib.h>
#include <raymath.h>
#include <cmath>
#include <algorithm>
#include <string>
#include <cstdlib>

// ─── Multiplayer (NetClient) ─────────────────────────────────────────────────

static std::string g_cachedRoom = "lobby";

// WebSocket URL: defaults to direct local game-server (dev). In production,
// point KRONOSFALL_WS_URL at the gateway (e.g. ws://kronosfall.example.com/ws).
static std::string wsUrl() {
    const char* u = getenv("KRONOSFALL_WS_URL");
    return (u && *u) ? u : "ws://127.0.0.1:9000/ws";
}

void Game::startNetwork() {
    if (netActive || netPending_) return;
    netId = (uint32_t)GetRandomValue(1, 2000000000);
    // Server requires a valid JWT on the WS upgrade handshake. Wait for
    // StoreClient login to finish if not yet logged in.
    if (store.loggedIn()) {
        const std::string uid = store.userId();
        myNetId = uid.empty() ? std::to_string(netId) : uid;
        const std::string u = wsUrl();
        std::string pname = SteamIntegration::isAvailable()
            ? SteamIntegration::playerName()
            : std::string(Player::className(player.charClass));
        netActive = net.init(pname.c_str(), myNetId,
                             u.c_str(), store.token().c_str());
    } else {
        startStore();          // ensure login request is in flight
        netPending_ = true;
    }
}

void Game::pollStartNetwork() {
    if (netActive || !netPending_ || !store.loggedIn()) return;
    netPending_ = false;
    const std::string uid = store.userId();
    myNetId = uid.empty() ? std::to_string(netId) : uid;
    const std::string u = wsUrl();
    std::string pname = SteamIntegration::isAvailable()
        ? SteamIntegration::playerName()
        : std::string(Player::className(player.charClass));
    netActive = net.init(pname.c_str(), myNetId,
                         u.c_str(), store.token().c_str());
}

void Game::renderRemotePlayers() const {
    if (!net.enabled) return;
    Vector2 cam = camera.target;
    static const Color cols[6] = {
        {60,120,220,255},{220,80,140,255},{150,160,175,255},
        {120,80,220,255},{180,120,255,255},{200,130,60,255}
    };
    for (const auto& p : net.peers()) {
        if (std::fabs(p.x - cam.x) > 1100 || std::fabs(p.y - cam.y) > 700) continue;
        Color c = cols[(p.charClass >= 0 && p.charClass < 6) ? p.charClass : 0];
        DrawEllipse((int)p.x, (int)(p.y + 18), 14.0f, 5.0f, ColorAlpha(BLACK, 0.4f));
        DrawRectangle((int)p.x - 9, (int)p.y - 14, 18, 28, c);
        DrawCircle((int)p.x, (int)(p.y - 20), 9.0f, c);
        DrawCircleLines((int)p.x, (int)(p.y - 20), 9.0f, ColorAlpha(WHITE, 0.4f));
        int w = UiFont::measure(p.name, 11);
        DrawRectangle((int)p.x - w/2 - 3, (int)p.y - 42, w + 6, 14, ColorAlpha(BLACK, 0.6f));
        UiFont::draw(p.name, (int)p.x - w/2, (int)p.y - 40, 11, ColorAlpha(WHITE, 0.95f));
        DrawCircle((int)p.x + 11, (int)(p.y - 30), 3.0f, Color{0,255,80,255}); // online
    }
}

// ─── Party / Alliance ────────────────────────────────────────────────────────

void Game::updateParty() {
    pollStartNetwork();   // start WS as soon as JWT login finishes

    // Do not intercept party hotkeys/text input while another modal or chat is active.
    if (chatActive || inMainMenu || paused || dialogOpen || shopSystem.open ||
        craftingSystem.open || showInventory || showEquipment || showQuestLog ||
        showSkillTree || showLevelUpScreen || showEvolutionScreen) {
        partyPanel = false;
        return;
    }

    if (IsKeyPressed(KEY_O)) {
        partyPanel = !partyPanel;
        partyInput.clear();
        if (partyPanel) g_cachedRoom = net.currentRoom();
    }
    if (!partyPanel) return;

    if (IsKeyPressed(KEY_ESCAPE)) {
        partyPanel = false;
        partyInput.clear();
        return;
    }

    // Numeric party code input
    int ch = GetCharPressed();
    while (ch > 0) {
        if (ch >= '0' && ch <= '9' && partyInput.size() < 6) partyInput.push_back((char)ch);
        ch = GetCharPressed();
    }
    if (IsKeyPressed(KEY_BACKSPACE) && !partyInput.empty()) partyInput.pop_back();

    // ENTER joins typed group; L = public lobby; C = create group from netId
    if (IsKeyPressed(KEY_ENTER) && !partyInput.empty()) {
        if (netActive) {
            std::string room = "party_" + partyInput;
            net.joinParty(room);
            g_cachedRoom = room;
            triggerPlayerSpeech("Entrou no grupo " + partyInput, 2.5f);
        } else {
            triggerPlayerSpeech("Rede offline — conecte primeiro.", 2.5f);
        }
        partyPanel = false;
    }
    if (IsKeyPressed(KEY_L)) {
        if (netActive) {
            net.joinParty("lobby");
            g_cachedRoom = "lobby";
            triggerPlayerSpeech("Entrou na sala publica.", 2.0f);
        } else {
            triggerPlayerSpeech("Rede offline — conecte primeiro.", 2.5f);
        }
        partyPanel = false;
    }
    if (IsKeyPressed(KEY_C)) {
        if (netActive) {
            std::string code = std::to_string(1000 + (int)(netId % 9000));
            std::string room = "party_" + code;
            partyInput = code;
            net.joinParty(room);
            g_cachedRoom = room;
            triggerPlayerSpeech("Grupo criado! Codigo: " + code, 4.0f);
        } else {
            triggerPlayerSpeech("Rede offline — conecte primeiro.", 2.5f);
        }
        partyPanel = false;
    }
}

void Game::drawPartyPanel() const {
    Color C_cyan = {0,235,255,255};
    int allies = (int)net.peers().size();

    // Avoid locking net mutex every frame while the party panel is closed.
    if (!partyPanel) {
        bool isParty = (g_cachedRoom.rfind("party_", 0) == 0);
        const char* roomLbl = isParty ? g_cachedRoom.c_str() + 6 : "PUBLICO";
        UiFont::draw(TextFormat("GRUPO: %s  |  Aliados online: %d  [O]",
                 roomLbl, allies),
                 14, 30, 11, ColorAlpha(C_cyan, 0.6f));
        return;
    }

    std::string room = net.currentRoom();
    bool isParty = (room.rfind("party_", 0) == 0);
    const char* roomLbl = isParty ? room.c_str() + 6 : "PUBLICO";
    UiFont::draw(TextFormat("GRUPO: %s  |  Aliados online: %d  [O]",
             roomLbl, allies),
             14, 30, 11, ColorAlpha(C_cyan, 0.6f));

    int pw = 460, ph = 250;
    int px = screenWidth/2 - pw/2, py = screenHeight/2 - ph/2;
    DrawRectangle(0, 0, screenWidth, screenHeight, ColorAlpha(BLACK, 0.55f));
    DrawPanel(px, py, pw, ph, C_cyan, 0.95f);
    UiFont::draw("GRUPO / ALIANCA", px + 18, py + 14, 22, C_cyan);
    UiFont::draw("Jogue junto com amigos na mesma sala em tempo real.",
             px + 18, py + 44, 12, ColorAlpha(WHITE, 0.6f));

    int y = py + 78;
    UiFont::draw(TextFormat("Sala atual: %s", isParty ? roomLbl : "PUBLICO (lobby)"),
             px + 18, y, 14, C_cyan); y += 26;
    UiFont::draw(TextFormat("Aliados conectados: %d", allies), px + 18, y, 14,
             Color{0,230,120,255}); y += 30;

    UiFont::draw("Digite um codigo e ENTER para entrar num grupo:", px + 18, y, 12,
             ColorAlpha(WHITE, 0.7f)); y += 20;
    DrawRectangle(px + 18, y, 200, 26, ColorAlpha(BLACK, 0.5f));
    DrawRectangleLinesEx({(float)(px+18),(float)y,200,26}, 1.5f, C_cyan);
    UiFont::draw(partyInput.empty() ? "_" : partyInput.c_str(), px + 26, y + 5, 18, WHITE);
    y += 38;

    UiFont::draw("[C] Criar grupo privado   [L] Sala publica   [O] Fechar",
             px + 18, y, 12, ColorAlpha(C_cyan, 0.8f));
    y += 26;
    int shown = 0;
    for (const auto& p : net.peers()) {
        if (shown >= 4) break;
        UiFont::draw(TextFormat("- %s", p.name[0] ? p.name : "Operador"),
                 px + 26, y, 12, ColorAlpha(WHITE, 0.75f));
        y += 16; shown++;
    }
}
