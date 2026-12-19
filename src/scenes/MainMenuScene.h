#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Random.h"
#include "core/Scene.h"
#include "race/Camera.h"
#include "track/Track.h"
#include "ui/AboutPages.h"

class Car;
class RaceDirector;
struct GameOptions;

// The title screen. Its background is a live race of 22 NPC cars on one of the circuits,
// with the camera following one car after another.
//   UP / DOWN  choose     ENTER  select
//   START RACE -> circuit selection -> team draw -> race
//   ABOUT      -> the About pages (LEFT / RIGHT page, ESC / BACKSPACE back)
//   SETTINGS   -> the settings menu (the same one ESC opens anywhere)
//   QUIT
class MainMenuScene : public Scene {
public:
    MainMenuScene(Game& game, const GameOptions& options);
    ~MainMenuScene() override;

    void handleInput(const ALLEGRO_EVENT& event) override;
    void update(double dt) override;
    void draw() override;
    void updatePaused(double dt) override { updateBackdrop(dt); }  // the race keeps going behind the settings
    bool handleEscape() override;
    bool isMainMenu() const override { return true; }

private:
    enum class Item { Start, About, Settings, Quit };

    void select();
    void updateBackdrop(double dt);
    void pickCarToFollow(bool leader);
    void drawBackdrop();
    void drawTitle() const;
    void drawItems() const;
    void drawCaption() const;

    // The background race
    Random rng_;
    Track track_;
    bool hasTrack_ = false;
    std::vector<std::unique_ptr<Car>> cars_;
    std::unique_ptr<RaceDirector> director_;
    Camera camera_;
    const Car* followed_ = nullptr;
    double followTime_ = 0.0;  // seconds on this car

    std::vector<Item> items_;
    int selected_ = 0;
    bool aboutOpen_ = false;
    AboutPages about_;
    double clock_ = 0.0;
    double sinceMove_ = 1.0;  // seconds since the selection moved (slide-in)
};
