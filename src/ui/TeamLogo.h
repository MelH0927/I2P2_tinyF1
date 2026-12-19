#pragma once

#include <string>

// Small team emblems for the HUD (team radio card).
// If data/logos/<team id>.png exists it is drawn, scaled to fit; otherwise a simplified
// emblem is drawn with primitives so the game needs no image files.
namespace TeamLogo {

// Draws the emblem centred on (cx, cy), fitting a size x size box.
void draw(const std::string& teamId, float cx, float cy, float size, float alpha = 1.0f);

// Frees loaded PNGs (call before the display is destroyed).
void shutdown();

}  // namespace TeamLogo
