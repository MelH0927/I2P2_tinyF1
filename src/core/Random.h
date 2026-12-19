#pragma once

#include <random>
#include <vector>

// The one source of dice rolls in a race. The same seed replays the same race,
// which makes NPC behaviour easy to test.
class Random {
public:
    explicit Random(unsigned seed) : engine_(seed) {}

    // Uniform real number in [lo, hi).
    double uniform(double lo = 0.0, double hi = 1.0) {
        return std::uniform_real_distribution<double>(lo, hi)(engine_);
    }

    // Uniform integer in [lo, hi], both ends included.
    int range(int lo, int hi) {
        return std::uniform_int_distribution<int>(lo, hi)(engine_);
    }

    // True with probability p.
    bool chance(double p) { return uniform() < p; }

    // Returns index i with probability weights[i] / sum(weights).
    int weighted(const std::vector<double>& weights) {
        double total = 0.0;
        for (double w : weights) total += w;
        double roll = uniform(0.0, total);
        for (size_t i = 0; i < weights.size(); ++i) {
            if (roll < weights[i]) return static_cast<int>(i);
            roll -= weights[i];
        }
        return static_cast<int>(weights.size()) - 1;
    }

private:
    std::mt19937 engine_;
};
