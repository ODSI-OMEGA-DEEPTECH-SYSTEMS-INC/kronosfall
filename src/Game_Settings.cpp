// Game_Settings.cpp — Settings overlay (Audio sliders, Language, Key Rebinding),
// 3-Slot Save menu, user settings persistence, and Story Acts triggers.
#include "Game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

static std::string settingsPath() {
    return "saves/settings.cfg";
}

void Game::loadUserSettings() {
    std::ifstream f(settingsPath());
    if (!f.is_open()) return;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        try {
            if (k == "lang")              Loc::setLang(v == "en" ? "en" : "pt");
            else if (k == "masterVolume") audio.setMasterVolume(std::stof(v));
            else if (k == "musicVolume")  audio.setMusicVolume(std::stof(v));
            else if (k == "sfxVolume")    audio.setSfxVolume(std::stof(v));
            else if (k == "voiceVolume")  audio.setVoiceVolume(std::stof(v));
        } catch (...) {}
    }
}

void Game::saveUserSettings() const {
    std::error_code ec;
    std::filesystem::create_directories("saves", ec);
    std::ofstream f(settingsPath(), std::ios::out | std::ios::trunc);
    if (!f.is_open()) return;
    f << "lang=" << Loc::currentLang() << "\n";
    f << "masterVolume=" << audio.masterVolume << "\n";
    f << "musicVolume=" << audio.musicVolume << "\n";
    f << "sfxVolume=" << audio.sfxVolume << "\n";
    f << "voiceVolume=" << audio.voiceVolume << "\n";
}

void Game::triggerStoryActForPhase(int phase) {
    for (const auto& act : storyActs) {
        if (act.phaseIndex == phase && act.act > lastStoryActShown) {
            lastStoryActShown = act.act;
            bool isEn = (Loc::currentLang() == "en");
            const std::string title = std::string(Loc::tr("story.act_prefix", "ATO")) + " "
                                    + std::to_string(act.act) + ": "
                                    + (isEn ? act.titleEn : act.titlePt);
            const std::string sub = act.speaker + " — " + (isEn ? act.subEn : act.subPt);
            showStoryBanner(title, sub, 5.5f);
            break;
        }
    }
}

