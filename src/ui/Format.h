#pragma once

#include <cctype>
#include <cstdio>
#include <string>

// Small helpers for numbers shown on the HUD.
namespace fmt {

// 83.456 -> "1:23.456"; negative -> "-:--.---"
inline std::string lapTime(double seconds) {
    if (seconds < 0.0) return "-:--.---";
    const int minutes = static_cast<int>(seconds / 60.0);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%06.3f", minutes, seconds - minutes * 60.0);
    return buf;
}

// 1.234 -> "+1.2"
inline std::string gap(double seconds) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "+%.1f", seconds);
    return buf;
}

inline std::string format(const char* pattern, double value) {
    char buf[64];
    std::snprintf(buf, sizeof buf, pattern, value);
    return buf;
}

inline std::string upper(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

}  // namespace fmt
