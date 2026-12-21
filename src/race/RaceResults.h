#pragma once

#include <string>
#include <vector>

#include "data/Team.h"

class Car;
class RaceDirector;

// One line of the final classification.
struct ResultRow {
    int position = 0;      // 1-based
    int grid = 0;          // starting position, 1-based
    std::string code, name, teamId, teamName;
    int number = 0;
    Rgb color;             // the team's most vivid colour
    std::string status;    // race time (winner), gap, "+1 lap", "DNF", "DSQ"
    std::string detail;    // why a car is out: "Power unit, L4"
    double bestLap = -1.0; // -1 if no lap was completed
    int stops = 0;
    int points = 0;        // championship points: 25-18-15-12-10-8-6-4-2-1 for the top 10
    bool player = false;
    bool out = false;      // DNF or DSQ
};

// The race once every car has taken the flag or retired: what the ending screens show.
struct RaceResults {
    enum class Outcome { Podium, Finish, Dnf, Dsq };

    std::string trackName;
    int laps = 0;
    std::vector<ResultRow> rows;  // P1 first
    int playerRow = -1;
    int fastestRow = -1;          // the overall fastest lap
    int playerLapRank = 0;        // where the player's best lap ranks (1 = fastest), 0 if none
    Outcome outcome = Outcome::Finish;
    std::string outReason;        // DNF / DSQ: what happened

    const ResultRow& player() const { return rows[playerRow]; }

    // Points for a classified finish (0 outside the top 10).
    static int pointsFor(int position);

    static RaceResults build(const RaceDirector& director, const Car& player, const std::string& trackName);
};

// The team's colour for highlights: the primary, or the secondary when the primary is grey or
// white (Haas: white primary, red secondary).
const Rgb& accentColor(const Team& team);