void Game::updateSettingsMenu() {
    Vector2 vm = virtualizeMousePos(GetMousePosition());
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const int pw = 680, ph = 470;
    const int px = (screenWidth - pw) / 2;
    const int py = (screenHeight - ph) / 2;

    // Key capture mode (Controls tab)
    if (rebindingAction >= 0) {
        if (IsKeyPressed(KEY_ESCAPE)) {
            rebindingAction = -1;
            return;
        }
        int k = GetKeyPressed();
        if (k > 0) {
            input.bind(static_cast<Action>(rebindingAction), k, false);
            input.save();
            rebindingAction = -1;
            audio.playPickup();
        }
        return;
    }

    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_F10)) {
        showSettings = false;
        saveUserSettings();
        return;
    }
    if (IsKeyPressed(KEY_TAB)) {
        settingsTab = (settingsTab + 1) % 2;
        settingsSelected = 0;
    }

    // Tab buttons hit-test
    if (click) {
        if (vm.y >= py + 52 && vm.y <= py + 84) {
            if (vm.x >= px + 24 && vm.x <= px + 224) { settingsTab = 0; settingsSelected = 0; }
            else if (vm.x >= px + 236 && vm.x <= px + 436) { settingsTab = 1; settingsSelected = 0; }
        }
        // Close button
        if (vm.x >= px + pw - 130 && vm.x <= px + pw - 24 &&
            vm.y >= py + ph - 46 && vm.y <= py + ph - 16) {
            showSettings = false;
            saveUserSettings();
            return;
        }
    }

    if (settingsTab == 0) {
        // 0..3 = sliders, 4 = language toggle
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) settingsSelected = (settingsSelected + 1) % 5;
        if (IsKeyPressed(KEY_UP)   || IsKeyPressed(KEY_W)) settingsSelected = (settingsSelected + 4) % 5;
        float delta = 0.0f;
        if (IsKeyPressed(KEY_LEFT)  || IsKeyPressed(KEY_A)) delta = -0.05f;
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) delta =  0.05f;

        if (delta != 0.0f) {
            if (settingsSelected == 0) audio.setMasterVolume(audio.masterVolume + delta);
            else if (settingsSelected == 1) audio.setMusicVolume(audio.musicVolume + delta);
            else if (settingsSelected == 2) audio.setSfxVolume(audio.sfxVolume + delta);
            else if (settingsSelected == 3) audio.setVoiceVolume(audio.voiceVolume + delta);
            else if (settingsSelected == 4) Loc::setLang(Loc::currentLang() == "pt" ? "en" : "pt");
            saveUserSettings();
        }
        if (settingsSelected == 4 && IsKeyPressed(KEY_ENTER)) {
            Loc::setLang(Loc::currentLang() == "pt" ? "en" : "pt");
            saveUserSettings();
        }

        // Mouse click/drag on sliders
        int sx = px + 260, sw = 340;
        for (int i = 0; i < 4; ++i) {
            int sy = py + 114 + i * 52;
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) &&
                vm.x >= sx - 8 && vm.x <= sx + sw + 8 &&
                vm.y >= sy - 6 && vm.y <= sy + 24) {
                float pct = std::max(0.0f, std::min(1.0f, (vm.x - sx) / (float)sw));
                settingsSelected = i;
                if (i == 0) audio.setMasterVolume(pct);
                else if (i == 1) audio.setMusicVolume(pct);
                else if (i == 2) audio.setSfxVolume(pct);
                else if (i == 3) audio.setVoiceVolume(pct);
                saveUserSettings();
            }
        }
        // Language toggle click
        int ly = py + 114 + 4 * 52;
        if (click && vm.x >= sx && vm.x <= sx + 180 && vm.y >= ly - 4 && vm.y <= ly + 28) {
            Loc::setLang(Loc::currentLang() == "pt" ? "en" : "pt");
            saveUserSettings();
            audio.playPickup();
        }
    } else {
        // Controls rebinding tab (subset of key gameplay actions)
        static const Action REBIND_LIST[] = {
            Action::MoveUp, Action::MoveDown, Action::MoveLeft, Action::MoveRight,
            Action::Dash, Action::Jump, Action::Interact,
            Action::Skill1, Action::Skill2, Action::Skill3,
            Action::Skill4, Action::Skill5, Action::Skill6,
            Action::Inventory, Action::QuestLog, Action::SkillTree, Action::Crafting, Action::Shop
        };
        constexpr int N = (int)(sizeof(REBIND_LIST) / sizeof(REBIND_LIST[0]));
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) settingsSelected = (settingsSelected + 1) % N;
        if (IsKeyPressed(KEY_UP)   || IsKeyPressed(KEY_W)) settingsSelected = (settingsSelected - 1 + N) % N;
        if (IsKeyPressed(KEY_ENTER)) {
            rebindingAction = static_cast<int>(REBIND_LIST[settingsSelected]);
        }
        if (click) {
            // Reset defaults button
            if (vm.x >= px + 24 && vm.x <= px + 210 &&
                vm.y >= py + ph - 46 && vm.y <= py + ph - 16) {
                input.resetDefaults();
                input.save();
                audio.playPickup();
                return;
            }
            // Click any row (2 columns x 9 rows)
            for (int i = 0; i < N; ++i) {
                int col = i / 9;
                int row = i % 9;
                int rx = px + 24 + col * 320;
                int ry = py + 104 + row * 33;
                if (vm.x >= rx && vm.x <= rx + 300 && vm.y >= ry && vm.y <= ry + 28) {
                    settingsSelected = i;
                    rebindingAction = static_cast<int>(REBIND_LIST[i]);
                    break;
                }
            }
        }
    }
}

