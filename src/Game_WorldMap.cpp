// Game_WorldMap.cpp — Interactive World Map ([M]) with fog-of-war, event/portal
// markers, and Fast Travel across discovered regions.
#include "Game.h"
#include "Loc.h"
#include "UiFont.h"
#include <raylib.h>
#include <raymath.h>
#include <algorithm>
#include <cmath>
#include <string>

void Game::updateWorldMap() {
    if (!showWorldMap) return;

    auto isDiscovered = [&](const WorldRegion& r) {
        if (r.discovered) return true;
        int zid = static_cast<int>(r.zoneType);
        if (zid >= 0 && zid < 31 && (zonesVisitedSet & (1 << zid)) != 0) return true;
        return r.zoneType == currentZone || r.zoneType == currentRegion;
    };

    if (IsKeyPressed(KEY_ESCAPE) || input.isPressedOnce(Action::WorldMap)) {
        showWorldMap = false;
        return;
    }

    int count = static_cast<int>(worldRegions.size());
    if (count <= 0) return;

    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) || IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        worldMapSelected = (worldMapSelected + 1) % count;
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) || IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        worldMapSelected = (worldMapSelected - 1 + count) % count;
    }

    // Compute map rectangle (matches drawWorldMap layout)
    const int mapW = 760, mapH = 440;
    const int mapX = (screenWidth - mapW) / 2;
    const int mapY = (screenHeight - mapH) / 2 - 12;

    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const auto& r : worldRegions) {
        minX = std::min(minX, r.bounds.x);
        minY = std::min(minY, r.bounds.y);
        maxX = std::max(maxX, r.bounds.x + r.bounds.width);
        maxY = std::max(maxY, r.bounds.y + r.bounds.height);
    }
    float spanX = std::max(1.0f, maxX - minX);
    float spanY = std::max(1.0f, maxY - minY);

    Vector2 vm = virtualizeMousePos(GetMousePosition());
    bool clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    bool confirm = IsKeyPressed(KEY_ENTER);

    for (int i = 0; i < count; ++i) {
        const auto& r = worldRegions[i];
        float rx = mapX + 18 + (r.bounds.x - minX) / spanX * (mapW - 36);
        float ry = mapY + 52 + (r.bounds.y - minY) / spanY * (mapH - 72);
        float rw = r.bounds.width / spanX * (mapW - 36);
        float rh = r.bounds.height / spanY * (mapH - 72);
        if (vm.x >= rx && vm.x <= rx + rw && vm.y >= ry && vm.y <= ry + rh) {
            worldMapSelected = i;
            if (clicked) confirm = true;
        }
    }

    if (confirm && worldMapSelected >= 0 && worldMapSelected < count) {
        // Fast travel disabled during active boss encounter or Endgame Arena
        if (endgame.isActive() || finalBossAlive) {
            triggerPlayerSpeech(Loc::tr("MAP_LOCKED", "Viagem rapida bloqueada durante combate de boss/arena!"), 2.5f);
            showWorldMap = false;
            return;
        }
        auto& target = worldRegions[worldMapSelected];
        if (!isDiscovered(target) && target.zoneType != ZoneID::LARuins) {
            triggerPlayerSpeech(Loc::tr("MAP_LOCKED", "Regiao ainda nao descoberta!"), 2.2f);
            return;
        }
        Vector2 dest = (target.zoneType == ZoneID::LARuins)
            ? safeZoneCenter
            : Vector2{ target.bounds.x + target.bounds.width * 0.5f,
                       target.bounds.y + target.bounds.height * 0.5f };
        clampInsideOpenWorldBounds(dest, 180.0f);
        clearBlockingAt(dest, 90.0f);
        player.position = dest;
        camera.target = dest;
        currentRegion = target.zoneType;
        currentZone = target.zoneType;
        target.discovered = true;
        int zid = static_cast<int>(target.zoneType);
        if (zid >= 0 && zid < 31) zonesVisitedSet |= (1 << zid);
        audio.setZone(currentZone);
        audio.playPortal();
        owFadeTimer = 0.6f;
        owFadeText = target.name;
        showWorldMap = false;
        triggerPlayerSpeech(TextFormat("%s -> %s",
            Loc::tr("MAP_FAST_TRAVEL", "VIAGEM RAPIDA"), target.name.c_str()), 2.5f);
    }
}

