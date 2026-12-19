#pragma once

class Track;
class RaceDirector;
class Random;

// Demo mode: a 2-lap race (short enough for the class demo) in which the NPC cars retire
// more often, so a DNF is likely to be seen. The player's own car is unaffected.
constexpr int kDemoLaps = 2;
constexpr double kDemoFailureFactor = 10.0;     // NPC power-unit failure chance x this
constexpr double kDemoRetireAfterHeavy = 0.70;  // NPC out after heavy contact damage (normally 10%)

inline bool isDemoRace(int totalLaps) { return totalLaps == kDemoLaps; }

// What a car and its Controller may look at during one tick of the race.
struct RaceContext {
    const Track& track;
    const RaceDirector& director;
    Random& rng;
    double raceTime;
    int totalLaps;

    bool demo() const { return isDemoRace(totalLaps); }
};
