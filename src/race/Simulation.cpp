#include "race/Simulation.h"

#include <cstdio>

#include "car/Car.h"
#include "core/Random.h"
#include "data/Roster.h"
#include "race/RaceDirector.h"
#include "race/RaceSetup.h"
#include "track/Track.h"

int runSimulation(const std::string& rosterPath, const std::string& trackPath, int laps, unsigned seed) {
    std::string error;
    Roster roster;
    if (!roster.load(rosterPath, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    Track track;
    if (!track.load(trackPath, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    std::printf("%s: %.0f m, %zu corners, %zu Straight Mode zones\n", track.name().c_str(), track.length(),
                track.corners().size(), track.straightZones().size());
    if (track.pitLane().exists) {
        const PitLane& pit = track.pitLane();
        std::printf("  pit lane: entry %.0f  first box %.0f  exit %.0f  (start line at 0)\n", pit.entry, pit.firstBox,
                    pit.exit);
    }
    for (const Corner& c : track.corners()) {
        std::printf("  %-24s entry %6.0f  exit %6.0f  marker %6.0f  %3.0f km/h  turn %s\n", c.name.c_str(), c.entry,
                    c.exit, c.marker, c.speedKmh, c.turn > 0 ? "R" : "L");
    }

    Random rng(seed);
    RaceGrid grid = RaceSetup::build(roster, track, rng, "", false);
    RaceDirector director(track, grid.cars, laps, rng);

    const double dt = 1.0 / 60.0;
    const double timeLimit = 60.0 * 60.0;
    double elapsed = 0.0;
    std::vector<double> minBattery(grid.cars.size(), 100.0);
    std::vector<double> maxStress(grid.cars.size(), 0.0);
    std::vector<std::string> stopLaps(grid.cars.size());  // the lap of each stop, e.g. "L2"
    std::vector<bool> wasStopped(grid.cars.size(), false);
    std::vector<bool> wasQueued(grid.cars.size(), false);
    int doubleStacks = 0, spins = 0, lockUps = 0;
    std::vector<bool> wasSpinning(grid.cars.size(), false), wasLocked(grid.cars.size(), false);
    while (!director.allFinished() && elapsed < timeLimit) {
        director.update(dt, rng);
        elapsed += dt;
        for (auto& car : grid.cars) {
            minBattery[car->id()] = std::min(minBattery[car->id()], car->powerUnit().battery());
            maxStress[car->id()] = std::max(maxStress[car->id()], car->powerUnit().stress());
            const bool stopped = car->pitPhase() == PitPhase::Stopped;
            if (stopped && !wasStopped[car->id()]) {
                stopLaps[car->id()] += (stopLaps[car->id()].empty() ? "L" : ",L") + std::to_string(car->lapsCompleted() + 1);
            }
            wasStopped[car->id()] = stopped;
            if (car->waitingForBox() && !wasQueued[car->id()]) {
                ++doubleStacks;
                stopLaps[car->id()] += "(stack)";
            }
            wasQueued[car->id()] = car->waitingForBox();
            if (car->spinning() && !wasSpinning[car->id()]) ++spins;
            if (car->lockedUp() && !wasLocked[car->id()]) ++lockUps;
            wasSpinning[car->id()] = car->spinning();
            wasLocked[car->id()] = car->lockedUp();
        }
    }

    std::printf("\nRace: %d laps, seed %u\n", laps, seed);
    std::printf("Pos  Car  Team            Grid  Time/Gap    Best lap  Stops  Compounds  MinBatt  MaxStress  StopLaps\n");
    for (const Car* car : director.order()) {
        char gap[32];
        const int behind = director.lapsBehindLeader(*car);
        if (car->disqualified()) std::snprintf(gap, sizeof gap, "  DSQ");
        else if (car->retired()) std::snprintf(gap, sizeof gap, "  DNF L%d %s", car->lapsCompleted() + 1,
                                               car->retireCause() == RetireCause::Collision ? "crash" : "PU");
        else if (director.positionOf(*car) == 1) std::snprintf(gap, sizeof gap, "%9.3f", car->finishTime());
        else if (behind > 0) std::snprintf(gap, sizeof gap, "  +%d lap%s", behind, behind > 1 ? "s" : "");
        else std::snprintf(gap, sizeof gap, "%+9.3f", director.gapToLeader(*car));
        std::printf("P%-3d %-4s %-15s %4d  %-14s  %8.3f  %5d  %9d  %6.0f%%  %9.0f  %s\n", director.positionOf(*car),
                    car->driver().code.c_str(), car->team().name.c_str(), car->id() + 1, gap, car->bestLap(),
                    car->pitStops(), car->compoundsUsed(), minBattery[car->id()], maxStress[car->id()],
                    stopLaps[car->id()].c_str());
    }
    const DuelSystem& duels = director.duels();
    std::printf("Duels: %d started, %d passes (%d on straights), %d contacts\n", duels.started(), duels.passes(),
                duels.straightPasses(), duels.contacts());
    std::printf("Spins: %d, lock-ups: %d, passes after a mistake: %d, double stacks: %d\n", spins, lockUps,
                duels.mistakePasses(), doubleStacks);
    int damaged = 0;
    for (const auto& car : grid.cars) damaged += car->damage() != Damage::None ? 1 : 0;
    std::printf("Cars carrying damage at the end: %d\n", damaged);
    if (!director.allFinished()) std::printf("(time limit reached before every car finished)\n");
    return 0;
}
