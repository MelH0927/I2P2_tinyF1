#pragma once

#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <string>

#include "car/BrakeModel.h"
#include "car/TyreSet.h"
#include "ui/Text.h"

// Colours and small drawing pieces shared by the HUD and the steering-wheel display.
namespace hud {

inline ALLEGRO_COLOR rgb(int r, int g, int b) { return al_map_rgb(r, g, b); }
inline ALLEGRO_COLOR white() { return rgb(240, 240, 240); }
inline ALLEGRO_COLOR grey() { return rgb(150, 155, 165); }
inline ALLEGRO_COLOR dim() { return rgb(70, 74, 82); }
inline ALLEGRO_COLOR green() { return rgb(70, 200, 120); }
inline ALLEGRO_COLOR amber() { return rgb(245, 190, 30); }
inline ALLEGRO_COLOR red() { return rgb(230, 60, 60); }
inline ALLEGRO_COLOR cyan() { return rgb(60, 220, 255); }
inline ALLEGRO_COLOR orange() { return rgb(255, 150, 30); }
inline ALLEGRO_COLOR pitBlue() { return rgb(80, 200, 255); }
inline ALLEGRO_COLOR purple() { return rgb(190, 120, 255); }

inline ALLEGRO_COLOR levelColor(double fraction) {  // high = good (battery)
    return fraction > 0.40 ? green() : fraction > 0.15 ? amber() : red();
}

inline ALLEGRO_COLOR resultColor(BrakeResult r) {
    switch (r) {
        case BrakeResult::Perfect: return green();
        case BrakeResult::Good: return amber();
        case BrakeResult::Early: return rgb(60, 160, 240);
        case BrakeResult::Late: return rgb(180, 100, 220);
        case BrakeResult::None: break;
    }
    return white();
}

inline ALLEGRO_COLOR compoundColor(Compound c) {
    switch (c) {
        case Compound::Soft: return rgb(230, 50, 50);
        case Compound::Medium: return rgb(245, 205, 40);
        case Compound::Hard: return rgb(235, 235, 235);
    }
    return white();
}

inline void panel(float x, float y, float w, float h) {
    al_draw_filled_rounded_rectangle(x, y, x + w, y + h, 6, 6, al_premul_rgba(12, 14, 20, 200));
}

// Horizontal bar, value in 0..1.
inline void bar(float x, float y, float w, float h, double value, ALLEGRO_COLOR fill) {
    al_draw_filled_rectangle(x, y, x + w, y + h, rgb(45, 48, 56));
    al_draw_filled_rectangle(x, y, x + w * static_cast<float>(std::clamp(value, 0.0, 1.0)), y + h, fill);
}

// A small white key cap, e.g. "SPACE".
inline void keyChip(float x, float y, const std::string& key) {
    const float w = std::max(18.0f, Text::width(key, 13) + 8);
    al_draw_filled_rounded_rectangle(x, y, x + w, y + 18, 3, 3, rgb(230, 230, 230));
    Text::draw(x + w / 2, y + 2, rgb(20, 20, 20), 13, ALLEGRO_ALIGN_CENTRE, key);
}

// A pill that is filled when active.
inline void chip(float x, float y, float w, const std::string& label, bool active, ALLEGRO_COLOR color) {
    if (active) al_draw_filled_rounded_rectangle(x, y, x + w, y + 20, 4, 4, color);
    else al_draw_rounded_rectangle(x, y, x + w, y + 20, 4, 4, dim(), 1);
    Text::draw(x + w / 2, y + 3, active ? rgb(15, 15, 20) : grey(), 13, ALLEGRO_ALIGN_CENTRE, label);
}

// The tyre icon: a coloured ring with the compound letter.
inline void tyreIcon(float cx, float cy, float r, Compound c, int textSize) {
    const ALLEGRO_COLOR color = compoundColor(c);
    al_draw_circle(cx, cy, r, color, r * 0.3f);
    const char letter[2] = {compoundLetter(c), 0};
    Text::draw(cx, cy - Text::lineHeight(textSize) / 2.0f, color, textSize, ALLEGRO_ALIGN_CENTRE, letter);
}

}  // namespace hud
