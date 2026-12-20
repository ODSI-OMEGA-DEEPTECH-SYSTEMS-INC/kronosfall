# KRONOSFALL

> **The Darknet is falling. Make Kronos fall.**
> A top-down action RPG in C++17 with raylib 5.5 — formerly developed as *Darknet Prototype*.

[![CI](https://github.com/OmegaSoftDLL/kronosfall/actions/workflows/ci.yml/badge.svg)](https://github.com/OmegaSoftDLL/kronosfall/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](./LICENSE)

A top-down action RPG prototype built in C++17 with raylib 5.5, featuring the 2.5D isometric renderer, procedural open-world zones, crafting, building, skill trees, NPCs, quests, and multiplayer groundwork.

> **Note:** Design documents, this README, and docs are in English. Source code comments and some runtime strings are still being translated from Portuguese — contributions that improve translations are welcome.

## Current Features

- **2.5D Isometric Rendering**: 3D world with voxelized entities captured from procedural 2D art (`ensureVoxel` / `drawVoxel` via `src/SpriteExtrude.cpp`).
- **Open World & Phases**: Multiple biomes (LA Ruins, Ghost City, Dark Forest, Cursed Farm, Cemetery, Bunker, Kronos Forge, Abandoned Manor, Kronos Nexus, Inferno Zone, Catacombs) with chunk streaming.
- **Combat**: WASD movement, mouse aiming, melee/ranged attacks, skills, dodge, hit-stop, screen shake, and damage numbers.
- **Progression**: Level-ups, evolution paths, skill tree with perks, equipment, crafting materials, and gem store.
- **NPCs & Quests**: Dialog system, merchants, service NPCs, and quest lines.
- **Building System**: Defensive structures (turrets, barracks, houses, walls) that produce units and generate passive income.
- **Audio**: Procedural music per zone, SFX, and ambient audio.
- **Validation**: Headless bot autotest runs in CI on every push and PR.

## Requirements

- CMake 3.14+
- C++17 compiler (GCC, Clang, or MSVC)
- Git (raylib 5.5 is fetched automatically via CMake FetchContent)

## Building

### Windows (Visual Studio / MSBuild)

```bash
cd kronosfall
mkdir build && cd build
cmake .. -A x64
cmake --build . --config Release
```

### Windows / Linux / macOS (Make/Ninja)

```bash
cd kronosfall
mkdir build && cd build
cmake ..
cmake --build . --config Release -j
```

## Running

```bash
# Windows
./build/Release/darknet.exe

# Linux / macOS
./build/darknet
```

### Headless autotest (CI mode)

```bash
./build/Release/darknet.exe --headless --autotest --test-seconds=120 --seed=7
```

## Controls

| Key | Action |
|-----|--------|
| `WASD` / `Arrows` | Move |
| `Mouse` | Aim |
| `Left Click` | Attack / interact |
| `Right Click` | Move to cursor |
| `1-6` | Skills |
| `E` | Interact / talk / use portal |
| `I` | Inventory |
| `X` | Skill tree |
| `L` / `K` | Level-up / Evolution screen |
| `P` | Cycle zones (debug) |
| `F12` | Toggle bot |
| `ESC` | Pause / close UI |

## Validation

Every push and pull request to `main` runs the CI pipeline:

1. Build `darknet` in Release and Debug.
2. Build and run unit tests (`darknet_tests`, 36 cases / 1443 assertions).
3. Run the headless bot autotest for 120 seconds with two fixed seeds.

Local validation script:

```bash
./validate.sh 120 7
./validate.sh 120 20260821
```

## Contributing

Contributions are welcome. The project is still a prototype with active technical debt; the best way to help is:

1. **Open an issue** describing the bug, imbalance, or missing feature.
2. **Fork the repository**, create the feature branch, and keep changes focused.
3. **Run the validation gates** before opening the PR:
   - Build must pass in both Debug and Release.
   - `darknet_tests.exe` must pass.
   - `./validate.sh 120 7` and `./validate.sh 120 20260821` must print `APPROVED` / `VALIDATION: PASSED`.
4. **Open the pull request** against `main` with the clear description and test results.

See `audit/2026-12-20-full-remediation-audit.md` for the latest remediation results, `audit/2026-09-13-resumption-audit.md` for the resumption status, and `audit/2026-09-06-full-audit.md` for historical priorities.

## Getting the Word Out

To attract contributors and players:

- **Add topics** to the GitHub repository (e.g., `game`, `rpg`, `raylib`, `cpp`, `isometric`, `open-world`).
- **Enable Discussions and Issues** in the repository settings for feedback.
- **Post on relevant communities**:
  - [r/roguelikedev](https://www.reddit.com/r/roguelikedev/) / [r/gamedev](https://www.reddit.com/r/gamedev/)
  - [raylib Discord](https://discord.gg/raylib)
  - [itch.io](https://itch.io) (upload builds)
  - [Game Dev Stack Exchange](https://gamedev.stackexchange.com)
- **Create a short GIF/video** of gameplay and add it to the README.

## License

This project uses a dual-license model:

- **Source code** (`src/`, `server/`, `tests/`, `integration/`, build scripts, workflows):
  [MIT License](./LICENSE) — free for commercial and non-commercial use, with attribution.
- **Creative content** (`resources/` assets, `content/` game data, `DARKNET_STORY.md`):
  [CC BY-NC 4.0](./LICENSE-CONTENT.md) — share and adapt with attribution;
  **commercial use requires permission** from OmegaSoftDLL.

This means you can use the engine code in a sold product, but not this game's story,
characters, or assets. See `LICENSE-CONTENT.md` for the full terms.

## Trademarks

"KRONOSFALL", "Darknet", "Darknet Prototype", "KRONOS", and the character and location names are
unregistered trademarks of **OmegaSoftDLL**. The MIT/CC licenses above do not grant
any trademark rights; do not use these names to brand or promote derivative products.

## Links

- Repository: https://github.com/OmegaSoftDLL/kronosfall
- CI Status: https://github.com/OmegaSoftDLL/kronosfall/actions
