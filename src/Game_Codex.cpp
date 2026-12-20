// Game_Codex.cpp — Interactive Codex / Bestiary ([N]) covering all 52 enemy types
// and Story Acts replay, supporting both Keyboard and Gamepad navigation.
#include "Game.h"
#include "UiFont.h"
#include <raylib.h>
#include <algorithm>
#include <string>

void Game::updateCodexMenu() {
    if (!showCodex) return;

    const bool gp = IsGamepadAvailable(0);
    bool close = IsKeyPressed(KEY_ESCAPE) || input.isPressedOnce(Action::Codex) ||
                 (gp && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT));
    if (close) {
        showCodex = false;
        return;
    }

    bool tabSwitch = IsKeyPressed(KEY_TAB) ||
                     (gp && (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1) ||
                             IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1)));
    if (tabSwitch) {
        codexTab = (codexTab + 1) % 2;
        codexCursor = 0;
        return;
    }

    int count = (codexTab == 0) ? CodexSystem::totalTypes() : static_cast<int>(storyActs.size());
    if (count <= 0) return;

    bool next = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) ||
                (gp && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN));
    bool prev = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) ||
                (gp && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP));
    bool pageNext = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) ||
                    (gp && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT));
    bool pagePrev = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) ||
                    (gp && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT));

    if (next)     codexCursor = (codexCursor + 1) % count;
    if (prev)     codexCursor = (codexCursor - 1 + count) % count;
    if (pageNext) codexCursor = std::min(count - 1, codexCursor + 8);
    if (pagePrev) codexCursor = std::max(0, codexCursor - 8);

    float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) {
        codexCursor = std::clamp(codexCursor - static_cast<int>(wheel), 0, count - 1);
    }
}

