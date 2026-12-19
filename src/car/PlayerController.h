#pragma once

#include <vector>

#include "car/Controller.h"

// Turns key presses into car actions. Every control is a single press.
class PlayerController : public Controller {
public:
    // Called by RaceScene for every ALLEGRO_EVENT_KEY_DOWN while racing.
    void onKeyDown(int keycode);

    void think(Car& car, const RaceContext& ctx, double dt) override;
    bool isHuman() const override { return true; }

private:
    std::vector<int> pressed_;  // keys pressed since the last tick
};