void Game::drawSettingsMenu() const {
    const int pw = 680, ph = 470;
    const int px = (screenWidth - pw) / 2;
    const int py = (screenHeight - ph) / 2;
    const Color C_cyan = {0, 235, 255, 255};
    const Color C_gold = {255, 200, 60, 255};

    DrawRectangle(0, 0, screenWidth, screenHeight, ColorAlpha(BLACK, 0.78f));
    DrawPanel(px, py, pw, ph, C_cyan, 0.96f);
    DrawRectangle(px, py, 4, ph, C_cyan);

    UiFont::draw(Loc::tr("settings.title", "CONFIGURAÇÕES"), px + 24, py + 14, 24, C_cyan);

    // Tabs
    auto drawTab = [&](int x, const char* lbl, bool active) {
        DrawRectangle(x, py + 52, 200, 32, active ? ColorAlpha(C_cyan, 0.25f) : ColorAlpha(BLACK, 0.5f));
        DrawRectangleLinesEx({(float)x, (float)(py + 52), 200.f, 32.f}, 1.5f, active ? C_cyan : ColorAlpha(WHITE, 0.25f));
        int tw = UiFont::measure(lbl, 14);
        UiFont::draw(lbl, x + 100 - tw / 2, py + 60, 14, active ? WHITE : ColorAlpha(WHITE, 0.6f));
    };
    drawTab(px + 24,  Loc::tr("settings.tab_audio", "ÁUDIO & IDIOMA"), settingsTab == 0);
    drawTab(px + 236, Loc::tr("settings.tab_controls", "CONTROLES"),   settingsTab == 1);

    if (settingsTab == 0) {
        struct SliderRow { const char* label; float val; };
        SliderRow rows[4] = {
            { Loc::tr("settings.master", "Volume Geral"),  audio.masterVolume },
            { Loc::tr("settings.music",  "Música"),        audio.musicVolume  },
            { Loc::tr("settings.sfx",    "Efeitos (SFX)"), audio.sfxVolume    },
            { Loc::tr("settings.voice",  "Vozes"),         audio.voiceVolume  },
        };
        int sx = px + 260, sw = 340;
        for (int i = 0; i < 4; ++i) {
            int sy = py + 114 + i * 52;
            bool sel = (settingsSelected == i);
            UiFont::draw(rows[i].label, px + 34, sy, 16, sel ? C_gold : WHITE);
            DrawRectangle(sx, sy + 4, sw, 14, ColorAlpha(BLACK, 0.7f));
            DrawRectangle(sx, sy + 4, (int)(sw * std::max(0.0f, std::min(1.0f, rows[i].val))), 14, sel ? C_gold : C_cyan);
            DrawRectangleLinesEx({(float)sx, (float)(sy + 4), (float)sw, 14.f}, 1.0f, ColorAlpha(WHITE, 0.35f));
            UiFont::draw(TextFormat("%d%%", (int)(rows[i].val * 100.0f + 0.5f)), sx + sw + 14, sy + 1, 14, C_cyan);
        }
        int ly = py + 114 + 4 * 52;
        bool lsel = (settingsSelected == 4);
        UiFont::draw(Loc::tr("settings.language", "Idioma"), px + 34, ly, 16, lsel ? C_gold : WHITE);
        DrawRectangle(sx, ly - 4, 180, 30, ColorAlpha(C_cyan, lsel ? 0.3f : 0.14f));
        DrawRectangleLinesEx({(float)sx, (float)(ly - 4), 180.f, 30.f}, 1.5f, lsel ? C_gold : C_cyan);
        const char* langLbl = (Loc::currentLang() == "en") ? "ENGLISH (EN-US)" : "PORTUGUÊS (PT-BR)";
        int lw = UiFont::measure(langLbl, 14);
        UiFont::draw(langLbl, sx + 90 - lw / 2, ly + 4, 14, WHITE);
    } else {
        static const Action REBIND_LIST[] = {
            Action::MoveUp, Action::MoveDown, Action::MoveLeft, Action::MoveRight,
            Action::Dash, Action::Jump, Action::Interact,
            Action::Skill1, Action::Skill2, Action::Skill3,
            Action::Skill4, Action::Skill5, Action::Skill6,
            Action::Inventory, Action::QuestLog, Action::SkillTree, Action::Crafting, Action::Shop
        };
        constexpr int N = (int)(sizeof(REBIND_LIST) / sizeof(REBIND_LIST[0]));
        for (int i = 0; i < N; ++i) {
            int col = i / 9;
            int row = i % 9;
            int rx = px + 24 + col * 320;
            int ry = py + 104 + row * 33;
            bool sel = (settingsSelected == i);
            bool cap = (rebindingAction == static_cast<int>(REBIND_LIST[i]));
            DrawRectangle(rx, ry, 300, 28, cap ? ColorAlpha(C_gold, 0.25f) : ColorAlpha(BLACK, sel ? 0.72f : 0.45f));
            DrawRectangleLinesEx({(float)rx, (float)ry, 300.f, 28.f}, 1.0f, cap ? C_gold : (sel ? C_cyan : ColorAlpha(WHITE, 0.18f)));
            UiFont::draw(InputMap::actionLabel(REBIND_LIST[i]), rx + 10, ry + 6, 13, sel ? WHITE : ColorAlpha(WHITE, 0.85f));
            std::string bStr = cap ? std::string(Loc::tr("settings.press_key", "Pressione uma tecla..."))
                                   : input.getBindingString(REBIND_LIST[i]);
            int bw = UiFont::measure(bStr.c_str(), 12);
            UiFont::draw(bStr.c_str(), rx + 290 - bw, ry + 7, 12, cap ? C_gold : C_cyan);
        }
        // Reset Defaults button
        DrawRectangle(px + 24, py + ph - 46, 186, 30, ColorAlpha({180, 60, 40, 255}, 0.28f));
        DrawRectangleLinesEx({(float)(px + 24), (float)(py + ph - 46), 186.f, 30.f}, 1.0f, {255, 110, 90, 255});
        UiFont::draw(Loc::tr("settings.reset", "Restaurar Padrão"), px + 36, py + ph - 38, 13, {255, 180, 160, 255});
    }

    // Close button
    DrawRectangle(px + pw - 130, py + ph - 46, 106, 30, ColorAlpha(C_cyan, 0.22f));
    DrawRectangleLinesEx({(float)(px + pw - 130), (float)(py + ph - 46), 106.f, 30.f}, 1.0f, C_cyan);
    const char* cl = Loc::tr("settings.close", "FECHAR");
    UiFont::draw(cl, px + pw - 77 - UiFont::measure(cl, 13) / 2, py + ph - 38, 13, WHITE);
}

