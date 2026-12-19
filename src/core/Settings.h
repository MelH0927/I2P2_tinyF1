#pragma once

#include <string>

// What the player sets in the Settings menu (ESC). Kept in data/settings.txt between games:
//   music 8
//   sound 10
struct Settings {
    static constexpr int kMaxLevel = 10;
    static constexpr const char* kPath = "data/settings.txt";

    int music = kMaxLevel;  // 0..10: the music
    int sound = kMaxLevel;  // 0..10: sound effects (radio beep and voice, engines)

    // A missing or broken file keeps the defaults.
    void load(const std::string& path = kPath);
    bool save(const std::string& path = kPath) const;

    // Loudness for a level: 10 = the game's normal mix, 0 = silent. Squared, so the steps
    // sound even to the ear (half the level is about a quarter of the power).
    static float gain(int level);
};
