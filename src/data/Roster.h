#pragma once

#include <string>
#include <vector>

#include "data/Driver.h"
#include "data/Team.h"

// All teams and drivers of the season, loaded from one data file.
// Adding or changing a team only means editing that file.
class Roster {
public:
    bool load(const std::string& path, std::string& error);

    const std::vector<Team>& teams() const { return teams_; }
    const std::vector<Driver>& drivers() const { return drivers_; }

    int teamIndex(const std::string& teamId) const;  // -1 if unknown
    const Driver* findDriver(const std::string& code) const;

private:
    std::vector<Team> teams_;
    std::vector<Driver> drivers_;
};
