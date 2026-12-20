#pragma once

#include "Player.h"
#include "Quest.h"
#include "Zone.h"
#include <cstdint>
#include <vector>
#include <string>

static constexpr int SAVE_SLOTS = 3;
static constexpr int SAVE_VERSION = 8;   // V8: full metadata, crafted eq IDs/affixes, binary checksum-before-mutate

struct SaveSlotInfo {
    bool        exists      = false;
    int         slot        = 0;
    int         playerLevel = 1;
    float       playMinutes = 0.f;
    int         totalKills  = 0;
    int         currentZone = 0;
    std::string saveDate;
};

// Optional extended gameplay state persisted in V8 saves.
struct SaveGameMeta {
    bool     loaded            = false;
    int      loadedVersion     = 0;
    int      difficultyLevel   = 0;
    int      totalDeaths       = 0;
    int      bossesKilled      = 0;
    int      portalsSealed     = 0;
    float    playMinutes       = 0.0f;
    int      gameTotalKills    = 0;
    int      ngPlus            = 0;
    int      pendingLevelUps   = 0;
    int      pendingEvolutions = 0;
    float    cdEvoMult         = 1.0f;
    float    cdFusionMult      = 1.0f;
    int      owPhase           = 0;
    int      owPhaseKills      = 0;
    int      owKillsAtStart    = 0;
    bool     owBossDown        = false;
    int      storyChapter      = 1;
    bool     finalBossSpawned  = false;
    int      bossPowersAbsorbed = 0;
    int      omegaKillThreshold = 50;
    int      materialMetal     = 0;
    int      materialCarapace  = 0;
    int      playerResources[5] = {0, 0, 0, 0, 0};
    int      totalCreditsEarned = 0;
    bool     hasCosmeticColor  = false;
    Color    playerColor       = WHITE;
    std::vector<std::string> ownedCosmetics;
    bool     tutorialRewardGiven = false;
    bool     tutorialSkipped   = false;
    bool     tutorialActive    = true;
    int      tutorialStep      = 0;
    std::vector<std::string> unlockedAchievements;
    int      zonesVisitedSet   = 0;
    int      threatLevel       = 1;
    unsigned worldSeed         = 0;
    bool     coordMigrated     = false;
};

class SaveManager {
public:
    // Legacy single-file path (kept for backward compat)
    static constexpr const char* saveFile = "darknet_save.txt";

    // Multi-slot API
    static void save(const Player& player, const std::vector<Quest>& quests, ZoneID zone,
                     int slot = 0, float playMinutes = 0.f, int totalKills = 0,
                     int totalDeaths = 0, int bossesKilled = 0, int portalsSealed = 0,
                     int difficultyLevel = 0, int gameTotalKills = 0,
                     const std::vector<std::string>* buildingLines = nullptr,
                     int ngPlus = 0,
                     const SaveGameMeta* meta = nullptr);
    static bool load(Player& player, std::vector<Quest>& quests, ZoneID& zone, int slot = 0,
                     int* gameTotalKillsOut = nullptr,
                     std::vector<std::string>* buildingLinesOut = nullptr,
                     int* ngPlusOut = nullptr,
                     SaveGameMeta* metaOut = nullptr);
    static bool hasSave(int slot = 0);
    static void deleteSave(int slot = 0);
    static SaveSlotInfo getSlotInfo(int slot);
    static void renderSaveSlots(int screenW, int screenH, int highlightSlot = 0);

    // Checks slot 0 (saves/darknet_slot0.txt) with fallback to legacy darknet_save.txt
    static bool exists();

private:
    static std::string slotPath(int slot);
    static void ensureSavesDir();
};
