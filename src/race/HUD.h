#pragma once

#include <memory>
#include <vector>

#include "car/TyreSet.h"
#include "race/DuelSystem.h"
#include "race/SteeringWheel.h"
#include "track/Track.h"

class Camera;
class Car;
class RaceDirector;
class RadioSystem;
class TeamOrders;

// Everything drawn on top of the race in screen pixels: the steering wheel (driving
// information), timing tower, mini-map, radio messages and the start lights.
class HUD {
public:
    HUD(const Track& track, int screenWidth, int screenHeight);

    void update(double dt, const Car& player);  // animations (the steering wheel turning)
    void draw(const Car& player, const std::vector<std::unique_ptr<Car>>& cars, const RaceDirector& director,
              const RadioSystem& radio, const TeamOrders& orders, const Camera& camera, double clock) const;

private:
    void drawCarLabels(const Car& player, const std::vector<std::unique_ptr<Car>>& cars,
                       const Camera& camera) const;
    void drawTimingTower(const Car& player, const RaceDirector& director) const;
    void drawMiniMap(const Car& player, const std::vector<std::unique_ptr<Car>>& cars) const;
    float drawTrust(const TeamOrders& orders) const;  // returns the bottom edge
    void drawRadio(const RadioSystem& radio, const TeamOrders& orders, const Car& player, float top) const;
    void drawPitPanel(const Car& player) const;
    bool pitPickerOpen(const Car& player) const;   // the full tyre picker, not the folded pill
    float pitPanelHeight(const Car& player) const; // 0 when nothing is shown
    void drawStartLights(const RaceDirector& director) const;
    void drawDuel(const Car& player, const RaceDirector& director) const;
    Vec2 toMiniMap(const Vec2& world) const;

    const Track& track_;
    int width_, height_;
    SteeringWheel wheel_;
    double sinceRelease_ = 0.0;  // seconds since the player's car left its pit box
    double pickerIdle_ = 0.0;    // seconds since the box call or the last tyre change
    bool wasChoosing_ = false;
    Compound lastPitTyre_ = Compound::Medium;

    // mini-map
    float miniX_, miniY_, miniW_, miniH_;
    double miniScale_ = 1.0;
    Vec2 miniOrigin_;
    std::vector<float> miniVerts_;
};
