#pragma once
#include <raylib.h>
#include <unordered_map>
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>
#include <cmath>

struct KeyBinding {
    int key = 0;          // raylib key code (KEY_W, KEY_SPACE, etc.)
    int alt = 0;          // alternative raylib key code (0 = unbound)
};

enum class Action {
    // Movement
    MoveUp, MoveDown, MoveLeft, MoveRight,
    Sprint, Jump,
    
    // Combat
    Skill1, Skill2, Skill3, Skill4, Skill5, Skill6,
    Interact,           // E - equip/dialog/portal
    
    // UI Navigation
    NavUp, NavDown, NavLeft, NavRight,
    NavSelect,          // Enter/Space
    NavCancel,          // Escape
    
    // UI
    Inventory, Equipment, QuestLog, SkillTree, Crafting, Shop,
    Map, Pause, Settings,
    
    // RTS
    RTSSelectModifier,  // SHIFT - RTS selection
    
    // Debug
    ToggleBot, CycleZone, InfernoWarp,

    // Mobility / Combat Dash
    Dash,

    // World Map overlay (added after Dash to preserve existing indices)
    WorldMap,

    // Wave 7-9 UX actions (added after WorldMap to preserve existing indices)
    Codex,
    LoadoutSwap,
    CompanionStance,
    
    COUNT
};

class InputMap {
public:
    InputMap() { loadDefaults(); }

    // Get key for action (checks primary then alt)
    bool isPressed(Action action) const {
        const auto& b = bindings[(int)action];
        if (b.key > 0 && IsKeyDown(b.key)) return true;
        if (b.alt > 0 && IsKeyDown(b.alt)) return true;
        return false;
    }
    
    bool isPressedOnce(Action action) const {
        const auto& b = bindings[(int)action];
        if (b.key > 0 && IsKeyPressed(b.key)) return true;
        if (b.alt > 0 && IsKeyPressed(b.alt)) return true;
        return false;
    }

    // Rebinding
    void bind(Action action, int key, bool isAlt = false) {
        if (isAlt) bindings[(int)action].alt = key;
        else bindings[(int)action].key = key;
    }
    
    void unbind(Action action, bool isAlt = false) {
        if (isAlt) bindings[(int)action].alt = 0;
        else bindings[(int)action].key = 0;
    }

    void resetDefaults() { loadDefaults(); }

    bool lastInputWasGamepad = false;

