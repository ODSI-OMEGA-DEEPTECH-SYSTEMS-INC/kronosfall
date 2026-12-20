# Steamworks Integration Guide (KRONOSFALL)

`integration/steam/SteamIntegration.h` compiles as a safe offline no-op by default so KRONOSFALL builds and runs without the Steamworks SDK.

## Enabling Live Steamworks
1. Register your AppID in the **Steamworks Partner** portal.
2. Download the official **Steamworks SDK** and extract its `public/` and `redistributable_bin/` directories into `third_party/steamworks/` (do **not** commit proprietary SDK binaries).
3. Configure and build with Steamworks enabled:
   ```bash
   cmake -B build -A x64 -DUSE_STEAMWORKS=ON
   cmake --build build --config Release --target darknet
   ```
   Link `steam_api64.lib` (Windows) or `libsteam_api.so` (Linux) and ship `steam_api64.dll` / `libsteam_api.so` next to `darknet.exe` / `darknet`.
4. For local testing before Steam launch, place a `steam_appid.txt` containing your AppID next to the executable.

## Features Wired in Code
- **Overlay Auto-Pause:** `Game::run()` automatically pauses simulation while `SteamIntegration::overlayActive()` is `true` and resumes when closed.
- **Persona Name:** `Game_Network.cpp` uses `SteamIntegration::playerName()` when Steamworks is active.
- **Rich Presence:** `Game_Phases.cpp` and `Game.cpp` call `SteamIntegration::setRichPresence("status", ...)` on zone and mode transitions.
- **Steam Cloud:** `SaveManager::save()` mirrors saves and `SaveManager::load()` falls back to Steam Remote Storage for:
  - `kronosfall_slot0.sav`
  - `kronosfall_slot1.sav`
  - `kronosfall_slot2.sav`
- **Achievements:** Import all 36 `api_name` entries from [`achievements_manifest.json`](achievements_manifest.json) in the Steamworks Partner *Stats & Achievements* panel (exact parity with `src/Achievement.cpp`).

## Steamworks Partner Checklist
- Enable **Steam Cloud** with quota >= 10 MB and max file count >= 10.
- Register all 36 achievements using `api_name` values from `achievements_manifest.json`.
- Upload store assets (Header Capsule `920x430`, Small Capsule `462x174`, Main Capsule `1232x706`, Hero `3840x1240`, Library Logo, and `1920x1080` screenshots).
- Add Linux depot (`kronosfall-v*-linux-x64.tar.gz`) for Steam Deck compatibility.
