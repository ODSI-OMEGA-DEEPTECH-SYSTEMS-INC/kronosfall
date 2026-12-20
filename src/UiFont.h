#pragma once

#include <raylib.h>

namespace UiFont {
    // Loads a UTF-8 capable TTF font (Latin-1 + typographic dashes/ellipsis + Omega).
    // Safe no-op when the window is not ready or no font file is available.
    void init();

    // Unloads the custom font if one was loaded.
    void shutdown();

    // Returns true when a custom TTF font is active.
    bool isLoaded();

    // Returns the active font (custom font if loaded, otherwise raylib default font).
    const Font& get();

    // Draws UTF-8 text using the custom font when loaded, falling back to DrawText.
    void draw(const char* text, int x, int y, int fontSize, Color color);

    // Measures text width in pixels using the custom font when loaded, falling back to MeasureText.
    int measure(const char* text, int fontSize);
}
