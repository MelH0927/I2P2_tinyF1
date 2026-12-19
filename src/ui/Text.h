#pragma once

#include <allegro5/allegro.h>
#include <allegro5/allegro_font.h>

#include <map>
#include <string>
#include <vector>

// Draws text at a pixel size. Uses the design font (DIN Alternate Bold, macOS) when it
// can be loaded, otherwise a common bold font (Arial, Segoe UI, Liberation / DejaVu Sans),
// otherwise Allegro's built-in 8x8 font scaled up.
class Text {
public:
    // fallbackOnly: skip the design font (to see what another computer shows).
    static bool init(bool fallbackOnly = false);
    static void shutdown();

    static void draw(float x, float y, ALLEGRO_COLOR color, int size, int align, const std::string& text);
    static float width(const std::string& text, int size);
    static int lineHeight(int size);
    // Splits text into lines no wider than maxWidth at this text size.
    static std::vector<std::string> wrap(const std::string& text, int size, float maxWidth);

private:
    static ALLEGRO_FONT* fontFor(int size);

    static std::string ttfPath_;
    static std::map<int, ALLEGRO_FONT*> fonts_;
    static ALLEGRO_FONT* builtin_;
};
