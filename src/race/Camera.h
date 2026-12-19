#pragma once

#include "track/Track.h"

// Follows the player's car. World units are metres; zoom is pixels per metre.
class Camera {
public:
    // anchorY: where the followed point sits on screen (0 = top, 1 = bottom)
    Camera(int screenWidth, int screenHeight, double zoom, double anchorY = 0.5);

    // Center on `target`, looking a bit ahead in the direction of travel.
    void follow(const Vec2& target, double heading, double speed, double dt);
    void snapTo(const Vec2& target);

    void apply() const;  // set the world transform for drawing the track and cars
    Vec2 worldToScreen(const Vec2& world) const;
    void visibleArea(Vec2& topLeft, Vec2& bottomRight) const;  // in world metres

private:
    int screenWidth_, screenHeight_;
    double zoom_;
    double anchorY_;
    Vec2 center_;
};