void Game::drawCodexMenu() const {
    if (!showCodex) return;

    DrawRectangle(0, 0, screenWidth, screenHeight, ColorAlpha(BLACK, 0.84f));
    const int pw = 820, ph = 500;
    const int px = (screenWidth - pw) / 2;
    const int py = (screenHeight - ph) / 2;
    const Color C_cyan = { 0, 235, 255, 255 };

    DrawPanel(px, py, pw, ph, C_cyan, 0.96f);
    UiFont::draw("CODEX // BESTIÁRIO & ATOS", px + 22, py + 14, 22, C_cyan);

    const char* statsTxt = TextFormat("DESCOBERTOS: %d/%d   ABATES: %d",
        codex.discoveredCount(), CodexSystem::totalTypes(), codex.totalKills());
    UiFont::draw(statsTxt, px + pw - UiFont::measure(statsTxt, 13) - 22, py + 20, 13, GOLD);

    // Tabs
    const char* tabLabels[2] = { "BESTIÁRIO (52 INIMIGOS)", "ATOS DA HISTÓRIA" };
    for (int t = 0; t < 2; ++t) {
        int tx = px + 22 + t * 240;
        int ty = py + 48;
        bool active = (codexTab == t);
        DrawRectangle(tx, ty, 228, 28, active ? ColorAlpha(C_cyan, 0.22f) : Color{14, 18, 28, 255});
        DrawRectangleLinesEx({ (float)tx, (float)ty, 228.0f, 28.0f }, active ? 2.0f : 1.0f,
                             active ? C_cyan : ColorAlpha(GRAY, 0.45f));
        UiFont::draw(tabLabels[t], tx + 14, ty + 7, 12, active ? WHITE : ColorAlpha(WHITE, 0.65f));
    }

    if (codexTab == 0) {
        const int visible = 12;
        int start = std::max(0, codexCursor - visible / 2);
        if (start + visible > CodexSystem::totalTypes())
            start = std::max(0, CodexSystem::totalTypes() - visible);

        int listX = px + 22, listY = py + 92, listW = 300;
        for (int i = 0; i < visible && (start + i) < CodexSystem::totalTypes(); ++i) {
            int id = start + i;
            bool disc = codex.isDiscovered(id);
            bool sel = (id == codexCursor);
            int ry = listY + i * 30;
            if (sel) DrawRectangle(listX, ry, listW, 26, ColorAlpha(C_cyan, 0.22f));
            CodexEntryInfo info = CodexSystem::entryInfo(id);
            const char* lbl = disc ? TextFormat("%02d. %s", id + 1, info.name)
                                   : TextFormat("%02d. ???", id + 1);
            UiFont::draw(lbl, listX + 8, ry + 5, 13,
                         sel ? GOLD : (disc ? WHITE : ColorAlpha(GRAY, 0.65f)));
            if (disc) {
                const char* kt = TextFormat("x%d", codex.killsFor(id));
                UiFont::draw(kt, listX + listW - UiFont::measure(kt, 12) - 8, ry + 6, 12,
                             ColorAlpha(C_cyan, 0.85f));
            }
        }

        // Detail card
        int dx = px + 344, dy = py + 92, dw = pw - 366, dh = 352;
        DrawPanel(dx, dy, dw, dh, ColorAlpha(C_cyan, 0.65f), 0.90f);
        CodexEntryInfo info = CodexSystem::entryInfo(codexCursor);
        bool disc = codex.isDiscovered(codexCursor);
        UiFont::draw(disc ? info.name : "AMEAÇA DESCONHECIDA", dx + 18, dy + 18, 22,
                     disc ? GOLD : ColorAlpha(GRAY, 0.8f));
        UiFont::draw(TextFormat("Facção: %s", disc ? info.faction : "???"), dx + 18, dy + 54, 14, C_cyan);
        UiFont::draw(TextFormat("Fraqueza: %s", disc ? info.weakness : "???"), dx + 18, dy + 80, 14,
                     Color{120, 255, 160, 255});
        UiFont::draw(TextFormat("Encontros: %d   |   Abates: %d",
            codex.encountersFor(codexCursor), codex.killsFor(codexCursor)),
            dx + 18, dy + 108, 13, ColorAlpha(WHITE, 0.85f));
        DrawLine(dx + 18, dy + 136, dx + dw - 18, dy + 136, ColorAlpha(C_cyan, 0.3f));
        UiFont::draw(disc ? info.lore : "Derrote ou enfrente este inimigo em campo para desbloquear o registro.",
                     dx + 18, dy + 154, 14, ColorAlpha(WHITE, 0.88f));
    } else {
        int ay = py + 96;
        if (storyActs.empty()) {
            UiFont::draw("Nenhum ato carregado.", px + 26, ay, 15, ColorAlpha(WHITE, 0.7f));
        } else {
            for (int i = 0; i < static_cast<int>(storyActs.size()); ++i) {
                const auto& act = storyActs[i];
                bool sel = (i == codexCursor);
                int h = 64;
                DrawRectangle(px + 22, ay, pw - 44, h,
                              sel ? ColorAlpha(GOLD, 0.16f) : Color{14, 18, 28, 220});
                DrawRectangleLinesEx({ (float)(px + 22), (float)ay, (float)(pw - 44), (float)h },
                                     sel ? 2.0f : 1.0f, sel ? GOLD : ColorAlpha(C_cyan, 0.35f));
                bool en = (Loc::currentLang() == "en");
                const std::string& t = en ? act.titleEn : act.titlePt;
                const std::string& s = en ? act.subEn   : act.subPt;
                UiFont::draw(TextFormat("ATO %d (FASE %d) — %s", act.act, act.phaseIndex + 1, t.c_str()),
                             px + 36, ay + 10, 15, sel ? GOLD : C_cyan);
                UiFont::draw(s.c_str(), px + 36, ay + 34, 12, ColorAlpha(WHITE, 0.85f));
                ay += h + 10;
            }
        }
    }

    const char* footer = input.lastInputWasGamepad
        ? "[D-Pad] Navegar   [LB/RB] Aba   [B] Fechar"
        : TextFormat("[Setas] Navegar   [TAB] Aba   [%s / ESC] Fechar", input.promptFor(Action::Codex));
    UiFont::draw(footer, px + pw / 2 - UiFont::measure(footer, 12) / 2, py + ph - 26, 12,
                 ColorAlpha(WHITE, 0.75f));
}
