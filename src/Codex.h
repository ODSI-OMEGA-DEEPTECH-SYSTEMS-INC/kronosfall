#pragma once
#include <array>
#include <string>

// Pure C++17 enemy codex (zero raylib dependency).
struct CodexEntryInfo {
    int         typeId;
    const char* name;
    const char* faction;
    const char* weakness;
    const char* lore;
};

class CodexSystem {
public:
    // Matches EnemyType 0..51 (Scout .. Archon) in src/Enemy.h.
    static constexpr int kEnemyTypeCount = 52;

    CodexSystem();

    void reset();
    void recordEncounter(int typeId);
    void recordKill(int typeId);

    bool isDiscovered(int typeId) const;
    int  killsFor(int typeId) const;
    int  encountersFor(int typeId) const;
    int  discoveredCount() const;
    int  totalKills() const;

    static constexpr int totalTypes() { return kEnemyTypeCount; }
    static CodexEntryInfo entryInfo(int typeId);

    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    static bool isValidType(int typeId) {
        return typeId >= 0 && typeId < kEnemyTypeCount;
    }

    std::array<int, kEnemyTypeCount> encounters_{};
    std::array<int, kEnemyTypeCount> kills_{};
};
