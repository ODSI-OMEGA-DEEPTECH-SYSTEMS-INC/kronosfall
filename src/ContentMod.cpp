#include "ContentMod.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool parseFloatClamped(const std::string& raw, float minVal, float maxVal, float& out) {
    try {
        size_t pos = 0;
        const float val = std::stof(raw, &pos);
        if (pos != raw.size() || !std::isfinite(val)) return false;
        out = std::clamp(val, minVal, maxVal);
        return true;
    } catch (...) {
        return false;
    }
}

bool parseIntClamped(const std::string& raw, int minVal, int maxVal, int& out) {
    try {
        size_t pos = 0;
        const int val = std::stoi(raw, &pos);
        if (pos != raw.size()) return false;
        out = std::clamp(val, minVal, maxVal);
        return true;
    } catch (...) {
        return false;
    }
}

bool parseKeyValue(const std::string& line, std::string& key, std::string& value) {
    std::string cleaned = line;
    const size_t hashPos = cleaned.find('#');
    if (hashPos != std::string::npos) {
        cleaned.resize(hashPos);
    }
    cleaned = trim(cleaned);
    if (cleaned.empty()) return false;

    const size_t eqPos = cleaned.find('=');
    if (eqPos != std::string::npos) {
        key = trim(cleaned.substr(0, eqPos));
        value = trim(cleaned.substr(eqPos + 1));
    } else {
        size_t wsPos = 0;
        while (wsPos < cleaned.size() && !std::isspace(static_cast<unsigned char>(cleaned[wsPos]))) {
            ++wsPos;
        }
        if (wsPos == cleaned.size()) return false;
        key = trim(cleaned.substr(0, wsPos));
        value = trim(cleaned.substr(wsPos + 1));
    }
    return !key.empty() && !value.empty();
}

} // namespace

void ContentModConfig::reset() {
    enemyHpScale     = 1.0f;
    enemyDmgScale    = 1.0f;
    lootDropScale    = 1.0f;
    xpGainScale      = 1.0f;
    socketRerollCost = 220;
    barrelDamage     = 140.0f;
    loadedModFiles.clear();
}

bool ContentModConfig::loadFile(const std::string& path) {
    if (path.empty()) return false;
    std::ifstream in(path);
    if (!in.is_open()) return false;

    std::string line;
    while (std::getline(in, line)) {
        std::string key;
        std::string value;
        if (!parseKeyValue(line, key, value)) continue;

        if (key == "enemyHpScale") {
            parseFloatClamped(value, 0.25f, 5.0f, enemyHpScale);
        } else if (key == "enemyDmgScale") {
            parseFloatClamped(value, 0.25f, 5.0f, enemyDmgScale);
        } else if (key == "lootDropScale") {
            parseFloatClamped(value, 0.25f, 5.0f, lootDropScale);
        } else if (key == "xpGainScale") {
            parseFloatClamped(value, 0.25f, 5.0f, xpGainScale);
        } else if (key == "socketRerollCost") {
            parseIntClamped(value, 10, 50000, socketRerollCost);
        } else if (key == "barrelDamage") {
            parseFloatClamped(value, 20.0f, 1000.0f, barrelDamage);
        }
        // Unknown keys and malformed values are ignored safely.
    }

    loadedModFiles.push_back(path);
    return true;
}

int ContentModConfig::load(const std::string& basePath, const std::string& modsDir) {
    reset();
    int loadedCount = 0;

    if (!basePath.empty() && loadFile(basePath)) {
        ++loadedCount;
    }

    if (!modsDir.empty()) {
        std::error_code ec;
        if (std::filesystem::is_directory(modsDir, ec)) {
            std::vector<std::filesystem::path> modFiles;
            for (const auto& entry : std::filesystem::directory_iterator(modsDir, ec)) {
                if (ec) break;
                std::error_code entryEc;
                if (!entry.is_regular_file(entryEc) || entryEc) continue;
                const std::string ext = toLowerAscii(entry.path().extension().string());
                if (ext == ".txt") {
                    modFiles.push_back(entry.path());
                }
            }
            std::sort(modFiles.begin(), modFiles.end(),
                      [](const std::filesystem::path& a, const std::filesystem::path& b) {
                          return a.filename().string() < b.filename().string();
                      });
            for (const auto& p : modFiles) {
                if (loadFile(p.string())) {
                    ++loadedCount;
                }
            }
        }
    }

    return loadedCount;
}
