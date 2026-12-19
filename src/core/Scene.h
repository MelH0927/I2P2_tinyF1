#pragma once

#include <allegro5/allegro.h>

class Game;

// One screen of the game (menu, team draw, race, ...).
// Game talks to the current scene through these functions. ESC is Game's: it opens the
// settings / pause menu (EscMenu) over the scene, and the scene stands still until it closes.
class Scene {
public:
    explicit Scene(Game& game) : game_(game) {}
    virtual ~Scene() = default;

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    virtual void handleInput(const ALLEGRO_EVENT& event) = 0;
    virtual void update(double dt) = 0;
    virtual void draw() = 0;

    // Called instead of update() while the ESC menu is open (the scene stands still).
    virtual void updatePaused(double dt) { (void)dt; }
    // ESC pressed: true if the scene used it itself (e.g. to close a page of its own);
    // otherwise Game opens the ESC menu.
    virtual bool handleEscape() { return false; }

    // For the ESC menu
    virtual bool isRace() const { return false; }      // pause menu, with "Restart race"
    virtual bool isMainMenu() const { return false; }  // no "Main menu" item
    virtual void restart() {}                          // "Restart race"

protected:
    Game& game_;
};
