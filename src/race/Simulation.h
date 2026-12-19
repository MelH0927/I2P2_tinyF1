#pragma once

#include <string>

// Developer tool: runs a whole race of 22 NPC cars without a window and prints the
// results, lap times and strategy. Used to balance the speed model and NPC stats.
//   ./tinyf1 --sim [--laps N] [--seed N]
int runSimulation(const std::string& rosterPath, const std::string& trackPath, int laps, unsigned seed);
