#include "car/BrakeModel.h"

#include <cmath>

#include "core/Random.h"

const char* brakeResultName(BrakeResult result) {
    switch (result) {
        case BrakeResult::Perfect: return "PERFECT";
        case BrakeResult::Good: return "GOOD";
        case BrakeResult::Early: return "EARLY";
        case BrakeResult::Late: return "LATE";
        case BrakeResult::None: break;
    }
    return "";
}

BrakeResult TimingBrake::judge(double timeToMarker) const {
    const double off = std::fabs(timeToMarker);
    if (off <= perfectWindow()) return BrakeResult::Perfect;
    if (off <= goodWindow()) return BrakeResult::Good;
    return timeToMarker > 0.0 ? BrakeResult::Early : BrakeResult::Late;
}

double TimingBrake::pressTimeFor(BrakeResult wanted, Random& rng) const {
    const double p = perfectWindow();
    const double g = goodWindow();
    switch (wanted) {
        case BrakeResult::Perfect:
            return rng.uniform(-0.8 * p, 0.8 * p);
        case BrakeResult::Good: {
            const double off = rng.uniform(p + 0.02, g - 0.01);
            return rng.chance(0.5) ? off : -off;
        }
        case BrakeResult::Early:
            return rng.uniform(g + 0.05, 0.9);
        case BrakeResult::Late:
        case BrakeResult::None:
            return rng.uniform(-missTime() + 0.02, -g - 0.02);
    }
    return 0.0;
}