void Game::updateSaveSlotsMenu() {
    Vector2 vm = virtualizeMousePos(GetMousePosition());
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const int pw = 660, ph = 390;
    const int px = (screenWidth - pw) / 2;
    const int py = (screenHeight - ph) / 2;

    if (IsKeyPressed(KEY_ESCAPE)) {
        if (deleteConfirmSlot >= 0) deleteConfirmSlot = -1;
        else showSaveSlots = false;
        return;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) saveSlotCursor = (saveSlotCursor + 1) % SAVE_SLOTS;
    if (IsKeyPressed(KEY_UP)   || IsKeyPressed(KEY_W)) saveSlotCursor = (saveSlotCursor + SAVE_SLOTS - 1) % SAVE_SLOTS;

    if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_X)) {
        if (SaveManager::hasSave(saveSlotCursor)) {
            if (deleteConfirmSlot == saveSlotCursor) {
                SaveManager::deleteSave(saveSlotCursor);
                deleteConfirmSlot = -1;
                audio.playHit();
            } else {
                deleteConfirmSlot = saveSlotCursor;
            }
        }
    }

    auto activateSlot = [&](int s) {
        activeSaveSlot = s;
        showSaveSlots = false;
        deleteConfirmSlot = -1;
        if (SaveManager::hasSave(s)) {
            startLoadedGame();
        } else {
            pendingNewGame = true;
            selectingDifficulty = true;
        }
    };

    if (IsKeyPressed(KEY_ENTER)) {
        activateSlot(saveSlotCursor);
        return;
    }
    if (click) {
        for (int s = 0; s < SAVE_SLOTS; ++s) {
            int ry = py + 72 + s * 86;
            if (vm.x >= px + 24 && vm.x <= px + pw - 24 && vm.y >= ry && vm.y <= ry + 72) {
                saveSlotCursor = s;
                if (SaveManager::hasSave(s) && vm.x >= px + pw - 128) {
                    if (deleteConfirmSlot == s) {
                        SaveManager::deleteSave(s);
                        deleteConfirmSlot = -1;
                        audio.playHit();
                    } else {
                        deleteConfirmSlot = s;
                    }
                    return;
                }
                activateSlot(s);
                return;
            }
        }
        if (vm.x >= px + pw - 130 && vm.x <= px + pw - 24 &&
            vm.y >= py + ph - 46 && vm.y <= py + ph - 16) {
            showSaveSlots = false;
            deleteConfirmSlot = -1;
        }
    }
}

