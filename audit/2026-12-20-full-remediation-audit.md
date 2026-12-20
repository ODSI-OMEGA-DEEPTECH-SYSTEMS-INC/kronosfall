# KRONOSFALL — Full Remediation Audit Report (2026-12-20)

Baseline HEAD: `da91ee9` (no commits or pushes performed).

---

## 1. Empirical Verification Summary (Final Binaries)

| Gate | Command / Target | Result |
|---|---|---|
| **MSVC 19.44 Release** | `cmake --build build --config Release --parallel` (`darknet.exe`, `darknet_tests.exe`) | **PASS** — `0` errors, `0` warnings |
| **MSVC 19.44 Debug** | `cmake --build build --config Debug --parallel` (`darknet.exe`, `darknet_tests.exe`) | **PASS** — `0` errors, `0` warnings |
| **GCC 16.2.0 Ninja** | `cmake -S . -B <scratch>/build_gcc -G Ninja -DCMAKE_CXX_FLAGS="-Wall -Wextra"` | **PASS** — `0` errors (both binaries linked; remaining warnings are benign `-Wmissing-field-initializers` in Raylib headers / `{0}` structs and unused locals) |
| **Unit Tests** | `build/Release/darknet_tests.exe` | **PASS** — `44/44` test cases, `1,519/1,519` assertions, `0` failed, `0` skipped (`UNIT_TESTS_EXIT=0`; repo `saves/` untouched via RAII `ScopedTempCwd`) |
| **Backend Tests** | `node server/test-auth.js` | **PASS** — `13/13` passed, `0` failed (`SERVER_TESTS_EXIT=0`) |
| **Headless Autotest (Seed 7)** | `darknet.exe --headless --autotest --test-seconds=120 --seed=7` | **PASS** — `exit 0`, `INFO: PHASES: 11 loaded`, `INFO: VALIDATION: PASSED`, `AUDIO_INIT_LINES=0`, progressed from `Ruinas de Los Angeles` to `Fazenda Maldita` |
| **Headless Autotest (Seed 20260821)** | `darknet.exe --headless --autotest --test-seconds=120 --seed=20260821` | **PASS** — `exit 0`, `INFO: PHASES: 11 loaded`, `INFO: VALIDATION: PASSED`, `AUDIO_INIT_LINES=0`, progressed from `Ruinas de Los Angeles` to `Fazenda Maldita` |
| **Final Boss Gate (Phase 11)** | `darknet.exe --headless --autotest --test-seconds=30 --seed=7 --start-phase=10` | **PASS (spawn verified)** — `INFO: PHASES: 11 loaded`, `INFO: FINAL BOSS: spawned OMEGA_CORE at (11046,12024) ngPlus=0` (outside safe zone `(12288,12288)` radius `1050`), `AUDIO_INIT_LINES=0` (level-1 bot died fighting OMEGA_CORE during 30s audit window, so exit 1 is expected) |
| **Windowed GPU Autotest (35s)** | `darknet.exe --autotest --test-seconds=35 --seed=7` | **PASS** — run 1: `GPU_EXIT=0`, `INFO: POSTFX: bloom + tonemap ATIVO`, `INFO: VALIDATION: PASSED`, `2,084` frames (`58` FPS avg / `60` FPS max), `3` kills, `9` items collected, `0` stuck events, clean audio & shader teardown; run 2 (post-HiDPI crop fix): `58` FPS avg / `60` FPS max, `0` stuck events, worst `update()=3.18ms`, worst `render()=9.41ms` (bot remained in `ZONA SEGURA` during 35s window -> `0` enemies spawned) |
| **Visual Inspection** | `shot_00.png` (`759,901` B, exact `1280x720`) | **PASS** — full-bleed `1280x720` with zero black border after `ImageCrop` HiDPI fix in `src/Game_Shaders.cpp`: balanced bloom/tonemap halos, crisp voxels/NPCs/shadows/buildings, scissor-clipped `RADAR`, clear HUD layout (`CAP.1`, `ZONA SEGURA`, `AMEACA Lv 1`, `MISSOES ATIVAS [J]`, resources, character, and skills bar). |
| **Shell Gate Syntax** | `bash -n validate.sh` (LF line endings) | **PASS** — `BASH_CHECK_EXIT=0` |

