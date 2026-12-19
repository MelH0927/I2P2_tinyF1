#pragma once

#include <allegro5/allegro.h>

// The game is drawn on a 1280 x 720 canvas ("screen units"). The window may be bigger
// (a Retina screen has twice as many pixels, or the player resized the window):
// the canvas is scaled to fit it, with black bars if the shape differs.
//
// Everything that sets a transform or a clipping rectangle in screen units goes through here.
class Screen {
public:
    static constexpr int kWidth = 1280;
    static constexpr int kHeight = 720;

    // The window's backbuffer is now pixelWidth x pixelHeight.
    static void resize(int pixelWidth, int pixelHeight);
    static float scale() { return scale_; }  // pixels per screen unit

    // Start of a frame: black bars, then clip drawing to the canvas.
    static void beginFrame();
    // Draw in screen units (0..1280, 0..720).
    static void useScreenTransform();
    // Draw with `local` (screen units, e.g. the camera) placed on the canvas.
    static void use(const ALLEGRO_TRANSFORM& local);
    // Clip to a rectangle given in screen units.
    static void clip(float x, float y, float w, float h);

private:
    static float scale_;
    static float offsetX_, offsetY_;
    static int pixelWidth_, pixelHeight_;
};