void Game::drawSaveSlotsMenu() const {
    const int pw = 660, ph = 390;
    const int px = (screenWidth - pw) / 2;
    const int py = (screenHeight - ph) / 2;
    const Color C_cyan = {0, 235, 255, 255};
    const Color C_gold = {255, 200, 60, 255};

    DrawRectangle(0, 0, screenWidth, screenHeight, ColorAlpha(BLACK, 0.80f));
    DrawPanel(px, py, pw, ph, C_gold, 0.96f);
    DrawRectangle(px, py, 4, ph, C_gold);
    UiFont::draw(Loc::tr("saves.title", "SLOTS DE SAVE"), px + 24, py + 16, 24, C_gold);

    for (int s = 0; s < SAVE_SLOTS; ++s) {
        SaveSlotInfo info = SaveManager::getSlotInfo(s);
        int ry = py + 72 + s * 86;
        bool sel = (saveSlotCursor == s);
        DrawRectangle(px + 24, ry, pw - 48, 72, ColorAlpha({10, 18, 34, 255}, sel ? 0.96f : 0.78f));
        DrawRectangleLinesEx({(float)(px + 24), (float)ry, (float)(pw - 48), 72.f}, sel ? 2.0f : 1.0f,
                             sel ? C_gold : ColorAlpha(C_cyan, 0.35f));

        UiFont::draw(TextFormat("%s %d", Loc::tr("saves.slot", "SLOT"), s + 1),
                     px + 40, ry + 10, 17, sel ? C_gold : C_cyan);
        if (info.exists) {
            ZoneInfo zi = getZoneInfo(static_cast<ZoneID>(std::max(0, std::min(10, info.currentZone))));
            UiFont::draw(TextFormat("Nv.%d  |  %s  |  %d kills  |  %.0f min",
                         info.playerLevel, zi.name.c_str(), info.totalKills, info.playMinutes),
                         px + 40, ry + 36, 13, WHITE);
            bool confirm = (deleteConfirmSlot == s);
            DrawRectangle(px + pw - 128, ry + 20, 92, 30, ColorAlpha(confirm ? RED : Color{160, 40, 40, 255}, 0.5f));
            DrawRectangleLinesEx({(float)(px + pw - 128), (float)(ry + 20), 92.f, 30.f}, 1.0f, {255, 100, 100, 255});
            const char* dl = confirm ? Loc::tr("saves.confirm_delete", "CONFIRMAR?") : Loc::tr("saves.delete", "EXCLUIR");
            UiFont::draw(dl, px + pw - 82 - UiFont::measure(dl, 11) / 2, ry + 28, 11, WHITE);
        } else {
            UiFont::draw(Loc::tr("saves.empty", "Vazio — Clique ou ENTER para novo jogo"),
                         px + 40, ry + 36, 13, ColorAlpha(WHITE, 0.55f));
        }
    }

    DrawRectangle(px + pw - 130, py + ph - 46, 106, 30, ColorAlpha(C_cyan, 0.22f));
    DrawRectangleLinesEx({(float)(px + pw - 130), (float)(py + ph - 46), 106.f, 30.f}, 1.0f, C_cyan);
    const char* cl = Loc::tr("saves.close", "FECHAR");
    UiFont::draw(cl, px + pw - 77 - UiFont::measure(cl, 13) / 2, py + ph - 38, 13, WHITE);
}
