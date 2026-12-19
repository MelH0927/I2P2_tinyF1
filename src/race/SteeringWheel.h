#pragma once

class Car;
class RaceDirector;
class Track;

// The steering wheel at the bottom of the screen. Everything the player needs while
// driving is here, so the eyes only move between the track and the wheel:
//   - LED strip across the top: battery level
//   - screen: brake-timing lane, position, speed, lap and lap times, gaps, tyres, battery
//   - buttons on the wheel face: E energy, Q boost (left); W Straight Mode, P box (right)
//   - warning lamps: PU stress and damage
// The grips and the yoke turn with the corners; the hub (screen and buttons) stays level
// so it is always easy to read.
class SteeringWheel {
public:
    SteeringWheel(int screenWidth, int screenHeight);

    void update(double dt, const Car& player, const Track& track);
    void draw(const Car& player, const RaceDirector& director, const Track& track, double clock) const;

    float top() const { return pivotY_ - 152.0f; }  // other HUD parts stay above this
    float angle() const { return angle_; }          // radians, + = turning right
    // Room the HUD needs right above the wheel (the pit tyre picker): the brake result moves up by this.
    void setResultLift(float pixels) { resultLift_ = pixels; }

private:
    void drawRim(const Car& player) const;  // turns with the steering
    void drawHub() const;                   // stays level
    void drawBatteryLeds(const Car& player, double clock) const;
    void drawBrakeLane(const Car& player) const;
    void drawRaceNumbers(const Car& player, const RaceDirector& director) const;
    void drawBottomRow(const Car& player, const RaceDirector& director) const;
    void drawButtons(const Car& player, const Track& track, double clock) const;
    void drawLamps(const Car& player, double clock) const;
    void drawBrakeResult(const Car& player) const;

    float cx_, pivotY_;         // the wheel turns around this point
    float bodyTop_, bodyBottom_;  // the level hub
    float angle_ = 0.0f;
    float resultLift_ = 0.0f;
    double time_ = 0.0;
    float screenL_, screenR_, screenT_, screenB_;
    float leftButtonsX_, rightButtonsX_;
};