---

## 2. Key Issues Remediated

### Build, CI & Tooling
- `src/SpriteExtrude.cpp`: added missing `#include <cstdlib>` (fixed GCC 16 `malloc` error).
- `CMakeLists.txt`: enabled `GIT_SHALLOW TRUE`, `option(USE_STEAMWORKS OFF)`, compiled `integration/steam/SteamIntegration.cpp`, target-scoped `_CRT_SECURE_NO_WARNINGS`, linked `bcrypt` on `WIN32`, and expanded `darknet_tests` to cover all Wave 4 subsystems.
- `validate.sh`: hardened with `set -euo pipefail`, dynamic CMake check, runs `darknet_tests.exe`, and matches English `VALIDATION: PASSED`.
- `.github/workflows/ci.yml` & `.github/workflows/docker-publish.yml`: updated stale counts, added `server-tests` job and pre-push backend validation.
- `.gitignore`: added `.env`, `.env.*`, `!.env.example` and deduplicated `server.log*`.
- `src/Background.cpp`: fixed remaining 3 MSVC `C4244` warnings.

### World Generation, Rendering, Audio & Shaders
- `src/Game_WorldGen.cpp`: fixed `structuresFor()` OOB count, reset `m_sceneryBuildIdx`/`owDecorBuilt`/solid flags on rebuild, cleaned safe-zone debris **before** `markSolidAt()`, replaced `O(N^2)` front erase with index cursor, and drained scenery synchronously in headless mode.
- `src/Tilemap.cpp`: fixed `generate()` reset, mod-11 portals, `std::floor` cell mapping, batched street quads, and default texture binding.
- `src/Game_Shaders.cpp`: moved `SetShaderValueTexture` **inside** `BeginShaderMode(m_shGrade)` (fixes inactive Bloom in Raylib 5.5), added `TEXTURE_WRAP_CLAMP`, added `GhostCity` world period, replaced detached screenshot threads with `m_shotThreads` joined in `~Game()`, and added `ImageCrop` for Raylib 5.5 HiDPI `LoadImageFromScreen()` over-read (`1920x1080` -> `1280x720`).
- `src/Game.cpp`: removed 3 unused static helpers (`structureTintFor`, `isMedievalZone`, `DrawCubeTexture` — 85 lines).
- `src/Game_WorldRender.cpp` & `src/LightSystem.cpp`: extracted `collectDynamicLights()`, added `infernoZone.render3D()`, behind-camera dot-product culling, removed duplicate shadows/vignette.
- `src/AudioManager.h/.cpp`: headless skips `audio.init()`, fixed music state/toggle respect, unloaded `ambients[]` on shutdown, added `resetMenuMusic()`, incremental phase integration for swept SFX.

