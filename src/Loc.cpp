#include "Loc.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace {
    std::unordered_map<std::string, std::string> g_strings;
    std::string g_currentLang = "pt";

    void stripUtf8Bom(std::string& line) {
        if (line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
    }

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

    bool parseLangFile(const std::string& path, std::unordered_map<std::string, std::string>& out) {
        std::ifstream file(path, std::ios::in | std::ios::binary);
        if (!file.is_open()) {
            return false;
        }

        out.clear();
        std::string line;
        bool firstLine = true;
        while (std::getline(file, line)) {
            if (firstLine) {
                stripUtf8Bom(line);
                firstLine = false;
            }
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            const std::string trimmed = trim(line);
            if (trimmed.empty() || trimmed[0] == '#') {
                continue;
            }

            const size_t eq = trimmed.find('=');
            if (eq == std::string::npos || eq == 0) {
                continue;
            }

            std::string key = trim(trimmed.substr(0, eq));
            std::string val = trim(trimmed.substr(eq + 1));
            if (!key.empty()) {
                out[key] = std::move(val);
            }
        }
        return true;
    }

    std::vector<std::string> splitPipe(const std::string& line) {
        std::vector<std::string> fields;
        std::stringstream ss(line);
        std::string item;
        while (std::getline(ss, item, '|')) {
            fields.push_back(trim(item));
        }
        return fields;
    }
}

namespace Loc {

bool load(const std::string& lang, const std::string& dir) {
    const std::string requested = lang.empty() ? "pt" : lang;
    std::string primaryPath = dir + "/lang_" + requested + ".txt";

    std::unordered_map<std::string, std::string> loaded;
    if (parseLangFile(primaryPath, loaded)) {
        g_strings = std::move(loaded);
        g_currentLang = requested;
        return true;
    }

    if (requested != "pt") {
        std::string fallbackPath = dir + "/lang_pt.txt";
        if (parseLangFile(fallbackPath, loaded)) {
            g_strings = std::move(loaded);
            g_currentLang = "pt";
            return true;
        }
    }

    return false;
}

void setLang(const std::string& lang) {
    load(lang);
}

const std::string& currentLang() {
    return g_currentLang;
}

const char* tr(const std::string& key, const char* fallback) {
    auto it = g_strings.find(key);
    if (it != g_strings.end()) {
        return it->second.c_str();
    }
    return fallback ? fallback : key.c_str();
}

std::vector<StoryActDef> loadStoryActs(const std::string& path) {
    std::vector<StoryActDef> acts;
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file.is_open()) {
        return acts;
    }

    std::string line;
    bool firstLine = true;
    while (std::getline(file, line)) {
        if (firstLine) {
            stripUtf8Bom(line);
            firstLine = false;
        }
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        const std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }

        const auto fields = splitPipe(trimmed);
        if (fields.size() < 7) {
            continue;
        }

        try {
            StoryActDef def;
            def.act = std::stoi(fields[0]);
            def.phaseIndex = std::stoi(fields[1]);
            def.speaker = fields[2];
            def.titlePt = fields[3];
            def.subPt = fields[4];
            def.titleEn = fields[5];
            def.subEn = fields[6];
            acts.push_back(std::move(def));
        } catch (...) {
            continue;
        }
    }

    std::sort(acts.begin(), acts.end(), [](const StoryActDef& a, const StoryActDef& b) {
        if (a.phaseIndex != b.phaseIndex) return a.phaseIndex < b.phaseIndex;
        return a.act < b.act;
    });
    return acts;
}

} // namespace Loc
