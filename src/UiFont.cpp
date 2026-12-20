#include "UiFont.h"

#include <vector>

namespace {
    constexpr int kBaseFontSize = 32;
    constexpr float kFontSpacing = 0.8f;

    Font g_font = {};
    bool g_loaded = false;

    std::vector<int> buildCodepoints() {
        std::vector<int> cps;
        cps.reserve((0xFF - 0x20 + 1) + 4);
        for (int cp = 0x20; cp <= 0xFF; ++cp) {
            cps.push_back(cp);
        }
        cps.push_back(0x2013); // en-dash
        cps.push_back(0x2014); // em-dash
        cps.push_back(0x2026); // horizontal ellipsis
        cps.push_back(0x03A9); // Greek capital letter Omega
        return cps;
    }

    bool tryLoadFont(const char* path, const std::vector<int>& codepoints) {
        if (!FileExists(path)) {
            return false;
        }
        Font candidate = LoadFontEx(
            path,
            kBaseFontSize,
            const_cast<int*>(codepoints.data()),
            static_cast<int>(codepoints.size())
        );
        if (candidate.texture.id == 0 || candidate.glyphCount <= 0) {
            return false;
        }
        SetTextureFilter(candidate.texture, TEXTURE_FILTER_BILINEAR);
        g_font = candidate;
        g_loaded = true;
        return true;
    }
}

namespace UiFont {

void init() {
    if (g_loaded || !IsWindowReady()) {
        return;
    }

    const std::vector<int> codepoints = buildCodepoints();
    const char* candidates[] = {
        "resources/fonts/kronos.ttf",
#ifdef _WIN32
        "C:/Windows/Fonts/bahnschrift.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/consola.ttf",
#elif defined(__APPLE__)
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
#else
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
#endif
    };

    for (const char* path : candidates) {
        if (tryLoadFont(path, codepoints)) {
            return;
        }
    }
}

void shutdown() {
    if (g_loaded) {
        if (IsWindowReady()) {
            UnloadFont(g_font);
        }
        g_font = {};
        g_loaded = false;
    }
}

bool isLoaded() {
    return g_loaded;
}

const Font& get() {
    if (g_loaded) {
        return g_font;
    }
    static Font defaultFont = {};
    defaultFont = GetFontDefault();
    return defaultFont;
}

void draw(const char* text, int x, int y, int fontSize, Color color) {
    if (!text || text[0] == '\0') {
        return;
    }
    if (g_loaded) {
        DrawTextEx(
            g_font,
            text,
            Vector2{ static_cast<float>(x), static_cast<float>(y) },
            static_cast<float>(fontSize),
            kFontSpacing,
            color
        );
    } else {
        DrawText(text, x, y, fontSize, color);
    }
}

int measure(const char* text, int fontSize) {
    if (!text || text[0] == '\0') {
        return 0;
    }
    if (g_loaded) {
        const Vector2 sz = MeasureTextEx(g_font, text, static_cast<float>(fontSize), kFontSpacing);
        return static_cast<int>(sz.x + 0.5f);
    }
    return MeasureText(text, fontSize);
}

} // namespace UiFont
