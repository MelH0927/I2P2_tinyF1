#include "race/RaceResults.h"

#include <algorithm>
#include <cstdio>

#include "car/Car.h"
#include "race/RaceDirector.h"
#include "ui/Format.h"

namespace {

std::string outDetail(const Car& car) {
    if (car.disqualified()) return "One tyre compound";
    const char* cause = car.retireCause() == RetireCause::Collision ? "Crash damage" : "Power unit";
    return std::string(cause) + ", L" + std::to_string(car.lapsCompleted() + 1);
}

}  // namespace

const Rgb& accentColor(const Team& team) {
    const auto vivid = [](const Rgb& c) { return std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}); };
    const bool primaryIsGrey = vivid(team.primary) < 60;
    return primaryIsGrey && vivid(team.secondary) > vivid(team.primary) + 60 ? team.secondary : team.primary;
}

int RaceResults::pointsFor(int position) {
    static constexpr int kPoints[] = {25, 18, 15, 12, 10, 8, 6, 4, 2, 1};
    return position >= 1 && position <= 10 ? kPoints[position - 1] : 0;
}

RaceResults RaceResults::build(const RaceDirector& director, const Car& player, const std::string& trackName) {
    RaceResults r;
    r.trackName = trackName;
    r.laps = director.totalLaps();

    for (const Car* car : director.order()) {
        ResultRow row;
        row.position = director.positionOf(*car);
        row.grid = car->id() + 1;
        row.code = car->driver().code;
        row.name = car->driver().name;
        row.number = car->driver().number;
        row.teamId = car->team().id;
        row.teamName = car->team().name;
        row.color = accentColor(car->team());
        row.bestLap = car->bestLap();
        row.stops = car->pitStops();
        row.player = car == &player;
        row.out = car->outOfRace();
        row.points = row.out ? 0 : pointsFor(row.position);

        const int behind = director.lapsBehindLeader(*car);
        if (car->disqualified()) {
            row.status = "DSQ";
            row.detail = outDetail(*car);
        } else if (car->retired()) {
            row.status = "DNF";
            row.detail = outDetail(*car);
        } else if (row.position == 1) {
            row.status = fmt::lapTime(car->finishTime());
        } else if (behind > 0) {
            row.status = "+" + std::to_string(behind) + (behind > 1 ? " laps" : " lap");
        } else {
            row.status = fmt::format("+%.3f", director.gapToLeader(*car));
        }
        if (row.player) r.playerRow = static_cast<int>(r.rows.size());
        r.rows.push_back(row);
    }

    // Fastest lap, and where the player's best lap ranks.
    std::vector<double> laps;
    for (size_t i = 0; i < r.rows.size(); ++i) {
        const double lap = r.rows[i].bestLap;
        if (lap <= 0.0) continue;
        laps.push_back(lap);
        if (r.fastestRow < 0 || lap < r.rows[r.fastestRow].bestLap) r.fastestRow = static_cast<int>(i);
    }
    std::sort(laps.begin(), laps.end());
    if (player.bestLap() > 0.0) {
        r.playerLapRank = static_cast<int>(std::lower_bound(laps.begin(), laps.end(), player.bestLap()) - laps.begin()) + 1;
    }

    if (player.disqualified()) {
        r.outcome = Outcome::Dsq;
        r.outReason = "Only one tyre compound used: two are mandatory";
    } else if (player.retired()) {
        r.outcome = Outcome::Dnf;
        r.outReason = (player.retireCause() == RetireCause::Collision ? "Crash damage on lap " : "Power unit failure on lap ") +
                      std::to_string(player.lapsCompleted() + 1);
    } else {
        r.outcome = director.positionOf(player) <= 3 ? Outcome::Podium : Outcome::Finish;
    }
    return r;
}
