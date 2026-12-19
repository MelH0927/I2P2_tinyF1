#pragma once

#include <string>

struct Rgb {
    unsigned char r = 255, g = 255, b = 255;
};

// How a team handles its two drivers fighting each other (team orders).
enum class OrderPolicy {
    LeadDriver,  // the lead driver goes first; the other one gives way
    Papaya,      // McLaren's "Papaya rules": whoever is faster goes first
    Random,      // Ferrari: whoever the pit wall picks that lap
};

// One of the 11 teams, loaded from data/teams.txt. Stats are 1-10.
struct Team {
    std::string id;    // short id used in data files, e.g. "MCL"
    std::string name;  // display name, e.g. "McLaren"
    Rgb primary;
    Rgb secondary;
    int straightSpeed = 5;  // pace on straights
    int cornering = 5;      // pace in corners
    int reliability = 5;
    int pitCrew = 5;        // shorter pit stops
    OrderPolicy orders = OrderPolicy::Papaya;
    std::string leadDriver;  // LeadDriver: the code of the driver who goes first
};
