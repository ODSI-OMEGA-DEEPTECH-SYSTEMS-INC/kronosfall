#pragma once
#include <raylib.h>
#include <string>

enum class WorldEventType {
    None = 0,
    HackTerminal,
    KronosConvoy,
    EliteBounty
};

struct WorldEvent {
    WorldEventType type = WorldEventType::None;
    bool active = false;
    bool completed = false;
    bool failed = false;
    Vector2 position = {0.0f, 0.0f};
    Vector2 destination = {0.0f, 0.0f};
    float radius = 140.0f;
    float progress = 0.0f;
    float duration = 20.0f;
    float timer = 90.0f;
    bool targetSpawned = false;
    bool waveTriggered = false;
    int rewardCredits = 250;
    int rewardXP = 300;
    std::string titleKey;
    std::string descKey;
};

class WorldEventManager {
public:
    WorldEvent current;
    float spawnCooldown = 25.0f;
    int eventsCompleted = 0;

    void reset();
    void spawnRandomEvent(Vector2 center, float safeRadius, float phaseRadius, int phase);
    void spawnEvent(WorldEventType type, Vector2 pos, int phase);

    void update(float dt, Vector2 playerPos, bool inSafeZone,
                int& outRewardCredits, int& outRewardXP,
                bool& outSpawnRareDrop, Vector2& outDropPos,
                bool& outNeedWave, Vector2& outWavePos);

    bool notifyTargetEnemyKilled(Vector2 pos);
    void render3D() const;
    void renderHUD(int screenW, int screenH) const;

private:
    bool pendingReward_ = false;
    int pendingCredits_ = 0;
    int pendingXP_ = 0;
    Vector2 pendingDropPos_ = {0.0f, 0.0f};
    float maxTimer_ = 90.0f;
};