void Game::drawWorldMap() const {
    if (!showWorldMap) return;

    auto isDiscovered = [&](const WorldRegion& r) {
        if (r.discovered) return true;
        int zid = static_cast<int>(r.zoneType);
        if (zid >= 0 && zid < 31 && (zonesVisitedSet & (1 << zid)) != 0) return true;
        return r.zoneType == currentZone || r.zoneType == currentRegion;
    };

    DrawRectangle(0, 0, screenWidth, screenHeight, ColorAlpha(BLACK, 0.78f));

    const int mapW = 760, mapH = 440;
    const int mapX = (screenWidth - mapW) / 2;
    const int mapY = (screenHeight - mapH) / 2 - 12;
    const Color C_cyan = { 0, 235, 255, 255 };

    DrawPanel(mapX, mapY, mapW, mapH, C_cyan, 0.96f);
    const char* title = Loc::tr("MAP_TITLE", "MAPA-MUNDI // VIAGEM RAPIDA");
    UiFont::draw(title, mapX + 20, mapY + 14, 22, C_cyan);

    const char* modeHint = endgame.isActive()
        ? Loc::tr("MAP_LOCKED", "Viagem rapida bloqueada na Arena")
        : Loc::tr("MAP_HINT", "[Clique / Enter] Viajar   [Setas] Selecionar   [M / ESC] Fechar");
    UiFont::draw(modeHint, mapX + mapW - UiFont::measure(modeHint, 12) - 18, mapY + 20, 12,
                 endgame.isActive() ? Color{255, 110, 90, 255} : ColorAlpha(WHITE, 0.72f));

    if (worldRegions.empty()) {
        const char* emptyMsg = "Mapa disponivel apenas no modo Mundo Aberto.";
        UiFont::draw(emptyMsg, mapX + mapW / 2 - UiFont::measure(emptyMsg, 16) / 2,
                     mapY + mapH / 2, 16, ColorAlpha(WHITE, 0.7f));
        return;
    }

    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const auto& r : worldRegions) {
        minX = std::min(minX, r.bounds.x);
        minY = std::min(minY, r.bounds.y);
        maxX = std::max(maxX, r.bounds.x + r.bounds.width);
        maxY = std::max(maxY, r.bounds.y + r.bounds.height);
    }
    float spanX = std::max(1.0f, maxX - minX);
    float spanY = std::max(1.0f, maxY - minY);

    auto worldToMap = [&](Vector2 wp) -> Vector2 {
        return {
            mapX + 18.0f + (wp.x - minX) / spanX * (mapW - 36.0f),
            mapY + 52.0f + (wp.y - minY) / spanY * (mapH - 72.0f)
        };
    };

    // Draw regions
    for (int i = 0; i < static_cast<int>(worldRegions.size()); ++i) {
        const auto& r = worldRegions[i];
        bool disc = isDiscovered(r) || r.zoneType == ZoneID::LARuins;
        bool sel  = (i == worldMapSelected);
        float rx = mapX + 18 + (r.bounds.x - minX) / spanX * (mapW - 36);
        float ry = mapY + 52 + (r.bounds.y - minY) / spanY * (mapH - 72);
        float rw = r.bounds.width / spanX * (mapW - 36);
        float rh = r.bounds.height / spanY * (mapH - 72);

        Color fill = disc
            ? ColorAlpha(r.mapColor, sel ? 0.45f : 0.24f)
            : Color{ 12, 16, 24, 220 };
        Color brd = sel ? GOLD : (disc ? ColorAlpha(r.mapColor, 0.85f) : ColorAlpha(GRAY, 0.35f));

        DrawRectangle((int)rx + 2, (int)ry + 2, (int)rw - 4, (int)rh - 4, fill);
        DrawRectangleLinesEx({ rx + 2, ry + 2, rw - 4, rh - 4 }, sel ? 2.5f : 1.0f, brd);

        const char* label = disc ? r.name.c_str() : "???";
        int lw = UiFont::measure(label, 12);
        UiFont::draw(label, (int)(rx + rw * 0.5f - lw * 0.5f), (int)(ry + rh * 0.5f - 6),
                     12, disc ? (sel ? WHITE : ColorAlpha(WHITE, 0.88f)) : ColorAlpha(GRAY, 0.65f));
    }

    // Safe Base marker
    Vector2 baseM = worldToMap(safeZoneCenter);
    DrawCircleV(baseM, 7.0f, Color{ 0, 255, 180, 220 });
    UiFont::draw(Loc::tr("MAP_BASE", "BASE"), (int)baseM.x + 10, (int)baseM.y - 6, 11, Color{ 0, 255, 180, 255 });

    // Active World Event marker
    if (worldEvents.current.active) {
        Vector2 evM = worldToMap(worldEvents.current.position);
        float pulse = 0.6f + 0.4f * std::sin((float)GetTime() * 6.0f);
        DrawCircleLines((int)evM.x, (int)evM.y, 10.0f + pulse * 4.0f, GOLD);
        DrawCircleV(evM, 4.5f, GOLD);
    }

    // Active Phase Portal marker
    if (owPortalOpen) {
        Vector2 pM = worldToMap(owPortalPos);
        DrawCircleLines((int)pM.x, (int)pM.y, 11.0f, Color{ 160, 120, 255, 255 });
        DrawCircleV(pM, 5.0f, Color{ 0, 235, 255, 255 });
    }

    // Player marker
    Vector2 plM = worldToMap(player.position);
    DrawCircleV(plM, 6.0f, WHITE);
    DrawCircleLines((int)plM.x, (int)plM.y, 9.0f, C_cyan);

    // Selected region summary footer
    if (worldMapSelected >= 0 && worldMapSelected < static_cast<int>(worldRegions.size())) {
        const auto& r = worldRegions[worldMapSelected];
        bool disc = isDiscovered(r) || r.zoneType == ZoneID::LARuins;
        const char* status = disc
            ? Loc::tr("MAP_FAST_TRAVEL", "PRONTO PARA VIAGEM RAPIDA")
            : Loc::tr("MAP_LOCKED", "NAO DESCOBERTA");
        Color sCol = disc ? Color{ 0, 255, 180, 255 } : Color{ 255, 140, 90, 255 };
        UiFont::draw(TextFormat("%s  —  %s", r.name.c_str(), status),
                     mapX + 20, mapY + mapH + 10, 14, sCol);
    }
}
