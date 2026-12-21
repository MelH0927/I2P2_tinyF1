#pragma once

#include <memory>
#include <string>
#include <vector>

#include "audio/EngineSound.h"
#include "core/Scene.h"
#include "race/Camera.h"
#include "race/HUD.h"
#include "race/RaceDirector.h"
#include "race/RadioSystem.h"
#include "race/TeamOrders.h"
#include "track/Track.h"

class Car;
class PlayerController;
struct GameOptions;

// The race: owns the track, the 22 cars, the race director, HUD and radio.
class RaceScene : public Scene {
public:
    // Loads the circuit and builds the grid. Check ok() afterwards.
    RaceScene(Game& game, const GameOptions& options);
    ~RaceScene() override;

    bool ok() const { return ok_; }
    const std::string& error() const { return error_; }

    void handleInput(const ALLEGRO_EVENT& event) override;
    void update(double dt) override;
    void draw() override;
    // ESC: the race stands still under the pause menu (Game's EscMenu).
    void updatePaused(double dt) override;
    bool isRace() const override { return true; }
    void restart() override;  // the same circuit, laps and driver, from the grid

private:
    void sendRadioSound(double dt);
    void updateEngineSound(double dt);  // your engine and the cars around you
    EngineState engineState(const Car& car, double accel) const;
    void showResults();  // runs the rest of the race at once, then the ending screens
    void drawFinishOverlay() const;

    bool ok_ = false;
    std::string error_;

    Track track_;
    std::vector<std::unique_ptr<Car>> cars_;
    Car* player_ = nullptr;
    PlayerController* playerController_ = nullptr;
    std::unique_ptr<RaceDirector> director_;
    std::unique_ptr<HUD> hud_;
    RadioSystem radio_;
    TeamOrders orders_;
    Camera camera_;
    EngineSound engine_;
    std::vector<double> lastSpeed_;   // by car id: for the acceleration (on or off the throttle)
    std::vector<double> accel_;       // m/s per second, smoothed
    std::vector<double> lastDist_;    // by car id: metres from your car (for the Doppler effect)
    std::vector<double> closing_;     // m/s, smoothed: + = moving away from you

    std::string playerCode_;     // for a restart
    bool paused_ = false;        // the ESC menu is open
    bool skipRace_ = false;      // developer option --skip-race
    int finishFrom_ = 0;         // demo options --podium / --no-podium: the player finishes in
    int finishTo_ = 0;           // these places (0 = off)
    int laps_ = 0;
    double sinceEnd_ = 0.0;      // seconds since the player finished or stopped
    bool resultsShown_ = false;
    double clock_ = 0.0;  // real time since the scene started (for blinking)
};
