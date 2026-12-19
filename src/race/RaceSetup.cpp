#include "race/RaceSetup.h"

#include <algorithm>

#include "car/Car.h"
#include "car/NPCController.h"
#include "car/PlayerController.h"
#include "core/Random.h"
#include "data/Roster.h"
#include "track/Track.h"

namespace {

// Grid order: the codes listed in the track file first, then everyone else by team pace.
std::vector<const Driver*> gridOrder(const Roster& roster, const Track& track) {
    std::vector<const Driver*> order;
    for (const std::string& code : track.grid()) {
        const Driver* d = roster.findDriver(code);
        if (d != nullptr && std::find(order.begin(), order.end(), d) == order.end()) order.push_back(d);
    }
    std::vector<const Driver*> rest;
    for (const Driver& d : roster.drivers()) {
        if (std::find(order.begin(), order.end(), &d) == order.end()) rest.push_back(&d);
    }
    auto pace = [&](const Driver* d) {
        const Team& t = roster.teams()[roster.teamIndex(d->teamId)];
        return t.straightSpeed + t.cornering;
    };
    std::stable_sort(rest.begin(), rest.end(), [&](const Driver* a, const Driver* b) { return pace(a) > pace(b); });
    order.insert(order.end(), rest.begin(), rest.end());
    return order;
}

Compound randomStartingTyre(Random& rng) {
    static const Compound options[] = {Compound::Soft, Compound::Medium, Compound::Hard};
    return options[rng.weighted({0.35, 0.50, 0.15})];
}

}  // namespace

RaceGrid RaceSetup::build(const Roster& roster, const Track& track, Random& rng, const std::string& playerCode,
                          bool withPlayer, bool autopilot) {
    const std::vector<const Driver*> order = gridOrder(roster, track);

    const Driver* playerDriver = nullptr;
    if (withPlayer) {
        playerDriver = roster.findDriver(playerCode);
        if (playerDriver == nullptr) {
            // Phase 1 stand-in for the team draw: a random team, then one of its drivers.
            const Team& team = roster.teams()[rng.range(0, static_cast<int>(roster.teams().size()) - 1)];
            std::vector<const Driver*> candidates;
            for (const Driver& d : roster.drivers()) {
                if (d.teamId == team.id) candidates.push_back(&d);
            }
            playerDriver = candidates.empty() ? order.front()
                                              : candidates[rng.range(0, static_cast<int>(candidates.size()) - 1)];
        }
    }

    RaceGrid grid;
    for (size_t slot = 0; slot < order.size(); ++slot) {
        const Driver& driver = *order[slot];
        const int teamIndex = roster.teamIndex(driver.teamId);
        const Team& team = roster.teams()[teamIndex];
        const bool isPlayer = &driver == playerDriver;

        std::unique_ptr<Controller> controller;
        PlayerController* human = nullptr;
        if (isPlayer && !autopilot) {
            auto pc = std::make_unique<PlayerController>();
            human = pc.get();
            controller = std::move(pc);
        } else {
            controller = std::make_unique<NPCController>();
        }

        const Compound tyre = isPlayer ? Compound::Medium : randomStartingTyre(rng);
        auto car = std::make_unique<Car>(static_cast<int>(slot), driver, team, teamIndex, track, std::move(controller),
                                         std::make_unique<TimingBrake>(), tyre);
        double distance = 0.0, lateral = 0.0;
        track.gridSlot(static_cast<int>(slot), distance, lateral);
        car->placeOnGrid(distance, lateral);

        if (isPlayer) {
            grid.player = car.get();
            grid.playerController = human;
        }
        grid.cars.push_back(std::move(car));
    }
    return grid;
}