    // Detect recent gamepad vs keyboard/mouse activity without consuming key queues.
    void pollInputMode() {
        bool gamepadActive = false;
        if (IsGamepadAvailable(0)) {
            for (int btn = GAMEPAD_BUTTON_LEFT_FACE_UP; btn <= GAMEPAD_BUTTON_RIGHT_THUMB; ++btn) {
                if (IsGamepadButtonPressed(0, btn)) {
                    gamepadActive = true;
                    break;
                }
            }
            if (!gamepadActive) {
                if (std::fabs(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)) > 0.25f ||
                    std::fabs(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y)) > 0.25f ||
                    std::fabs(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X)) > 0.25f ||
                    std::fabs(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y)) > 0.25f ||
                    GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_TRIGGER) > 0.25f ||
                    GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER) > 0.25f) {
                    gamepadActive = true;
                }
            }
        }
        if (gamepadActive) {
            lastInputWasGamepad = true;
            return;
        }

        bool kbMouseActive =
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT) ||
            IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) ||
            IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE) ||
            std::fabs(GetMouseWheelMove()) > 0.01f;
        if (!kbMouseActive) {
            Vector2 md = GetMouseDelta();
            if (std::fabs(md.x) > 1.5f || std::fabs(md.y) > 1.5f) {
                kbMouseActive = true;
            }
        }
        if (!kbMouseActive) {
            for (int i = 0; i < (int)Action::COUNT; ++i) {
                const auto& b = bindings[i];
                if ((b.key > 0 && IsKeyPressed(b.key)) || (b.alt > 0 && IsKeyPressed(b.alt))) {
                    kbMouseActive = true;
                    break;
                }
            }
        }
        if (!kbMouseActive) {
            static const int commonKeys[] = {
                KEY_SPACE, KEY_ENTER, KEY_ESCAPE, KEY_TAB, KEY_BACKSPACE,
                KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT, KEY_LEFT_CONTROL, KEY_RIGHT_CONTROL,
                KEY_LEFT_ALT, KEY_RIGHT_ALT, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT
            };
            for (int k : commonKeys) {
                if (IsKeyPressed(k)) { kbMouseActive = true; break; }
            }
        }
        if (!kbMouseActive) {
            for (int k = KEY_A; k <= KEY_Z; ++k) {
                if (IsKeyPressed(k)) { kbMouseActive = true; break; }
            }
        }
        if (kbMouseActive) {
            lastInputWasGamepad = false;
        }
    }

    // Concise context-aware button/key prompt for HUD and Steam Deck UX.
    const char* promptFor(Action a) const {
        if (lastInputWasGamepad) {
            switch (a) {
                case Action::MoveUp:
                case Action::MoveDown:
                case Action::MoveLeft:
                case Action::MoveRight:       return "[LS]";
                case Action::NavUp:
                case Action::NavDown:
                case Action::NavLeft:
                case Action::NavRight:        return "[D-Pad]";
                case Action::Interact:
                case Action::NavSelect:
                case Action::Jump:            return "[A]";
                case Action::NavCancel:
                case Action::Dash:            return "[B]";
                case Action::Skill1:          return "[X]";
                case Action::Skill2:          return "[Y]";
                case Action::Skill3:
                case Action::Sprint:
                case Action::LoadoutSwap:
                case Action::RTSSelectModifier: return "[LB]";
                case Action::Skill4:
                case Action::Skill5:
                case Action::Skill6:
                case Action::CompanionStance: return "[RB]";
                case Action::Pause:
                case Action::Settings:        return "[Start]";
                case Action::Inventory:
                case Action::Equipment:
                case Action::QuestLog:
                case Action::SkillTree:
                case Action::Crafting:
                case Action::Shop:
                case Action::Map:
                case Action::WorldMap:
                case Action::Codex:
                case Action::ToggleBot:
                case Action::CycleZone:
                case Action::InfernoWarp:     return "[Select]";
                default:                      return "[A]";
            }
        }
        // Small thread-local ring avoids aliasing across multiple calls in one format expression.
        thread_local std::string bufs[8];
        thread_local unsigned idx = 0;
        const auto& b = bindings[(int)a];
        int key = (b.key > 0) ? b.key : b.alt;
        std::string& s = bufs[idx++ & 7];
        s = (key == 0) ? "[-]" : ("[" + keyName(key) + "]");
        return s.c_str();
    }

    int getPrimary(Action a) const { return bindings[(int)a].key; }
    int getAlt(Action a) const { return bindings[(int)a].alt; }

    static const char* actionLabel(Action a) {
        switch (a) {
            case Action::MoveUp:            return "Move Up";
            case Action::MoveDown:          return "Move Down";
            case Action::MoveLeft:          return "Move Left";
            case Action::MoveRight:         return "Move Right";
            case Action::Sprint:            return "Sprint";
            case Action::Jump:              return "Jump";
            case Action::Skill1:            return "Skill 1 (Laser)";
            case Action::Skill2:            return "Skill 2 (EMP)";
            case Action::Skill3:            return "Skill 3 (Grenade)";
            case Action::Skill4:            return "Skill 4 (Overload)";
            case Action::Skill5:            return "Skill 5 (Barrier)";
            case Action::Skill6:            return "Skill 6 (Volley)";
            case Action::Interact:          return "Interact";
            case Action::NavUp:             return "Menu Up";
            case Action::NavDown:           return "Menu Down";
            case Action::NavLeft:           return "Menu Left";
            case Action::NavRight:          return "Menu Right";
            case Action::NavSelect:         return "Menu Select";
            case Action::NavCancel:         return "Menu Cancel";
            case Action::Inventory:         return "Inventory";
            case Action::Equipment:         return "Equipment";
            case Action::QuestLog:          return "Quest Log";
            case Action::SkillTree:         return "Skill Tree";
            case Action::Crafting:          return "Crafting";
            case Action::Shop:              return "Shop";
            case Action::Map:               return "Map";
            case Action::Pause:             return "Pause";
            case Action::Settings:          return "Settings";
            case Action::RTSSelectModifier: return "RTS Select";
            case Action::ToggleBot:         return "Toggle Bot";
            case Action::CycleZone:         return "Cycle Zone";
            case Action::InfernoWarp:       return "Inferno Warp";
            case Action::Dash:              return "Dash / Dodge";
            case Action::WorldMap:          return "Mapa / World Map";
            case Action::Codex:             return "Codex / Bestiario";
            case Action::LoadoutSwap:       return "Trocar Loadout";
            case Action::CompanionStance:   return "Postura Aliados";
            default:                        return "Unknown";
        }
    }

    // Get display name for key
    static std::string keyName(int key) {
        if (key == 0) return "—";
        switch (key) {
            case KEY_SPACE: return "SPACE";
            case KEY_LEFT_SHIFT: case KEY_RIGHT_SHIFT: return "SHIFT";
            case KEY_LEFT_CONTROL: case KEY_RIGHT_CONTROL: return "CTRL";
            case KEY_LEFT_ALT: case KEY_RIGHT_ALT: return "ALT";
            case KEY_ENTER: return "ENTER";
            case KEY_ESCAPE: return "ESC";
            case KEY_TAB: return "TAB";
            case KEY_BACKSPACE: return "BACKSPACE";
            case KEY_INSERT: return "INS";
            case KEY_DELETE: return "DEL";
            case KEY_HOME: return "HOME";
            case KEY_END: return "END";
            case KEY_PAGE_UP: return "PGUP";
            case KEY_PAGE_DOWN: return "PGDN";
            case KEY_UP: return "UP";
            case KEY_DOWN: return "DOWN";
            case KEY_LEFT: return "LEFT";
            case KEY_RIGHT: return "RIGHT";
            case KEY_F1: return "F1"; case KEY_F2: return "F2"; case KEY_F3: return "F3";
            case KEY_F4: return "F4"; case KEY_F5: return "F5"; case KEY_F6: return "F6";
            case KEY_F7: return "F7"; case KEY_F8: return "F8"; case KEY_F9: return "F9";
            case KEY_F10: return "F10"; case KEY_F11: return "F11"; case KEY_F12: return "F12";
            case MOUSE_BUTTON_LEFT: return "LMB"; case MOUSE_BUTTON_RIGHT: return "RMB";
            case MOUSE_BUTTON_MIDDLE: return "MMB";
            default:
                if (key >= KEY_A && key <= KEY_Z) {
                    return std::string(1, static_cast<char>('A' + (key - KEY_A)));
                }
                if (key >= KEY_ZERO && key <= KEY_NINE) {
                    return std::string(1, static_cast<char>('0' + (key - KEY_ZERO)));
                }
                return "?";
        }
    }

    // Get binding display string for UI
    std::string getBindingString(Action action) const {
        const auto& b = bindings[(int)action];
        if (b.key <= 0 && b.alt <= 0) return "Unbound";
        if (b.alt <= 0) return keyName(b.key);
        if (b.key <= 0) return keyName(b.alt);
        return keyName(b.key) + " / " + keyName(b.alt);
    }

    // Save/Load from JSON-like format (simple string map)
    void save(std::unordered_map<std::string, std::string>& out) const {
        static const std::string actionNames[] = {
            "MoveUp", "MoveDown", "MoveLeft", "MoveRight", "Sprint", "Jump",
            "Skill1", "Skill2", "Skill3", "Skill4", "Skill5", "Skill6",
            "Interact",
            "NavUp", "NavDown", "NavLeft", "NavRight", "NavSelect", "NavCancel",
            "Inventory", "Equipment", "QuestLog", "SkillTree", "Crafting", "Shop",
            "Map", "Pause", "Settings", "RTSSelectModifier",
            "ToggleBot", "CycleZone", "InfernoWarp", "Dash", "WorldMap",
            "Codex", "LoadoutSwap", "CompanionStance"
        };
        for (int i = 0; i < (int)Action::COUNT; ++i) {
            const auto& b = bindings[i];
            out[actionNames[i] + "_primary"] = std::to_string(b.key);
            out[actionNames[i] + "_alt"] = std::to_string(b.alt);
        }
    }

    void load(const std::unordered_map<std::string, std::string>& in) {
        static const std::string actionNames[] = {
            "MoveUp", "MoveDown", "MoveLeft", "MoveRight", "Sprint", "Jump",
            "Skill1", "Skill2", "Skill3", "Skill4", "Skill5", "Skill6",
            "Interact",
            "NavUp", "NavDown", "NavLeft", "NavRight", "NavSelect", "NavCancel",
            "Inventory", "Equipment", "QuestLog", "SkillTree", "Crafting", "Shop",
            "Map", "Pause", "Settings", "RTSSelectModifier",
            "ToggleBot", "CycleZone", "InfernoWarp", "Dash", "WorldMap",
            "Codex", "LoadoutSwap", "CompanionStance"
        };
        for (int i = 0; i < (int)Action::COUNT; ++i) {
            auto itP = in.find(actionNames[i] + "_primary");
            if (itP != in.end()) {
                try { bindings[i].key = std::stoi(itP->second); } catch (...) {}
            }
            auto itA = in.find(actionNames[i] + "_alt");
            if (itA != in.end()) {
                try { bindings[i].alt = std::stoi(itA->second); } catch (...) {}
            }
        }
    }

    bool save(const std::string& path = "saves/controls.cfg") const {
        std::error_code ec;
        std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(path, std::ios::out | std::ios::trunc);
        if (!f.is_open()) return false;
        std::unordered_map<std::string, std::string> out;
        save(out);
        for (const auto& kv : out) {
            f << kv.first << "=" << kv.second << "\n";
        }
        return f.good();
    }

    bool load(const std::string& path = "saves/controls.cfg") {
        std::ifstream f(path);
        if (!f.is_open()) return false;
        std::unordered_map<std::string, std::string> in;
        std::string line;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            auto eq = line.find('=');
            if (eq == std::string::npos || eq == 0) continue;
            in[line.substr(0, eq)] = line.substr(eq + 1);
        }
        load(in);
        return true;
    }

