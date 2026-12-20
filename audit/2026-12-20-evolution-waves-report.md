# KRONOSFALL — Evolution Waves Implementation & Verification Report

**Date:** 2026-12-20  
**Base Commit:** `0ffad62` (`main`, uncommitted working tree)  
**Scope:** Waves 1, 2, and 3 (UX/i18n/Settings, Combat/Events/Crafting, 3D Lighting/Cosmetics/Release Packaging) + Headless Audio Crash Fix

---

## 1. Implemented Evolution Features

### Localization, Typography, & Story Content
- **i18n (`src/Loc.h`, `src/Loc.cpp`, `content/lang_pt.txt`, `content/lang_en.txt`):** Pure C++17 localization loader with 66 UTF-8 PT-BR accented keys and 66 EN-US keys wired into primary HUD, menus, and victory screens.
- **TTF Font Rendering (`src/UiFont.h`, `src/UiFont.cpp`):** Raylib TTF loader supporting Latin-1 (`0x20..0xFF`) + `Ω`, resolving `resources/fonts/kronos.ttf` with fallback to Windows system fonts (`bahnschrift.ttf`, `segoeui.ttf`, `consola.ttf`) and `GetFontDefault()`.
- **Story Acts & Canonical Endings (`content/story_acts.txt`, `src/Game_Phases.cpp`, `src/Game_Menus.cpp`, `src/Game_Gameplay.cpp`):** 5 narrative acts triggered at phases `0, 2, 5, 8, 10`, plus 3 selectable canonical endings (`1` / `2` / `3`) on the victory screen.

### Settings, Input, Audio, & Save Slots
- **Interactive Settings Overlay (`src/Game_Settings.cpp`, `src/Game.h`, `src/Game.cpp`):** 2-tab overlay accessible from Main Menu (`[F10/O]`) and Pause (`[F10]`) covering Audio volume sliders, Language toggle (`PT`/`EN`), and Key Rebinding persisted to `saves/settings.cfg` and `saves/controls.cfg`.
- **Multi-Slot Saves & Safe Directory Resolution (`src/Game_Settings.cpp`, `src/Game.cpp`, `src/SaveManager.cpp`):** 3-slot save selector (`[S]` on Main Menu) wired to `activeSaveSlot`; `resolveSavesDir()` prefers writable CWD `saves/` and falls back to `%APPDATA%\Kronosfall\saves` (Windows) / `$HOME/.local/share/kronosfall/saves` (POSIX).
- **Audio Volume Bus Controls (`src/AudioManager.h`, `src/AudioManager.cpp`):** Clamped `masterVolume`, `musicVolume`, `sfxVolume`, and `voiceVolume` setters propagated to SFX, music streams, and ambient loops.
- **Directional Dash & Gamepad Support (`src/InputMap.h`, `src/Player.h`, `src/Player.cpp`, `src/Game_Gameplay.cpp`):** Added `Action::Dash` (`KEY_LEFT_CONTROL` / `KEY_V` / Gamepad B), `resetDefaults()`/`getPrimary()`/`getAlt()`/`actionLabel()`, Xbox/DualSense/Steam Deck input support, 3D `DashGhost` trails, and *Perfect Dodge* (`slowMoTimer = 0.32f`, crit buff guaranteeing `getCritChance() == 1.0f`, `"ESQUIVA PERFEITA!"`).

### Combat Synergies, World Events, Crafting, & Companion AI
- **Skill Synergies (`src/Enemy.h`, `src/Enemy.cpp`, `src/Game.cpp`, `src/Game_Gameplay.cpp`):**
  - **EMP Chain Overload:** Skill 2 applies `empShockTimer = 5.0f`; hitting a shocked target arcs `+45%` damage to up to 3 nearby enemies within `220px`.
  - **Barrier Reflection:** Enemy projectiles hitting the active barrier reflect back as `1.5x` cyan allied bolts.
- **Dynamic World Events (`src/WorldEvent.h`, `src/WorldEvent.cpp`, `src/Game_Gameplay.cpp`, `src/Game_WorldRender.cpp`, `src/Game_HUD.cpp`):** `HackTerminal`, `KronosConvoy`, and `EliteBounty` events with 3D world rendering, HUD tracker, radar blips, defender/boss spawns, and credit/XP/loot rewards.
- **Equipment Affix Re-roll (`src/CraftingSystem.h`, `src/CraftingSystem.cpp`, `src/Game_Gameplay.cpp`):** Added `rerollCost()` and `rerollEquipment()` (`[F] Re-roll Afixos`) with empty/insufficient-credit guards.
- **Pet Drone AI & Visuals (`src/Game_Gameplay.cpp`, `src/Game_WorldRender.cpp`):** Orbiting hovering drone with scanner beam, loot/XP pull, and auto plasma bolt every `1.6s`.

### 3D Rendering, HUD Polish, & Packaging
- **Dynamic 3D Point Lights (`resources/shaders/world.fs`, `src/Game_Shaders.cpp`):** Up to 12 nearest active `LightSource`s (`numPointLights`, `pointLightPos[12]`, `pointLightCol[12]`) uploaded per frame to the world shader.
- **3D Cosmetic Effects & HUD Safe-Zones (`src/Game_WorldRender.cpp`, `src/Game_HUD.cpp`, `src/BotController.cpp`):** `DashGhost` trails, `skinNeon` glowing cyan rings, `skinDragon` rising embers, safe-zone clipping on projected NPC labels, tooltip clamp `by >= 32`, `DASH CTRL PRONTO` badge next to skills bar, and `BotController` warmup exclusion (`2.0s`) for accurate FPS metrics.
- **Windows Icon, VERSIONINFO, & Release Workflow (`resources/kronosfall.ico`, `resources/kronosfall.rc`, `.github/workflows/release.yml`, `CMakeLists.txt`):** Multi-size `32x32`+`64x64` icon and version metadata (guarded under `if (MSVC AND EXISTS ...)` so MinGW `windres` does not fail on spaces in paths), plus tag-triggered (`v*`) Release x64 CI workflow with doctest and zip artifact upload.

