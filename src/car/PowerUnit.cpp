#include "car/PowerUnit.h"

#include <algorithm>

namespace {

// Battery change in % per second (see the proposal's "Race systems and gauges")
constexpr double kHarvestRate = 2.0;
constexpr double kBalancedRate = -0.5;
constexpr double kDeployRate = -2.0;
constexpr double kBoostRate = -6.0;
constexpr double kBrakingRate = 4.0;

// Speed factor of each state
constexpr double kHarvestFactor = 0.97;
constexpr double kBalancedFactor = 1.00;
constexpr double kDeployFactor = 1.03;
constexpr double kBoostFactor = 1.08;
constexpr double kPowerCutFactor = 0.90;

// Power unit stress in points per second
constexpr double kBoostStress = 5.0;      // one 3 s Boost = +15
constexpr double kDeployStress = 0.1;     // a whole lap in Deploy = about +9
constexpr double kBalancedStress = -0.8;
constexpr double kHarvestStress = -1.5;

// Failure chance per lap: kBaseFailure x (11 - Reliability), plus a stress part that grows
// with the square of the stress above 50 (Reliability 4 at 100% stress: about 1 lap in 7).
constexpr double kBaseFailure = 0.001;
constexpr double kStressFailure = 0.12;
constexpr double kStressFree = PowerUnit::kStressCaution;

}  // namespace

const char* energyModeName(EnergyMode mode) {
    switch (mode) {
        case EnergyMode::Harvest: return "HARVEST";
        case EnergyMode::Balanced: return "BALANCED";
        case EnergyMode::Deploy: return "DEPLOY";
    }
    return "";
}

void PowerUnit::update(double dt, bool braking) {
    double rate = 0.0;
    double stressRate = 0.0;
    if (powerCut_) {
        rate = kHarvestRate;
        stressRate = kHarvestStress;
    } else if (boosting()) {
        rate = kBoostRate;
        stressRate = kBoostStress;
    } else {
        switch (mode_) {
            case EnergyMode::Harvest: rate = kHarvestRate; stressRate = kHarvestStress; break;
            case EnergyMode::Balanced: rate = kBalancedRate; stressRate = kBalancedStress; break;
            case EnergyMode::Deploy: rate = kDeployRate; stressRate = kDeployStress; break;
        }
    }
    if (braking) rate += kBrakingRate;

    battery_ = std::clamp(battery_ + rate * dt, 0.0, 100.0);
    stress_ = std::clamp(stress_ + stressRate * dt, 0.0, 100.0);
    if (boostLeft_ > 0.0) boostLeft_ = std::max(0.0, boostLeft_ - dt);

    if (battery_ <= 0.0 && !powerCut_) {
        // Electric power is cut: the car is forced into Harvest until it recovers.
        powerCut_ = true;
        boostLeft_ = 0.0;
        mode_ = EnergyMode::Harvest;
    } else if (powerCut_ && battery_ >= kPowerCutRecovery) {
        powerCut_ = false;
    }
}

double PowerUnit::speedFactor() const {
    if (powerCut_) return kPowerCutFactor;
    if (boosting()) return kBoostFactor;
    switch (mode_) {
        case EnergyMode::Harvest: return kHarvestFactor;
        case EnergyMode::Balanced: return kBalancedFactor;
        case EnergyMode::Deploy: return kDeployFactor;
    }
    return 1.0;
}

double PowerUnit::accelFactor() const {
    // Each 1% of extra top speed gives 4% more acceleration (Boost: +32%, power cut: -40%).
    return 1.0 + 4.0 * (speedFactor() - 1.0);
}

void PowerUnit::cycleMode() {
    if (powerCut_) return;
    switch (mode_) {
        case EnergyMode::Harvest: mode_ = EnergyMode::Balanced; break;
        case EnergyMode::Balanced: mode_ = EnergyMode::Deploy; break;
        case EnergyMode::Deploy: mode_ = EnergyMode::Harvest; break;
    }
}

void PowerUnit::setMode(EnergyMode mode) {
    if (!powerCut_) mode_ = mode;
}

bool PowerUnit::startBoost() {
    if (powerCut_ || boosting() || battery_ <= 1.0) return false;
    boostLeft_ = kBoostDuration;
    return true;
}

double PowerUnit::failureChancePerLap(int reliability) const {
    const double weakness = 11.0 - std::clamp(reliability, 1, 10);  // 1 (best) .. 10 (worst)
    const double over = std::max(0.0, stress_ - kStressFree) / (100.0 - kStressFree);
    return kBaseFailure * weakness + kStressFailure * over * over * weakness / 6.0;
}

void PowerUnit::addCharge(double percent) {
    battery_ = std::clamp(battery_ + percent, 0.0, 100.0);
}
