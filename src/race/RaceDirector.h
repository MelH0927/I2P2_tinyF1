#pragma once

#include <memory>
#include <vector>

#include "race/DuelSystem.h"

class Car;
class Random;
class Track;

// Runs the race: start lights, updating every car, laps, positions, gaps and the flag.
// Cars cannot drive through each other: a car closes up behind the car ahead and gets past
// only by winning a duel (DuelSystem). Lapped cars move over to let the faster car by.
// Classification: running and finished cars, then DNFs, then DSQs.
class RaceDirector {
public:
    enum class Phase { StartLights, Racing };

    static constexpr int kLights = 5;

    RaceDirector(const Track& track, std::vector<std::unique_ptr<Car>>& cars, int totalLaps, Random& rng);

    void update(double dt, Random& rng);

    Phase phase() const { return phase_; }
    int lightsOn() const;            // 0..5 red lights during the start sequence
    double raceTime() const { return raceTime_; }
    int totalLaps() const { return totalLaps_; }
    bool chequeredFlag() const { return chequered_; }
    bool allFinished() const;       // every car has taken the flag or retired

    // Running order, P1 first.
    const std::vector<Car*>& order() const { return order_; }
    int positionOf(const Car& car) const;   // 1-based
    const Car* leader() const { return order_.empty() ? nullptr : order_.front(); }

    // Time gaps in seconds, measured where the cars actually are on track. -1 if there is none.
    double gapAhead(const Car& car) const;
    double gapBehind(const Car& car) const;
    double gapToLeader(const Car& car) const;
    int lapsBehindLeader(const Car& car) const;

    const DuelSystem& duels() const { return duels_; }
    DuelSystem& duels() { return duels_; }

private:
    void checkLaps();
    void findCarsAhead(bool afterMove);
    void recordPassTimes();
    void updateOrder();
    double timeAtDistance(const Car& car, double totalDistance) const;  // when `car` passed that point

    const Track& track_;
    std::vector<std::unique_ptr<Car>>& cars_;
    int totalLaps_;

    Phase phase_ = Phase::StartLights;
    double lightsTimer_ = 0.0;
    double lightsOutAt_ = 0.0;
    double raceTime_ = 0.0;
    bool chequered_ = false;
    int finishedCount_ = 0;

    DuelSystem duels_;
    std::vector<Car*> order_;
    std::vector<int> positionById_;
    std::vector<int> lapsSeen_;

    // For gaps: the race time at which each car passed every kBucket metres.
    std::vector<std::vector<float>> passTimes_;
    std::vector<int> lastBucket_;
};