---

## 2. Critical Bugfix Found & Resolved During Verification

- **Symptom:** Headless autotests (`--headless --autotest`) exited with `SIGSEGV` (`EXIT=-1073741819`) inside raylib's `SetSoundVolume()`.
- **Root Cause (confirmed via `gdb` disassembly):** `src/Game_Gameplay.cpp` (ambient war flash) called raw `SetSoundVolume(audio.sfxExplosionBig, ...)` and `PlaySound(audio.sfxExplosionBig)` directly without checking `audio.initialized`. Because `Sound` and `Music` members in `src/AudioManager.h` were uninitialized, `stream.buffer` held stack garbage (`0x7ffceab3f9b3`) in headless mode, causing an immediate null/invalid dereference. Additionally, resetting volume to `1.0f` overwrote the user's `sfxVolume` in windowed mode.
- **Fix:**
  - `src/AudioManager.h`: Value-initialized (`{}`) `AmbientSlot::snd`, all `Sound` members, `sfxRicochets[3]`, `bgMusic[kNumZones]`, and `menuMusic`. Declared `playDistantExplosion() const`.
  - `src/AudioManager.cpp`: Added `if (!sfx.stream.buffer) return;` guard in `playPitched()` and implemented `AudioManager::playDistantExplosion() const` guarded by `!initialized || !sfxExplosionBig.stream.buffer` and scaled by `sfxVolume`.
  - `src/Game_Gameplay.cpp`: Replaced the 3 raw raylib audio calls with `audio.playDistantExplosion()`.
  - `tests/test_cases.cpp`: Added headless regression assertions verifying `am.sfxExplosionBig.stream.buffer == nullptr` and safe no-op calls to `playDistantExplosion()`, `playFootstep()`, `playHit()`, `playDeathCry()`, and `updateAmbient(1.0f, 0)` on an uninitialized `AudioManager`.

---

## 3. Empirical Verification Results (Post-Fix Builds)

| Check | Command / Target | Result |
|---|---|---|
| MSVC 19.44 Release build | `cmake --build build --config Release --parallel` | **PASS** — `0` errors, `0` warnings (`darknet.exe`, `darknet_tests.exe`) |
| MSVC 19.44 Debug build | `cmake --build build --config Debug --parallel` | **PASS** — `0` errors, `0` warnings (`darknet.exe`, `darknet_tests.exe`) |
| GCC 16.2.0 Ninja build | `cmake --build scratch/build_gcc --parallel` | **PASS** — `0` errors (both binaries linked; only upstream `raymath.h` warnings) |
| C++ unit tests | `.\build\Release\darknet_tests.exe` | **PASS** — `51/51` test cases, `1,569/1,569` assertions, `0` failed (`EXIT=0`) |
| Server security & WS tests | `node server/test-auth.js` | **PASS** — `13/13` passed, `0` failed (`EXIT=0`) |
| CI script syntax | `bash -n validate.sh` | **PASS** — `EXIT=0` |
| Headless autotest (`seed=7`, `120s`) | `darknet.exe --headless --autotest --test-seconds=120 --seed=7` | **PASS** — `PHASES: 11 loaded`, `VALIDATION: PASSED`, `EXIT=0`, `AUDIO_INIT_LINES=0` (progressed to `Fazenda Maldita`) |
| Headless autotest (`seed=20260821`, `120s`) | `darknet.exe --headless --autotest --test-seconds=120 --seed=20260821` | **PASS** — `PHASES: 11 loaded`, `VALIDATION: PASSED`, `EXIT=0`, `AUDIO_INIT_LINES=0` (progressed to `Fazenda Maldita`) |
| Windowed GPU autotest (`seed=7`, `45s`) | `darknet.exe --autotest --test-seconds=45 --seed=7` | **PASS** — `POSTFX: bloom + tonemap ATIVO`, `WORLDLIT: iluminacao 3D ATIVA`, `bahnschrift.ttf` loaded, `VALIDATION: PASSED`, `EXIT=0` |

### Key Bot Telemetry
- **Windowed GPU (`45s`, `seed=7`):** `FPS medio: 60 | min: 60 | max: 60` (`pior update(): 4.4438 ms`, `pior render(): 13.0634 ms`), `12` kills, `32` items collected, `23` skills fired, `0` deaths, `0` stuck events (`>2s`), `Nenhum problema critico detectado`. Visual check of `shot_00.png` (`1280x720`, `974,385 B`) confirmed full-bleed rendering, crisp UTF-8 accents (`AMEAÇA Lv 1`, `MISSÕES`, `NÍVEL 2`), `DASH CTRL PRONTO`, orbiting `petDrone`, active combat, and warm dynamic 3D point-light glow.
- **Headless (`120s`, final report):** `7,431,841` frames, `27` kills, `72` items collected, `50` skills fired (`Laser 45x`, `EMP 1x`, `Granada 1x`, `Rajada 3x`), `4/4` quadrants explored, `1` zone advanced (`fase=2`), `20,713 px` traveled, `0` deaths, `0` stuck events (`>2s`), `Nenhum problema critico detectado`.

> **Note:** Changes remain uncommitted above `0ffad62` on `main`. No `git commit` or `git push` has been performed.
