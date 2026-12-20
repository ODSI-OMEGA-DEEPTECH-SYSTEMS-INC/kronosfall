# KRONOSFALL — Evolution Waves 7, 8, and 9 Report (`v2.0.0` Scope)

**Date:** 2026-12-20  
**Baseline Commit:** `010c87e` (`v1.1.0`) — *Packaged and tagged as `v2.0.0`.*  
**Verification Scope:** Windows (MSVC 17.14 Release/Debug, GCC 16.2.0 Ninja), Linux x64 (WSL Ubuntu, GNU 15.2.0 Ninja), Windowed GPU (`NVIDIA GeForce RTX 2060`, OpenGL 3.3), Node.js Backend (`server/test-auth.js`).

---

## 1. Summary of Changes by Wave

### Wave 7 — Progression, Loot Depth, Bestiary, & Data-Driven Balance
- **Equipment Sets & Weapon Sockets (`src/Equipment.h`, `src/Player.h/.cpp`, `src/Game.cpp`):**
  - Added `EquipSet` (`None`, `Nexus`, `Abyssal`, `Inferno`) with 2-piece and 3-piece bonus summaries (`computeSetBonus()`) across 9 `EDB` equipment entries, applied dynamically in `applyEquipmentStats()`, `getEffectiveDamage()`, and `getCritChance()`.
  - Added `WeaponSocket` (`None`, `Piercing`, `Ricochet`, `Cryo`, `Incendiary`) with `[G]` socket reroll in the Forge, wired into projectile behavior (`src/Projectile.h/.cpp`).
  - Added favorite item locking (`locked` field, `[L]` in bag) respected by `batchSalvageLowTier()`, dual loadouts (`loadouts[2]`, `[F1]` swap), and common loot filter (`hideCommonLoot`, `[H]`).
- **Codex / Bestiary & Story Replay (`src/Codex.h/.cpp`, `src/Game_Codex.cpp`, `src/Game_HUD.cpp`):**
  - Tracks all 52 `EnemyType` entries (`0..51`, including `Archon`) with kill counts, Portuguese lore/weakness/faction entries, and atomic `save()`/`load()`.
  - Added `[N]` Codex overlay with bilingual PT/EN Story Acts replay and keyboard/gamepad navigation.
- **Data-Driven Balance & Mod Loader (`src/ContentMod.h/.cpp`, `content/mods_balance.txt`):**
  - Clamped runtime balance configuration (`enemyHpScale`, `enemyDmgScale`, `lootDropScale`, `xpGainScale`, `socketRerollCost`, `barrelDamage`) plus sorted `content/mods/*.txt` override loading.

### Wave 8 — Tactical Combat, Props, Spatial Audio, Shadows, & UI Polish
- **Tactical Companion Stances (`src/Companion.h/.cpp`, `src/InputMap.h`):**
  - Added `TacticalStance` (`Follow`, `Hold`, `Aggressive`) with `holdAnchor` and `[T]` toggle.
- **Destructible World Props (`src/DestructibleProp.h/.cpp`, `src/Game.cpp`, `src/Game_Gameplay.cpp`, `src/Game_WorldRender.cpp`, `src/Game_Phases.cpp`):**
  - Added `ExplosiveBarrel`, `SupplyCrate`, and `Barricade` with zone spawning, damage propagation, collision integration, and 3D rendering.
- **3D Spatial Audio (`src/AudioManager.h/.cpp`):**
  - Added listener tracking (`setListenerPosition()`) and `playSpatial()` with quadratic distance attenuation and stereo panning (`[0.10, 0.90]`), plus `playExplosionAt()` and `playHitAt()`.
- **Directional Shadow Map (`resources/shaders/shadow_depth.vs/.fs`, `resources/shaders/world.vs`, `resources/shaders/world_inst.vs`, `resources/shaders/world.fs`, `src/Game_Shaders.cpp`):**
  - Added a `1024x1024` depth-only FBO directional shadow pass with 3x3 PCF filtering and strict varying parity across `world.vs` / `world_inst.vs`.
  - **Post-visual-audit fix:** moved `renderShadowPass()` before `BeginTextureMode(gameTarget.get())` in `src/Game_WorldRender.cpp` and removed manual `rlEnableFramebuffer(gameTarget)` / `rlViewport` calls at the end of `renderShadowPass()` (retaining matrix/depth-test/texture-slot-0 restoration) to keep raylib's 2D HUD pass completely intact.
- **100% `UiFont` Migration & Compiler Warning Cleanup:**
  - Migrated the remaining 8 raw `DrawText`/`MeasureText` calls (`src/Background.cpp`, `src/DarkWorld.cpp`, `src/Enemy.cpp`, `src/InfernoZone.cpp`, `src/Tilemap.cpp`) to `UiFont`.
  - Resolved GCC warnings in `src/ShopSystem.cpp`, `src/EndgameMode.cpp`, and `src/Player.cpp`.
- **Input Prompts (`src/InputMap.h`):**
  - Added `Action::Codex` (`KEY_N`), `Action::LoadoutSwap` (`KEY_F1`), `Action::CompanionStance` (`KEY_T`), `lastInputWasGamepad`, `pollInputMode()`, and `promptFor()`.

### Wave 9 — Online Leaderboards & Private-Room Projectile Relay
- **Backend (`server/game-server/src/index.js`, `server/test-auth.js`):**
  - Added Postgres `leaderboard` DDL + in-memory fallback, JWT-authenticated `POST /leaderboard` (with anti-cheat bounds), `GET /leaderboard/daily`, PII-free `GET /rooms`, and private-room WebSocket `proj` relay.
  - Added 3 backend integration tests (total: 19).