private:
    KeyBinding bindings[(int)Action::COUNT]{};

    void loadDefaults() {
        for (auto& b : bindings) b = {};

        // Movement
        bind(Action::MoveUp,    KEY_W);
        bind(Action::MoveDown,  KEY_S);
        bind(Action::MoveLeft,  KEY_A);
        bind(Action::MoveRight, KEY_D);
        bind(Action::Sprint,    KEY_LEFT_SHIFT);
        bind(Action::Jump,      KEY_SPACE);
        
        // Combat skills
        bind(Action::Skill1, KEY_ONE);
        bind(Action::Skill2, KEY_TWO);
        bind(Action::Skill3, KEY_THREE);
        bind(Action::Skill4, KEY_FOUR);
        bind(Action::Skill5, KEY_FIVE);
        bind(Action::Skill6, KEY_SIX);
        
        // Interaction (E) - now configurable
        bind(Action::Interact, KEY_E);
        
        // Navigation
        bind(Action::NavUp,    KEY_UP);
        bind(Action::NavDown,  KEY_DOWN);
        bind(Action::NavLeft,  KEY_LEFT);
        bind(Action::NavRight, KEY_RIGHT);
        bind(Action::NavSelect, KEY_ENTER);
        bind(Action::NavSelect, KEY_SPACE, true);  // Alt: Space
        bind(Action::NavCancel, KEY_ESCAPE);
        
        // UI
        bind(Action::Inventory, KEY_I);
        bind(Action::Equipment, KEY_G);
        bind(Action::QuestLog, KEY_J);
        bind(Action::SkillTree, KEY_X);
        bind(Action::Crafting, KEY_C);
        bind(Action::Shop, KEY_TAB);
        bind(Action::Map, KEY_M);
        bind(Action::Pause, KEY_ESCAPE);
        bind(Action::Settings, KEY_F10);
        
        // RTS
        bind(Action::RTSSelectModifier, KEY_LEFT_SHIFT);
        bind(Action::RTSSelectModifier, KEY_RIGHT_SHIFT, true);
        
        // Debug
        bind(Action::ToggleBot, KEY_F12);
        bind(Action::CycleZone, KEY_P);
        bind(Action::InfernoWarp, KEY_F9);

        // Mobility / Combat Dash
        bind(Action::Dash, KEY_LEFT_CONTROL);
        bind(Action::Dash, KEY_V, true);

        // World Map overlay (default M, unbound alt)
        bind(Action::WorldMap, KEY_M);

        // Wave 7-9 UX actions
        bind(Action::Codex,           KEY_N);
        bind(Action::LoadoutSwap,     KEY_F1);
        bind(Action::CompanionStance, KEY_T);
    }
};