#include "car/NPCController.h"

#include <algorithm>

#include "car/Car.h"
#include "core/Random.h"
#include "race/RaceContext.h"
#include "race/RaceDirector.h"
#include "track/Track.h"

namespace {

constexpr double kSlowCornerKmh = 150.0;  // Harvest in corners slower than this
constexpr double kBoostCheckInterval = 0.5;
constexpr double kBoostCooldown = 12.0;
constexpr double kBoostMinBattery = 25.0;
constexpr double kBoostChancePerStat = 0.012;  // per check, x Attack or Defense
constexpr double kBattleGap = 1.0;             // seconds
constexpr double kTyreLifeTarget = 0.8;        // a new set should not wear past this
constexpr int kMinLapsForExtraStop = 3;        // laps left (incl. this one) to justify a second stop

}  // namespace

void NPCController::think(Car& car, const RaceContext& ctx, double dt) {
    planBraking(car, ctx);
    planStraightMode(car, ctx, dt);
    chooseEnergyMode(car, ctx);
    considerBoost(car, ctx, dt);
    considerPitStop(car, ctx);
    chooseDuelSide(car, ctx, dt);
    considerOvertakeMode(car, ctx, dt);
}

// Duel: after a short reaction time, pick a side. Diving down the inside is the obvious move:
// attackers with a high Attack go for it more often, defenders with a high Defense cover it
// more often. A player who learns this can use it.
void NPCController::chooseDuelSide(Car& car, const RaceContext& ctx, double dt) {
    if (!car.duelOpen()) {
        duelReaction_ = -1.0;
        return;
    }
    if (car.duelSide() != Side::None) return;
    if (duelReaction_ < 0.0) duelReaction_ = ctx.rng.uniform(0.2, 0.7);
    duelReaction_ -= dt;
    if (duelReaction_ > 0.0) return;

    const Side inside = car.currentCorner().turn > 0 ? Side::Right : Side::Left;
    const Side outside = inside == Side::Right ? Side::Left : Side::Right;
    const int stat = car.duelRole() == DuelRole::Attacker ? car.driver().attack : car.driver().defense;
    car.chooseDuelSide(ctx.rng.chance(0.35 + 0.05 * stat) ? inside : outside);
}

// Overtake Mode: once available, aggressive drivers use it straight away, others now and then.
void NPCController::considerOvertakeMode(Car& car, const RaceContext& ctx, double dt) {
    if (!car.overtakeAvailable() || car.powerUnit().battery() > 85.0) return;
    if (ctx.rng.chance(0.25 * car.driver().attack * dt)) car.pressOvertake();
}

// Braking: roll Perfect / Good / Early / Late once per corner, then press the brake
// at the moment that gives that result. Higher Consistency = more Perfect and Good.
void NPCController::planBraking(Car& car, const RaceContext& ctx) {
    if (car.cornerPhase() != CornerPhase::Approach) {
        brakePlanned_ = false;
        return;
    }
    if (!car.cueActive()) return;

    if (!brakePlanned_) {
        const int c = car.driver().consistency;
        const double perfect = 0.10 + 0.04 * c;
        const double late = 0.13 - 0.012 * c;
        const double early = 0.15 - 0.012 * c;
        const double good = 1.0 - perfect - late - early;
        static const BrakeResult results[] = {BrakeResult::Perfect, BrakeResult::Good, BrakeResult::Early,
                                              BrakeResult::Late};
        const BrakeResult wanted = results[ctx.rng.weighted({perfect, good, early, late})];
        plannedPressTime_ = car.brakeModel().pressTimeFor(wanted, ctx.rng);
        brakePlanned_ = true;
    }
    if (car.timeToMarker() <= plannedPressTime_) car.pressBrake();
}

// Straight Mode: on time with 50% + 5% x Consistency; otherwise late (slower)
// or early (before the corner exit is finished: chance of a spin).
void NPCController::planStraightMode(Car& car, const RaceContext& ctx, double dt) {
    const Track& track = ctx.track;
    const double s = car.lapDistance();
    const int upcoming = track.zoneStartingWithin(s, Car::kStraightModeEarlyWindow);
    const int inZone = track.zoneAt(s);
    const int zone = upcoming >= 0 ? upcoming : inZone;
    if (zone < 0) {
        smZone_ = -1;
        return;
    }

    if (zone != smZone_) {
        smZone_ = zone;
        smDone_ = false;
        smTimer_ = 0.0;
        smDelay_ = ctx.rng.uniform(0.6, 1.8);
        const double onTime = std::min(1.0, 0.5 + 0.05 * car.driver().consistency);
        if (ctx.rng.chance(onTime)) smPlan_ = StraightModePlan::OnTime;
        else smPlan_ = ctx.rng.chance(0.5) ? StraightModePlan::Late : StraightModePlan::Early;
    }
    if (smDone_ || car.aero().isOpen() || car.cornerPhase() == CornerPhase::Braking || car.inPitLane()) return;

    switch (smPlan_) {
        case StraightModePlan::Early:
            if (upcoming == zone) {
                car.pressStraightMode(ctx.rng);
                smDone_ = true;
            } else if (inZone == zone) {
                smPlan_ = StraightModePlan::OnTime;  // already past the early window
            }
            break;
        case StraightModePlan::OnTime:
            if (inZone == zone && car.cornerPhase() == CornerPhase::Approach) {
                car.pressStraightMode(ctx.rng);
                smDone_ = true;
            }
            break;
        case StraightModePlan::Late:
            if (inZone == zone && car.cornerPhase() == CornerPhase::Approach) {
                smTimer_ += dt;
                if (smTimer_ >= smDelay_) {
                    car.pressStraightMode(ctx.rng);
                    smDone_ = true;
                }
            }
            break;
    }
}

