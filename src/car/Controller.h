#pragma once

class Car;
struct RaceContext;

// Decides what a car does every tick by calling its action functions
// (pressBrake, pressBoost, ...). The player's car and the 21 NPC cars are the same
// Car class; only their Controller differs.
class Controller {
public:
    virtual ~Controller() = default;

    virtual void think(Car& car, const RaceContext& ctx, double dt) = 0;
    virtual bool isHuman() const { return false; }
};
