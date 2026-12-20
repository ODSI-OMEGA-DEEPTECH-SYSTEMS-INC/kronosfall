#include "EndgameMode.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace {

void getCurrentUtcTm(std::tm& out) {
    out = {};
    const std::time_t now = std::time(nullptr);
#ifdef _WIN32
    gmtime_s(&out, &now);
#else
    gmtime_r(&now, &out);
#endif
}

std::string sanitizeDateToken(const std::string& raw) {
    if (raw.empty()) return "-";
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') out.push_back('_');
        else out.push_back(c);
    }
    return out;
}

bool atomicReplaceFile(const std::string& tmpPath, const std::string& dstPath) {
#ifdef _WIN32
    return MoveFileExA(tmpPath.c_str(), dstPath.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return std::rename(tmpPath.c_str(), dstPath.c_str()) == 0;
#endif
}

bool flushAndSyncFile(std::FILE* fp) {
    if (!fp) return false;
    if (std::fflush(fp) != 0) return false;
#ifdef _WIN32
    int fd = _fileno(fp);
    if (fd >= 0 && _commit(fd) != 0) return false;
#else
    int fd = fileno(fp);
    if (fd >= 0 && fsync(fd) != 0) return false;
#endif
    return true;
}

} // namespace

uint32_t EndgameManager::computeDailySeed(int year, int month, int day) {
    uint32_t key = static_cast<uint32_t>(year * 10000 + month * 100 + day);
    uint32_t h = key ^ 0x9E3779B9u;
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return (h == 0u) ? 1u : h;
}

uint32_t EndgameManager::todayUtcSeed() {
    std::tm t{};
    getCurrentUtcTm(t);
    return computeDailySeed(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
}

std::string EndgameManager::todayUtcDate() {
    std::tm t{};
    getCurrentUtcTm(t);
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d",
                  t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    return std::string(buf);
}

void EndgameManager::start(EndgameType t, uint32_t runSeed) {
    type           = t;
    seed           = runSeed;
    wave           = 0;
    kills          = 0;
    bossesKilled   = 0;
    elapsed        = 0.0f;
    waveCooldown   = (t == EndgameType::None) ? 0.0f : 0.5f;
    waveInProgress = false;
    mutatorMask    = 0;
}

void EndgameManager::stop() {
    type           = EndgameType::None;
    seed           = 0;
    wave           = 0;
    kills          = 0;
    bossesKilled   = 0;
    elapsed        = 0.0f;
    waveCooldown   = 0.0f;
    waveInProgress = false;
    mutatorMask    = 0;
}

bool EndgameManager::isActive() const {
    return type != EndgameType::None;
}

int EndgameManager::currentWave() const {
    return wave;
}

int EndgameManager::computeScore() const {
    return wave * 100 + kills * 25 + bossesKilled * 400;
}

std::string EndgameManager::activeMutatorName() const {
    std::string out;
    auto append = [&](const char* label) {
        if (!out.empty()) out += " + ";
        out += label;
    };
    if (mutatorMask & kMutatorFrenesi)    append("Frenesi");
    if (mutatorMask & kMutatorBlindagem)  append("Blindagem");
    if (mutatorMask & kMutatorBarragem)   append("Barragem");
    if (mutatorMask & kMutatorVampirismo) append("Vampirismo");
    return out.empty() ? "-" : out;
}

bool EndgameManager::update(float dt, int aliveEnemies, int& outSpawnCount, bool& outSpawnBoss) {
    outSpawnCount = 0;
    outSpawnBoss  = false;
    if (!isActive()) return false;

    if (dt > 0.0f) elapsed += dt;

    if (aliveEnemies > 0) {
        waveInProgress = true;
        return false;
    }

    if (waveInProgress) {
        waveInProgress = false;
        waveCooldown   = 2.5f;
        return false;
    }

    if (dt > 0.0f) waveCooldown -= dt;
    if (waveCooldown > 0.0f) return false;

    ++wave;
    waveCooldown   = 0.0f;
    waveInProgress = true;

    if (wave >= 2) mutatorMask |= kMutatorFrenesi;
    if (wave >= 4) mutatorMask |= kMutatorBlindagem;
    if (wave >= 6) mutatorMask |= kMutatorBarragem;
    if (wave >= 8) mutatorMask |= kMutatorVampirismo;

    if (type == EndgameType::BossRush) {
        outSpawnBoss  = true;
        outSpawnCount = std::min(6, 1 + wave / 2);
    } else {
        outSpawnCount = std::min(22, 4 + wave * 2);
        outSpawnBoss  = (wave % 3 == 0);
    }

    return true;
}

void EndgameManager::recordKill(bool isBoss) {
    if (!isActive()) return;
    ++kills;
    if (isBoss) ++bossesKilled;
}

bool EndgameManager::saveLeaderboard(const std::string& path,
                                     const std::vector<LeaderboardEntry>& entries) {
    if (path.empty()) return false;

    std::error_code ec;
    std::filesystem::path targetPath(path);
    if (targetPath.has_parent_path()) {
        std::filesystem::create_directories(targetPath.parent_path(), ec);
        if (ec) return false;
    }

    const std::string tmpPath = path + ".tmp";
    std::FILE* fp = std::fopen(tmpPath.c_str(), "wb");
    if (!fp) return false;

    bool writeOk = true;
    for (const auto& e : entries) {
        const std::string safeDate = sanitizeDateToken(e.date);
        const int written = std::fprintf(
            fp, "%s %u %d %d %d %d %d\n",
            safeDate.c_str(),
            static_cast<unsigned int>(e.seed),
            e.mode,
            e.wave,
            e.kills,
            e.score,
            e.charClass);
        if (written < 0) {
            writeOk = false;
            break;
        }
    }

    if (writeOk) writeOk = flushAndSyncFile(fp);
    if (std::fclose(fp) != 0) writeOk = false;

    if (!writeOk) {
        std::remove(tmpPath.c_str());
        return false;
    }

    if (!atomicReplaceFile(tmpPath, path)) {
        std::remove(tmpPath.c_str());
        return false;
    }

    return true;
}

std::vector<LeaderboardEntry> EndgameManager::loadLeaderboard(const std::string& path) {
    std::vector<LeaderboardEntry> entries;
    if (path.empty()) return entries;

    std::ifstream in(path);
    if (!in.is_open()) return entries;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        LeaderboardEntry e;
        if (iss >> e.date >> e.seed >> e.mode >> e.wave >> e.kills >> e.score >> e.charClass) {
            entries.push_back(std::move(e));
        }
    }
    return entries;
}

void EndgameManager::recordLeaderboardRun(const std::string& path,
                                          const LeaderboardEntry& entry) {
    auto entries = loadLeaderboard(path);
    entries.push_back(entry);
    std::stable_sort(entries.begin(), entries.end(),
                     [](const LeaderboardEntry& a, const LeaderboardEntry& b) {
                         return a.score > b.score;
                     });
    if (entries.size() > 10) entries.resize(10);
    saveLeaderboard(path, entries);
}
