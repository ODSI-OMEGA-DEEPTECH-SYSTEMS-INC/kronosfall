#pragma once

#include <string>
#include <vector>

struct StoryActDef {
    int act = 1;
    int phaseIndex = 0;
    std::string speaker;
    std::string titlePt;
    std::string subPt;
    std::string titleEn;
    std::string subEn;
};

namespace Loc {
    // Loads "<dir>/lang_<lang>.txt" (UTF-8 key=value). Falls back to "<dir>/lang_pt.txt" if missing.
    bool load(const std::string& lang, const std::string& dir = "content");

    // Convenience wrapper that calls load(lang).
    void setLang(const std::string& lang);

    // Returns the active language code (e.g. "pt" or "en").
    const std::string& currentLang();

    // Looks up a localized string with stable pointer storage until the next load().
    // Returns fallback (or key.c_str() if fallback is null) when missing.
    const char* tr(const std::string& key, const char* fallback = nullptr);

    // Loads data-driven story acts from "act | phaseIndex | speaker | title_pt | sub_pt | title_en | sub_en".
    std::vector<StoryActDef> loadStoryActs(const std::string& path = "content/story_acts.txt");
}
