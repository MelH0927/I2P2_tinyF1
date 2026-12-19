#pragma once

#include <string>

// One of the 22 drivers, loaded from data/teams.txt. Stats are 1-10.
struct Driver {
    std::string code;    // three-letter code, e.g. "NOR"
    std::string name;    // full name
    std::string teamId;  // matches Team::id
    int number = 0;      // race number, shown on the team radio card
    int consistency = 5; // NPC: how often the best action is taken
    int attack = 5;      // NPC: Boost / Overtake Mode when chasing
    int defense = 5;     // NPC: Boost when defending
};
