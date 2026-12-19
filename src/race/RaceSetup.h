#pragma once

#include <memory>
#include <string>
#include <vector>

class Car;
class PlayerController;
class Random;
class Roster;
class Track;

struct RaceGrid {
    std::vector<std::unique_ptr<Car>> cars;  // in grid order, car id = grid slot
    Car* player = nullptr;
    PlayerController* playerController = nullptr;
};

// Builds the 22 cars on the starting grid of a track.
class RaceSetup {
public:
    // playerCode: driver code for the player, or empty for a random driver.
    // withPlayer = false gives a race of 22 NPCs (used by the --sim test mode).
    // autopilot = true: the player's car is driven by NPC rules (developer testing).
    static RaceGrid build(const Roster& roster, const Track& track, Random& rng, const std::string& playerCode,
                          bool withPlayer, bool autopilot = false);
};
