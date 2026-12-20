#pragma once
#include <string>
#include <vector>

// Pure C++17 data-driven balance & mod loader (zero raylib dependency).
struct ContentModConfig {
    float enemyHpScale     = 1.0f;    // clamped [0.25f, 5.0f]
    float enemyDmgScale    = 1.0f;    // clamped [0.25f, 5.0f]
    float lootDropScale    = 1.0f;    // clamped [0.25f, 5.0f]
    float xpGainScale      = 1.0f;    // clamped [0.25f, 5.0f]
    int   socketRerollCost = 220;     // clamped [10, 50000]
    float barrelDamage     = 140.0f;  // clamped [20.0f, 1000.0f]

    std::vector<std::string> loadedModFiles;

    void reset();
    bool loadFile(const std::string& path);
    int  load(const std::string& basePath, const std::string& modsDir = "");
};