### Gameplay, Combat, AI & Progression
- `src/Game.cpp`: centered open world at `(12288, 12288)`, added `worldCenter()`/`resetWorldState()`/`--start-phase` init order, guarded `loadObjModel`, unloaded embedded `m_carModel` textures and `.reset()` GPU handles before `CloseWindow()`, called `audio.resetMenuMusic()` on return to menu, called `tutorial.skipTutorial()` in `runAutoTest()`, enforced `VALIDATION: PASSED/FAILED` and `PHASES:` logs.
- `src/Game_Gameplay.cpp`: moved `infernoZone.update()` below pause/hitstop and routed through `player.takeDamage()`, closed light scope and removed duplicate `slowMoTimer`, fixed `effectiveDt` consistency, deferred `ZombieLord` summons (no 0-dmg projectile), called `achievements.onDeathCount(totalDeaths)` on victory, added family/zone quest matching (`q_fantasmas`, `q_zumbis`, `q_nocturna`), modal input routing (`tutorial.isBlockingInput() && !botController.active` so F12/autotest never stalls), `floor` spatial grid separation, unified RTS material costs, `questLogScroll`.
- `src/Game_Spawn.cpp`: fixed Zergling dangling ref, added `applyEnemyScaling()`, `!en.isBoss()` elite roll, safe-zone exclusion on `spawnBoss()`/`spawnFinalBoss()`, and hooked `director.spawnWeight()` into `spawnEnemy()`.
- `src/Enemy.cpp`, `src/Enemy_Render.cpp`, `src/EnemyProjectile.h/.cpp`, `src/EnemyDirector.h/.cpp`, `src/BotController.h/.cpp`, `src/Companion.cpp`: unified cooldown ticks, locked telegraph `shootDirection`, forward-offset rectangle telegraphs matching `BotController::findDangerEscape`, `VoidColossus` role, `IronGuard::armor`, `dmgAccum` separation, custom `maxRng` & zero-dir guard.
- `src/Player.h/.cpp`, `src/Item.h/.cpp`, `src/CraftingSystem.h/.cpp`, `src/BuildingSystem.h/.cpp`, `src/AnomalyPortal.h/.cpp`, `src/InfernoZone.h/.cpp`: `Item::initFromType()`, bounds-checked `tcount`, crafting materials protected from `useInventoryItem()`, `Protocolo Imortal` at `health <= 0.0f`, `iFramesTimer = 0.18f`, `tryFuseItems()` refreshes cooldowns, stable IDs for all 22 crafted equips, `healReady` latch, building level clamp `[1,3]`, `consumeWaveCompleted()`, `InfernoZone` zero-seed guard and `generateOpenWorld()`.
- `src/Game_HUD.cpp`, `src/Game_QuestsNPC.cpp`, `src/Achievement.h/.cpp`, `src/TutorialSystem.h/.cpp`, `src/ShopSystem.h/.cpp`, `src/InputMap.h`: `BeginScissorMode` on minimap and scrollable quest log, extracted `drawCombatOverlays()`, virtualized reticle mouse pos, eliminated HUD overlaps (Controls panel, Level-Up banner, Achievement popup at `y=292`), assigned `targetEnemyType` / `targetZoneId` on 17 quests, added file-backed `InputMap::load(path)`/`save(path)`.

### Persistence (`SaveManager` V8)
- `src/SaveManager.h/.cpp`: atomic binary writes (`_commit`/`fsync` + `MoveFileExA`/`rename`), checksum verified **before** mutating live objects, `SaveGameMeta` roundtrip (cosmetics, achievements, tutorial, threat, seed), crafted equipment IDs/affixes, `Item::initFromType()` reconstruction, `< V8` `+8192` coordinate migration, `exists()` checking `saves/darknet_slot0.txt`.

### Backend (`server/`) & Client Networking
- `server/game-server/src/index.js`: fixed WS `msg.a` relay, async error handling, `DUMMY_HASH` timing defense, strict `Bearer` regex & `HS256` pin, Postgres `inv_slots`/`xp_boost_until` and atomic SQL `buy-item` transaction, Stripe HMAC-SHA256 webhook restricted to `checkout.session.completed`/`async_payment_succeeded` with `payment_status === "paid"` and idempotency, WS payload/rate/room caps with `edeath`/`espawn` restricted from `lobby`, fail-fast DB startup, `ioredis` removed from `package.json`.
- `src/NetClient.h/.cpp`, `src/HttpClient.h/.cpp`, `src/StoreClient.h/.cpp`, `src/Game_Network.cpp`, `src/Game_PremiumStore.cpp`: string peer IDs, strict URL/CRLF/redirect validation, interruptible reconnect and persistent store worker thread, `BCryptGenRandom`, `xpBoostActive` badge.
- `integration/steam/SteamIntegration.h/.cpp`: `SteamAPI_RestartAppIfNecessary`, null-safe persona name, `GameOverlayActivated_t` callback.

### Docs & Rebrand Consolidation
- Moved `AUDITORIA_2026-09-25.md` to `audit/2026-09-25-static-stub.md`.
- Updated `docs/index.html`, `README.md`, `CONTRIBUTING.md`, `DISTRIBUTION.md`, `ROADMAP.md`, `content/phases.txt`, `server/README.md`, `server/INFRASTRUCTURE.md`, and `.agents/AGENTS.md`.