- **Client Networking (`src/StoreClient.h/.cpp`, `src/NetClient.h/.cpp`, `src/Game_Gameplay.cpp`, `src/Game_WorldRender.cpp`):**
  - Added `OnlineLeaderboardRow`, `submitLeaderboardAsync()`, `fetchDailyLeaderboardAsync()`, `dailyLeaderboard()`.
  - Added `NetAllyProjectile`, `sendAllyProjectile()`, and `drainAllyProjectiles()` (with POSIX compatibility stubs) and ally bolt rendering.

### Tests & Build Integration
- Updated `CMakeLists.txt` with `src/Game_Codex.cpp`, `src/Codex.cpp`, `src/ContentMod.cpp`, `src/DestructibleProp.cpp`, and `src/Companion.cpp` (for `darknet_tests`).
- Added 8 Wave 7–9 unit test cases in `tests/test_cases.cpp` (66 test cases total).

---

## 2. Empirical Verification Results

| Check | Command / Environment | Result |
| --- | --- | --- |
| **MSVC Release & Debug Build** | `cmake --build build --config Release/Debug --parallel` | **PASS** — `0` errors, `0` warnings; `darknet.exe` & `darknet_tests.exe` linked |
| **GCC 16.2.0 Ninja Build** | `cmake --build <scratch>/build_gcc --parallel` | **PASS** — `0` errors, `darknet.exe` linked |
| **Unit Tests (Windows MSVC)** | `build/Release/darknet_tests.exe` | **PASS** — `66/66` test cases, `1,657/1,657` assertions, `0` failed (`EXIT=0`) |
| **Unit Tests (Linux x64 WSL)** | `/tmp/kronosfall-build-w9/darknet_tests` (GNU 15.2.0) | **PASS** — `66/66` test cases, `1,657/1,657` assertions, `0` failed (`EXIT=0`) |
| **Backend Integration Tests** | `node server/test-auth.js` | **PASS** — `19 passed, 0 failed` (`EXIT=0`) |
| **Backend Security Audit** | `npm audit` (`server/game-server`) | **PASS** — `found 0 vulnerabilities` |
| **Windows Headless Autotest** | `darknet.exe --headless --autotest --test-seconds=60 --seed={7,20260821}` | **PASS** — both seeds `VALIDATION: PASSED`, `AUDIO_INIT_LINES=0`, `EXIT=0` *(run prior to `renderShadowPass()` placement move, which is skipped in headless mode)* |
| **Linux x64 WSL Headless (60s)** | `/tmp/kronosfall-build-w9/darknet --headless --autotest --test-seconds=60 --seed=7` | **PASS** — `PHASES: 11 loaded`, `VALIDATION: PASSED`, `10` kills, `13` items collected, `4/4` quadrants, `0` deaths, `0` stuck (`EXIT=0`) *(post-patch binary)* |
| **Windowed GPU Autotest (45s)** | `build/Release/darknet.exe --autotest --test-seconds=45 --seed=7` (`RTX 2060`) | **PASS** — `FPS avg 60 / min 60 / max 60` (`2,696` frames), worst `update()` `4.2877 ms`, worst `render()` `8.772 ms`, `3` kills, `11` items collected, `0` deaths, `0` stuck, `VALIDATION: PASSED`, `EXIT=0` |

### Key GPU Log Confirmations (`gpu_45s.log`)
- `INFO: POSTFX: bloom + tonemap ATIVO`
- `INFO: SHADOWMAP: direcional 1024x1024 PCF 3x3 ATIVO`
- `INFO: WORLDINST: instancing GPU ATIVO`
- `INFO: WORLDLIT: iluminacao 3D ATIVA`
- `INFO: FILEIO: [resources/fonts/kronos.ttf] File loaded successfully` (`228` glyphs)
- `INFO: PHASES: 11 loaded`
- `INFO: VALIDATION: PASSED`

### Visual Verification (`shot_00.png` — `1,179,378` B)
Inspected directly post-patch:
- Full 2D HUD rendered cleanly over the 3D scene (`CAP.1 | Ruinas de Los Angeles`, `ABATIDOS: 0 $330 25s`, `GEMS 0`, top-right key hints including `[N]Codex [F1]Load [T]Esq`, `GRUPO: PUBLICO`, `FASE 1` progress bar, resource counters, `AMEAÇA Lv 1`, `MISSÕES`, Safe Zone exit banner, speech bubble, character panel, 6-slot skill bar + `DASH`, and `RADAR` minimap).
- No text overlaps, no missing textures, no clipped UI.
- 3D voxelized scene shows wet asphalt lighting, rain streaks, warm street point light, instanced grass tufts, and directional shadow pass active.

### Noted Non-Blocking Observation
- In the short 30s Linux x64 WSL run (`task-1495`), `seed=7` hit `0` kills at the exact 30s boundary (in the 45s GPU run the first kill landed around `t=30s`). The standard 60s Linux x64 run (`task-1516`) on the exact same post-patch binary passed cleanly with `10` kills and `VALIDATION: PASSED`.
- Pre-existing bot report diagnostic notes `Ataques melee: 0` because the ranged bot favors Laser (`Skill 1`) over melee range.

---

## 3. Repository State
- `35` tracked files modified (`+1,311 / -75` lines) + `10` new source/config/shader files + this report.
- **Release readiness:** version bumped to `v2.0.0`, Windows (`Kronosfall-Setup-2.0.0.exe`, `kronosfall-v2.0.0-win64.zip`, `SHA256SUMS.txt`) and Linux x64 (`kronosfall-v2.0.0-linux-x64.tar.gz`, `SHA256SUMS-linux.txt`) packaging prepared for GitHub Release `v2.0.0`.