// Energy: Harvest in slow corners, Deploy on straights while the battery is above a reserve.
// Low Consistency keeps a smaller reserve and deploys out of corners too, so it runs flat.
// High PU stress switches Deploy back to Balanced (sooner for consistent drivers).
void NPCController::chooseEnergyMode(Car& car, const RaceContext& ctx) {
    const PowerUnit& pu = car.powerUnit();
    if (pu.powerCut()) return;

    const int c = car.driver().consistency;
    const double reserve = 2.0 + 3.0 * c;
    const bool charged = pu.battery() > reserve;
    const Section& section = ctx.track.sectionAt(car.lapDistance());

    EnergyMode wanted = EnergyMode::Balanced;
    if (car.cornerPhase() != CornerPhase::Approach && car.currentCorner().speedKmh < kSlowCornerKmh) {
        wanted = EnergyMode::Harvest;
    } else if (car.cornerPhase() == CornerPhase::Approach && section.type == SectionType::Straight) {
        wanted = charged ? EnergyMode::Deploy : EnergyMode::Balanced;
    } else if (c <= 4 && charged) {
        wanted = EnergyMode::Deploy;
    }
    // The engineer's stress warning: consistent drivers stop deploying sooner.
    if (wanted == EnergyMode::Deploy && pu.stress() > 80.0 - 2.5 * c) wanted = EnergyMode::Balanced;
    if (pu.mode() != wanted) car.setEnergyMode(wanted);
}

// Boost when within 1.0 s of a car ahead (Attack) or behind (Defense), on a straight.
void NPCController::considerBoost(Car& car, const RaceContext& ctx, double dt) {
    boostCooldown_ = std::max(0.0, boostCooldown_ - dt);
    boostCheckTimer_ -= dt;
    if (boostCheckTimer_ > 0.0) return;
    boostCheckTimer_ = kBoostCheckInterval;

    const PowerUnit& pu = car.powerUnit();
    if (pu.boosting() || pu.powerCut() || boostCooldown_ > 0.0 || pu.battery() < kBoostMinBattery) return;
    // Consistent drivers listen to the engineer and stop boosting sooner when the PU is stressed.
    if (pu.stress() > 75.0 - 3.0 * car.driver().consistency) return;
    if (car.cornerPhase() != CornerPhase::Approach || car.inPitLane()) return;
    if (ctx.track.sectionAt(car.lapDistance()).type != SectionType::Straight) return;

    const double ahead = ctx.director.gapAhead(car);
    const double behind = ctx.director.gapBehind(car);
    double chance = 0.0;
    if (ahead >= 0.0 && ahead < kBattleGap) chance = kBoostChancePerStat * car.driver().attack;
    else if (behind >= 0.0 && behind < kBattleGap) chance = kBoostChancePerStat * car.driver().defense;

    if (chance > 0.0 && ctx.rng.chance(chance)) {
        car.pressBoost();
        boostCooldown_ = kBoostCooldown;
    }
}

// Pit when tyre wear passes a personal threshold (random offset, so strategies differ).
// The mandatory stop for a second compound is made on the second-to-last lap at the latest:
// the pit lane is closed on the final lap.
void NPCController::considerPitStop(Car& car, const RaceContext& ctx) {
    if (car.pitStops() != stopsSeen_) {
        stopsSeen_ = car.pitStops();
        pitThreshold_ = -1.0;  // new tyres: roll a new threshold
    }
    if (pitThreshold_ < 0.0) pitThreshold_ = ctx.rng.uniform(0.55, 0.75);
    if (car.pitRequested() || car.inPitLane() || car.finished() || car.pitLaneClosed()) return;

    // Laps left including the current one. A lapped car takes the flag with the leader,
    // so it has one lap less to go for every lap it is down.
    const int lapsLeft = ctx.totalLaps - car.lapsCompleted() - ctx.director.lapsBehindLeader(car);
    const bool needCompound = car.compoundsUsed() < 2;
    const bool worn = car.tyres().wear() > pitThreshold_;
    // An extra stop for fresh tyres only pays off with a few laps still to use them.
    const bool wantStop = (worn && (needCompound || lapsLeft >= kMinLapsForExtraStop)) ||
                          (needCompound && lapsLeft <= 2);
    if (!wantStop) return;

    car.togglePitRequest();
    car.selectPitTyre(chooseCompound(car, lapsLeft, ctx.totalLaps));
}

Compound NPCController::chooseCompound(const Car& car, int lapsLeft, int totalLaps) {
    const bool needCompound = car.compoundsUsed() < 2;
    const int lapsAfterStop = std::max(0, lapsLeft - 1);
    Compound choice = Compound::Hard;
    for (Compound c : {Compound::Soft, Compound::Medium, Compound::Hard}) {
        if (needCompound && c == car.tyres().compound()) continue;
        if (lapsAfterStop * TyreSet::wearPerLap(c, totalLaps) <= kTyreLifeTarget) {
            choice = c;
            break;
        }
    }
    if (needCompound && choice == car.tyres().compound()) choice = Compound::Medium;
    return choice;
}
