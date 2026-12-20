#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class EndgameType {
    None = 0,
    EndlessArena,
    BossRush,
    DailySeed
};

struct LeaderboardEntry {
    std::string date;
    uint32_t seed      = 0;
    int      mode      = 0;
    int      wave      = 0;
    int      kills     = 0;
    int      score     = 0;
    int      charClass = 0;
};

class EndgameManager {
public:
    EndgameType type           = EndgameType::None;
    uint32_t    seed           = 0;
    int         wave           = 0;
    int         kills          = 0;
    int         bossesKilled   = 0;
    float       elapsed        = 0.0f;
    float       waveCooldown   = 0.0f;
    bool        waveInProgress = false;
    int         mutatorMask    = 0; // bit 0=Frenesi, bit 1=Blindagem, bit 2=Barragem, bit 3=Vampirismo

    static constexpr int kMutatorFrenesi    = (1 << 0);
    static constexpr int kMutatorBlindagem  = (1 << 1);
    static constexpr int kMutatorBarragem   = (1 << 2);
    static constexpr int kMutatorVampirismo = (1 << 3);

    static uint32_t computeDailySeed(int year, int month, int day);
    static uint32_t todayUtcSeed();
    static std::string todayUtcDate();

    void start(EndgameType t, uint32_t runSeed);
    void stop();
    bool isActive() const;
    int  currentWave() const;
    int  computeScore() const;
    std::string activeMutatorName() const;

    // Advances the endgame wave state machine.
    // Returns true when a new wave is triggered; outSpawnCount receives the number
    // of standard enemies (or escorts in BossRush) to spawn, and outSpawnBoss indicates
    // whether a boss should also be spawned for this wave.
    bool update(float dt, int aliveEnemies, int& outSpawnCount, bool& outSpawnBoss);
    void recordKill(bool isBoss);

    static bool saveLeaderboard(const std::string& path,
                                const std::vector<LeaderboardEntry>& entries);
    static std::vector<LeaderboardEntry> loadLeaderboard(const std::string& path);
    static void recordLeaderboardRun(const std::string& path,
                                     const LeaderboardEntry& entry);
};
