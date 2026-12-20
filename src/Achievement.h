#pragma once
#include <raylib.h>
#include <deque>
#include <string>
#include <vector>

struct Achievement {
    std::string id;
    std::string title;
    std::string description;
    std::string icon;
    bool        unlocked       = false;
    float       displayTimer   = 0.0f;  // popup countdown
    int         requirement    = 1;
    int         progress       = 0;
    int         rewardXP       = 0;
    int         rewardCredits  = 0;
};

class AchievementSystem {
public:
    struct PopupEntry {
        std::string text;
        Color       color    = {255, 200, 0, 255};
        float       duration = 4.0f;
    };

    std::vector<Achievement> achievements;
    std::deque<PopupEntry>   popupQueue;
    float                    popupTimer       = 0.0f;
    int                      visitedZonesMask = 0;
    class Player*            playerPtr        = nullptr;
    class AudioManager*      audioPtr         = nullptr;

    void init();
    void update(float dt);
    void checkProgress(const std::string& id, int value);
    void unlock(const std::string& id);
    void renderPopup(int screenW, int screenH) const;

    // Persistence helpers (SaveManager V8)
    std::vector<std::string> getUnlockedIds() const;
    void restoreUnlockedIds(const std::vector<std::string>& ids);
    int  getVisitedZonesMask() const { return visitedZonesMask; }
    void setVisitedZonesMask(int mask);

    // Progress reporters called from Game
    void onKill(int totalKills);
    void onLevelUp(int level);
    void onPortalClosed(int total);
    void onBossKilled(int totalBosses);
    void onItemFound(int rarityInt);
    void onZoneVisited(int zoneId);
    void onPlaytime(float minutes);
    void onCreditsEarned(int total);
    void onDeathCount(int deaths);
    void onKillStreak(int streak);

private:
    Achievement* findById(const std::string& id);
    static int   countBits(int mask);
};
