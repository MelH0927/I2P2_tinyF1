#include "race/Camera.h"

#include <allegro5/allegro.h>

#include <algorithm>
#include <cmath>

#include "ui/Screen.h"

namespace {

constexpr double kLookAheadPerSpeed = 1.2;  // metres of look-ahead per m/s
constexpr double kMaxLookAhead = 75.0;
constexpr double kUpwardLookAhead = 0.35;   // share of the look-ahead used when heading up the screen
constexpr double kFollowRate = 6.0;         // higher = stiffer camera

}  // namespace

Camera::Camera(int screenWidth, int screenHeight, double zoom, double anchorY)
    : screenWidth_(screenWidth), screenHeight_(screenHeight), zoom_(zoom), anchorY_(anchorY) {}

void Camera::follow(const Vec2& target, double heading, double speed, double dt) {
    const double ahead = std::min(kMaxLookAhead, speed * kLookAheadPerSpeed);
    // Driving up the screen there is already plenty of track visible above the car, and a full
    // look-ahead would push the car down onto the steering wheel: use only part of it.
    double aheadY = std::sin(heading) * ahead;
    if (aheadY < 0.0) aheadY *= kUpwardLookAhead;
    const Vec2 goal{target.x + std::cos(heading) * ahead, target.y + aheadY};
    const double k = 1.0 - std::exp(-kFollowRate * dt);
    center_.x += (goal.x - center_.x) * k;
    center_.y += (goal.y - center_.y) * k;
}

void Camera::snapTo(const Vec2& target) {
    center_ = target;
}

void Camera::apply() const {
    ALLEGRO_TRANSFORM t;
    al_identity_transform(&t);
    al_translate_transform(&t, static_cast<float>(-center_.x), static_cast<float>(-center_.y));
    al_scale_transform(&t, static_cast<float>(zoom_), static_cast<float>(zoom_));
    al_translate_transform(&t, screenWidth_ * 0.5f, static_cast<float>(screenHeight_ * anchorY_));
    Screen::use(t);
}

Vec2 Camera::worldToScreen(const Vec2& world) const {
    return {(world.x - center_.x) * zoom_ + screenWidth_ * 0.5, (world.y - center_.y) * zoom_ + screenHeight_ * anchorY_};
}

void Camera::visibleArea(Vec2& topLeft, Vec2& bottomRight) const {
    const double halfW = screenWidth_ * 0.5 / zoom_;
    const double above = screenHeight_ * anchorY_ / zoom_, below = screenHeight_ * (1.0 - anchorY_) / zoom_;
    topLeft = {center_.x - halfW, center_.y - above};
    bottomRight = {center_.x + halfW, center_.y + below};
}
