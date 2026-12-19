#include "car/TyreSet.h"

#include <algorithm>

namespace {

constexpr double kLockUpWear = 0.01;
constexpr double kGripLossAtFullWear = 0.15;

double baseWearPerLap(Compound c) {
    switch (c) {
        case Compound::Soft: return 0.12;
        case Compound::Medium: return 0.08;
        case Compound::Hard: return 0.05;
    }
    return 0.08;
}

double baseGrip(Compound c) {
    switch (c) {
        case Compound::Soft: return 1.02;
        case Compound::Medium: return 1.00;
        case Compound::Hard: return 0.98;
    }
    return 1.0;
}

}  // namespace

const char* compoundName(Compound compound) {
    switch (compound) {
        case Compound::Soft: return "SOFT";
        case Compound::Medium: return "MEDIUM";
        case Compound::Hard: return "HARD";
    }
    return "";
}

char compoundLetter(Compound compound) {
    switch (compound) {
        case Compound::Soft: return 'S';
        case Compound::Medium: return 'M';
        case Compound::Hard: return 'H';
    }
    return '?';
}

double TyreSet::wearPerLap(Compound compound, int raceLaps) {
    const int laps = std::max(1, raceLaps);
    return baseWearPerLap(compound) * 10.0 / laps;
}

void TyreSet::fit(Compound compound) {
    compound_ = compound;
    wear_ = 0.0;
}

void TyreSet::wearOver(double metres, double lapLength, int raceLaps) {
    if (lapLength <= 0.0) return;
    addWear(wearPerLap(compound_, raceLaps) * metres / lapLength);
}

void TyreSet::lockUp() {
    addWear(kLockUpWear);
}

double TyreSet::grip() const {
    return baseGrip(compound_) * (1.0 - kGripLossAtFullWear * wear_);
}

void TyreSet::addWear(double amount) {
    wear_ = std::min(1.0, wear_ + amount);
}
