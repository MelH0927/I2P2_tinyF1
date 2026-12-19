#include "data/Roster.h"

#include <cstdlib>

#include "data/DataFile.h"

namespace {

bool parseStat(const std::string& token, int& out) {
    return parseInt(token, out) && out >= 1 && out <= 10;
}

bool parseColor(const std::vector<std::string>& t, size_t first, Rgb& out) {
    int c[3];
    for (int i = 0; i < 3; ++i) {
        if (!parseInt(t[first + i], c[i]) || c[i] < 0 || c[i] > 255) return false;
    }
    out.r = static_cast<unsigned char>(c[0]);
    out.g = static_cast<unsigned char>(c[1]);
    out.b = static_cast<unsigned char>(c[2]);
    return true;
}

}  // namespace

bool Roster::load(const std::string& path, std::string& error) {
    std::vector<DataLine> lines;
    if (!readDataFile(path, lines, error)) return false;

    teams_.clear();
    drivers_.clear();

    for (const DataLine& line : lines) {
        const auto& t = line.tokens;
        if (t[0] == "team") {
            Team team;
            if (t.size() != 13 || !parseColor(t, 3, team.primary) || !parseColor(t, 6, team.secondary) ||
                !parseStat(t[9], team.straightSpeed) || !parseStat(t[10], team.cornering) ||
                !parseStat(t[11], team.reliability) || !parseStat(t[12], team.pitCrew)) {
                error = lineError(path, line,
                                  "expected: team <id> <name> <r g b> <r g b> <straight> <cornering> "
                                  "<reliability> <pit crew> (stats 1-10)");
                return false;
            }
            team.id = t[1];
            team.name = displayName(t[2]);
            teams_.push_back(team);
        } else if (t[0] == "driver") {
            Driver driver;
            bool ok = t.size() == 8 && parseStat(t[4], driver.consistency) && parseStat(t[5], driver.attack) &&
                      parseStat(t[6], driver.defense);
            if (ok) {
                driver.number = std::atoi(t[7].c_str());
                ok = driver.number >= 1 && driver.number <= 99;
            }
            if (!ok) {
                error = lineError(path, line,
                                  "expected: driver <team id> <code> <name> <consistency> <attack> <defense> "
                                  "<number 1-99>");
                return false;
            }
            driver.teamId = t[1];
            driver.code = t[2];
            driver.name = displayName(t[3]);
            if (teamIndex(driver.teamId) < 0) {
                error = lineError(path, line, "unknown team id '" + driver.teamId + "'");
                return false;
            }
            drivers_.push_back(driver);
        } else if (t[0] == "orders") {
            // orders <team id> lead <driver code> | papaya | random
            const int index = t.size() >= 3 ? teamIndex(t[1]) : -1;
            const bool lead = t.size() == 4 && t[2] == "lead";
            const bool other = t.size() == 3 && (t[2] == "papaya" || t[2] == "random");
            if (index < 0 || (!lead && !other)) {
                error = lineError(path, line, "expected: orders <team id> lead <driver code> | papaya | random");
                return false;
            }
            Team& team = teams_[index];
            team.orders = lead ? OrderPolicy::LeadDriver : t[2] == "papaya" ? OrderPolicy::Papaya : OrderPolicy::Random;
            if (lead) team.leadDriver = t[3];
        } else {
            error = lineError(path, line, "unknown keyword '" + t[0] + "'");
            return false;
        }
    }

    if (drivers_.empty()) {
        error = path + ": no drivers";
        return false;
    }
    for (const Team& team : teams_) {
        const Driver* lead = team.orders == OrderPolicy::LeadDriver ? findDriver(team.leadDriver) : nullptr;
        if (team.orders == OrderPolicy::LeadDriver && (lead == nullptr || lead->teamId != team.id)) {
            error = path + ": the lead driver of " + team.id + " ('" + team.leadDriver + "') does not drive for it";
            return false;
        }
    }
    return true;
}

int Roster::teamIndex(const std::string& teamId) const {
    for (size_t i = 0; i < teams_.size(); ++i) {
        if (teams_[i].id == teamId) return static_cast<int>(i);
    }
    return -1;
}

const Driver* Roster::findDriver(const std::string& code) const {
    for (const Driver& d : drivers_) {
        if (d.code == code) return &d;
    }
    return nullptr;
}
