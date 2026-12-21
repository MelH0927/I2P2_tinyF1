#include "core/Settings.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "data/DataFile.h"

void Settings::load(const std::string& path) {
    std::vector<DataLine> lines;
    std::string error;
    if (!readDataFile(path, lines, error)) return;  // first run: no file yet
    for (const DataLine& line : lines) {
        if (!line.tokens.empty() && line.tokens[0] == "recent_teams") {
            recentTeams.assign(line.tokens.begin() + 1, line.tokens.end());
            continue;
        }
        int value = 0;
        if (line.tokens.size() < 2 || !parseInt(line.tokens[1], value)) continue;
        value = std::clamp(value, 0, kMaxLevel);
        if (line.tokens[0] == "music") music = value;
        else if (line.tokens[0] == "sound") sound = value;
    }
}

bool Settings::save(const std::string& path) const {
    std::FILE* f = std::fopen(path.c_str(), "w");
    if (f == nullptr) return false;
    std::fprintf(f, "# Tiny F1 26 settings (written by the game; 0..10)\nmusic %d\nsound %d\n", music, sound);
    if (!recentTeams.empty()) {
        std::fprintf(f, "# the last team draws (the next draw skips them)\nrecent_teams");
        for (const std::string& id : recentTeams) std::fprintf(f, " %s", id.c_str());
        std::fprintf(f, "\n");
    }
    return std::fclose(f) == 0;
}

void Settings::rememberTeam(const std::string& id) {
    recentTeams.erase(std::remove(recentTeams.begin(), recentTeams.end(), id), recentTeams.end());
    recentTeams.push_back(id);
    while (static_cast<int>(recentTeams.size()) > kRecentTeams) recentTeams.erase(recentTeams.begin());
}

float Settings::gain(int level) {
    const float x = static_cast<float>(std::clamp(level, 0, kMaxLevel)) / kMaxLevel;
    return x * x;
}
