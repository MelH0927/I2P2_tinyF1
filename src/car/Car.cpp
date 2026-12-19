#include "car/Car.h"

#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>

#include "car/Controller.h"
#include "core/Random.h"
#include "race/RaceContext.h"
#include "race/RaceDirector.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

// Acceleration and braking (m/s and m/s^2)
constexpr double kAccel = 18.0;            // at standstill
constexpr double kAccelFadeSpeed = 120.0;  // acceleration would reach zero at this speed
constexpr double kBrakeDecel = 40.0;       // normal braking, about 4 g
constexpr double kMaxBrakeDecel = 60.0;
constexpr double kMinGoodDecel = 10.0;
constexpr double kEarlyBrakeDecel = 30.0;  // Early: brakes gently from too far out, then crawls
constexpr double kLiftDecel = 6.0;         // lifting off when the target drops a little
constexpr double kMinCueSpeed = 5.0;

// Brake results
constexpr double kPerfectCornerBonus = 1.04;  // Perfect: faster through the corner...
constexpr double kExitBoostTime = 2.0;        // ...and a better exit
constexpr double kExitBoostAccel = 1.25;
constexpr double kLateCornerPenalty = 0.80;   // Late: lock-up, runs wide, slow corner
constexpr double kRunWide = 5.0;              // metres
constexpr double kWideRate = 6.0;             // m/s sideways

// Straight Mode opened too early
constexpr double kEarlyOpenSpinChance = 0.35;
constexpr double kSpinTime = 2.6;            // long enough to see the car go round (and get passed)
constexpr double kSpinTurns = 1.25;           // it ends up pointing the right way, a bit sideways at first
constexpr double kLockUpTime = 1.4;           // seconds of lock-up smoke after a Late brake
constexpr double kSpinDecel = 30.0;
constexpr double kSpinSpeed = 8.0;

// Pit lane
constexpr double kPitStopDecel = 12.0;
constexpr double kPitCrawl = 2.0;
constexpr double kPitStopBase = 2.0;          // seconds, best pit crew
constexpr double kPitStopPerCrewPoint = 0.15; // + per point below 10
constexpr double kPitStopRandom = 0.5;
constexpr double kQueueGap = 14.0;            // double stack: wait this far behind the box

// Power unit failure (DNF): the car coasts to a stop beside the track.
constexpr double kRetireDecel = 14.0;
constexpr double kRetireSideSpeed = 3.0;      // m/s sideways while pulling off
constexpr double kParkOffTrack = 5.0;         // metres beyond the track edge

constexpr double kCoolDownFactor = 0.7;       // after the chequered flag
constexpr double kLaneSpread = 1.4;           // cars spread across the track when nothing is going on
constexpr double kLaneSpeed = 1.0;            // m/s sideways, drifting back to its lane
constexpr double kDuelLaneSpeed = 4.5;        // m/s sideways, moving to a duel line
constexpr double kDuelLine = 3.2;             // metres left / right of the racing line in a duel
constexpr double kDuelLineTime = 4.0;         // seconds the cars keep their duel lines

// Duel outcomes
constexpr double kPassClear = 9.0;            // a pass is done once this far ahead of the defender
constexpr double kPassTime = 8.0;             // give up a pass that has not worked by then
constexpr double kPassMinBoost = 3.0;         // m/s the attacker gains while passing...
constexpr double kPassMaxBoost = 16.0;        // ...at most (it brakes later and exits faster)
constexpr double kLostPlaceFactor = 0.96;     // corner speed of a defender who was passed
constexpr double kFailedAttackFactor = 0.985; // corner speed of an attacker who was held off
constexpr double kContactSpeedLoss = 0.7;     // speed kept after contact
constexpr double kContactFactor = 0.9;        // corner speed after contact
constexpr double kContactGap = 3.6;           // m: the attacker's front wheels beside the defender's rear wheels
constexpr double kContactSqueeze = 2.2;       // m between the two cars' centre lines at the touch
constexpr double kTouchDistance = 4.6;        // m between the centres: they touch
constexpr double kContactRunTime = 1.4;       // s to get there; then the touch happens anyway
constexpr double kContactShow = 1.5;          // s of "CONTACT!" while the attacker drops back
constexpr double kImpactTime = 0.7;           // s of sparks and twitch
constexpr double kImpactTwitch = 0.3;         // radians the nose is knocked away

// Following another car
constexpr double kCloseRate = 1.5;            // allowed closing speed (m/s) per metre of gap beyond kMinGap
constexpr double kOverlapTolerance = 0.5;     // metres; only a bigger overlap is pushed back after the tick

unsigned compoundBit(Compound c) {
    return 1u << static_cast<unsigned>(c);
}

ALLEGRO_COLOR toColor(const Rgb& c) {
    return al_map_rgb(c.r, c.g, c.b);
}

}  // namespace

Car::Car(int id, const Driver& driver, const Team& team, int teamIndex, const Track& track,
         std::unique_ptr<Controller> controller, std::unique_ptr<BrakeModel> brakeModel,
         Compound startingTyre)
    : id_(id),
      driver_(driver),
      team_(team),
      teamIndex_(teamIndex),
      track_(track),
      controller_(std::move(controller)),
      brakeModel_(std::move(brakeModel)),
      tyres_(startingTyre),
      compoundMask_(compoundBit(startingTyre)) {}

Car::~Car() = default;

void Car::placeOnGrid(double totalDistance, double lateral) {
    totalDistance_ = totalDistance;
    speed_ = 0.0;
    lateral_ = lateral;
    baseLane_ = ((id_ % 5) - 2) * kLaneSpread;
    lateralTarget_ = baseLane_;

    const double s = lapDistance();
    const int inside = track_.cornerContaining(s);
    if (inside >= 0) {
        cornerIndex_ = inside;
        phase_ = CornerPhase::Cornering;
    } else {
        cornerIndex_ = std::max(0, track_.nextCorner(s));
        phase_ = CornerPhase::Approach;
    }
}

bool Car::isPlayer() const {
    return controller_->isHuman();
}

// ---------------------------------------------------------------------------------------------
// Update
// ---------------------------------------------------------------------------------------------

void Car::update(double dt, const RaceContext& ctx) {
    resultTimer_ = std::max(0.0, resultTimer_ - dt);
    deniedTimer_ = std::max(0.0, deniedTimer_ - dt);
    lockUpTimer_ = std::max(0.0, lockUpTimer_ - dt);
    exitBoostTimer_ = std::max(0.0, exitBoostTimer_ - dt);
    contactTimer_ = std::max(0.0, contactTimer_ - dt);
    impactTimer_ = std::max(0.0, impactTimer_ - dt);

    if (retired_) {
        updateRetired(dt);
        return;
    }

    // Final lap (the leader has the flag, or this is the car's last lap): the pit lane closes,
    // because the stop would only end after the race. A car already in the pit lane carries on.
    pitClosed_ = finished_ || ctx.director.chequeredFlag() || lapsCompleted() >= ctx.totalLaps - 1;
    if (pitClosed_ && pitRequested_ && pitPhase_ == PitPhase::None) {
        pitRequested_ = false;
        pitTyreChosen_ = false;
        pitTyreConfirmed_ = false;
    }

    if (!finished_) controller_->think(*this, ctx, dt);

    // Standing in the pit box: nothing moves until the crew is done.
    if (pitPhase_ == PitPhase::Stopped) {
        speed_ = 0.0;
        braking_ = false;
        pitStopLeft_ -= dt;
        if (pitStopLeft_ <= 0.0) finishPitStop();
        return;
    }

    updateCornerPhase();

    // Move the speed toward the target.
    bool needsBrakes = false;
    const double target = targetSpeed(needsBrakes);
    braking_ = false;
    if (spinTimer_ > 0.0) {
        spinTimer_ = std::max(0.0, spinTimer_ - dt);
        if (speed_ > kSpinSpeed) speed_ = std::max(kSpinSpeed, speed_ - kSpinDecel * dt);
    } else if (speed_ < target) {
        speed_ = std::min(target, speed_ + acceleration() * dt);
    } else if (speed_ > target) {
        double rate = kLiftDecel;
        if (phase_ == CornerPhase::Braking) rate = brakeDecel_;
        else if (needsBrakes || phase_ == CornerPhase::Cornering) rate = kBrakeDecel;
        speed_ = std::max(target, speed_ - rate * dt);
        braking_ = rate > kLiftDecel;
    }

    updateDuelMotion(dt);
    updateContact(dt, ctx.raceTime);
    if (retired_) return;  // the contact ended the race

    // Stuck behind another car: no faster than it, plus a little to close up, and never into it.
    double moved = (speed_ + passBoost_) * dt;
    if (ahead_ != nullptr && !passing(*ahead_) && spinTimer_ <= 0.0) {
        const double minGap = minGapTo(*ahead_);
        // (after a contact the gap is below kMinGap: this is slower than the car ahead, so the car drops back)
        const double allowed = ahead_->speed_ + (aheadGap_ > minGap ? (aheadGap_ - minGap) * kCloseRate
                                                                    : (aheadGap_ - kMinGap) * kCloseRate);
        if (speed_ > allowed) {
            braking_ = braking_ || speed_ - allowed > kLiftDecel * dt;
            speed_ = std::max(0.0, allowed);
        }
        const double room = std::max(0.0, aheadGap_ + ahead_->speed_ * dt - minGap);
        moved = std::min((speed_ + passBoost_) * dt, room);
    }
    const double before = lapDistance();
    totalDistance_ += moved;
    const double after = lapDistance();

    tyres_.wearOver(moved, track_.length(), ctx.totalLaps);
    pu_.update(dt, braking_);

    // Reliability: the per-lap failure chance, spread over the lap by distance driven
    // (higher for the NPC cars in demo mode).
    const double failure =
        pu_.failureChancePerLap(team_.reliability) * (ctx.demo() && !isPlayer() ? kDemoFailureFactor : 1.0);
    if (!finished_ && !inPitLane() && ctx.rng.chance(failure * moved / track_.length())) {
        retire(ctx.raceTime, RetireCause::PowerUnit);
        return;
    }

    // Overtake Mode: within 1.0 s of the car ahead at the detection line = available for this lap.
    if (!finished_ && track_.crossed(before, after, track_.detectionLine())) {
        const double gap = ctx.director.gapAhead(*this);
        overtakeActive_ = false;
        overtakeAvailable_ = !inPitLane() && gap >= 0.0 && gap <= kOvertakeGap;
    }

    // Straight Mode closes by itself at the end of its zone.
    if (aero_.isOpen()) {
        const auto& zones = track_.straightZones();
        const bool stillValid = aeroZone_ >= 0 && aeroZone_ < static_cast<int>(zones.size()) &&
                                track_.inRange(after, zones[aeroZone_].from - kStraightModeEarlyWindow,
                                               zones[aeroZone_].to);
        if (!stillValid) {
            aero_.close();
            aeroZone_ = -1;
        }
    }

    updatePitLane(before, after, ctx.rng);

    // Sideways motion: spread out after the start, duel lines, slide wide after a Late brake.
    if (lineTimer_ <= 0.0) lateralTarget_ = baseLane_;
    const double laneStep = (lineTimer_ > 0.0 ? kDuelLaneSpeed : kLaneSpeed) * dt;
    lateral_ += std::clamp(lateralTarget_ - lateral_, -laneStep, laneStep);
    const double wideStep = kWideRate * dt;
    wide_ += std::clamp(wideTarget_ - wide_, -wideStep, wideStep);
}

double Car::sectionFactor(SectionType type) const {
    const bool straight = type == SectionType::Straight;
    const double pace = 0.95 + 0.01 * (straight ? team_.straightSpeed : team_.cornering);
    const double grip = straight ? 1.0 : tyres_.grip();
    double damage = 1.0;
    if (damage_ == Damage::Light) damage = 0.97;
    if (damage_ == Damage::Heavy) damage = 0.90;
    const double overtake = (straight && overtakeActive_) ? kOvertakeSpeed : 1.0;
    return pace * grip * damage * aero_.factor(straight) * pu_.speedFactor() * overtake;
}

bool Car::inSlipstream() const {
    if (ahead_ == nullptr || phase_ != CornerPhase::Approach || spinning() || inPitLane()) return false;
    if (track_.sectionAt(lapDistance()).type != SectionType::Straight) return false;
    return aheadGap_ / std::max(speed_, 10.0) <= kSlipstreamGap;
}

double Car::straightPace() const {
    const Section& section = track_.sectionAt(lapDistance());
    if (section.type != SectionType::Straight) return speed_;
    return section.speedKmh / 3.6 * sectionFactor(SectionType::Straight) * (inSlipstream() ? kSlipstreamTow : 1.0);
}

double Car::cornerTargetSpeed() const {
    return currentCorner().speedKmh / 3.6 * sectionFactor(SectionType::Corner) * cornerMultiplier_;
}

double Car::targetSpeed(bool& needsBrakes) const {
    needsBrakes = false;
    double target;
    if (phase_ == CornerPhase::Approach || track_.corners().empty()) {
        const Section& section = track_.sectionAt(lapDistance());
        target = section.speedKmh / 3.6 * sectionFactor(section.type);
        if (inSlipstream()) target *= kSlipstreamTow;
    } else {
        target = cornerTargetSpeed();
    }
    if (finished_) target *= kCoolDownFactor;
    if (phase_ != CornerPhase::Approach) target *= duelFactor_;  // a duel decides how the corner goes

    const PitLane& pit = track_.pitLane();
    if (pit.exists) {
        const double limit = pit.limitKmh / 3.6;
        const double s = lapDistance();
        if (pitPhase_ == PitPhase::ToBox) {
            // Pit limiter, then roll to a stop exactly at the team's box (or behind it, double stack).
            const double toStop = track_.signedDistance(s, stopPoint());
            const double roll = queued_ && toStop < 0.5 ? 0.0 : std::max(kPitCrawl, std::sqrt(2.0 * kPitStopDecel * std::max(0.0, toStop)));
            target = std::min({target, limit, roll});
            needsBrakes = true;
        } else if (pitPhase_ == PitPhase::Leaving) {
            target = std::min(target, limit);
            needsBrakes = true;
        } else if (pitRequested_) {
            // Brake in time to enter the pit lane at the speed limit.
            const double toEntry = track_.forwardDistance(s, pit.entry);
            const double allowed = std::sqrt(limit * limit + 2.0 * kBrakeDecel * toEntry);
            if (allowed < target) {
                target = allowed;
                needsBrakes = true;
            }
        }
    }
    return target;
}

double Car::acceleration() const {
    double a = kAccel * std::max(0.05, 1.0 - speed_ / kAccelFadeSpeed) * pu_.accelFactor();
    if (exitBoostTimer_ > 0.0) a *= kExitBoostAccel;
    return a;
}

// ---------------------------------------------------------------------------------------------
// Corners and the brake cue
// ---------------------------------------------------------------------------------------------

const Corner& Car::currentCorner() const {
    return track_.corners()[cornerIndex_];
}

double Car::timeToMarker() const {
    if (track_.corners().empty()) return 1e9;
    const double d = track_.signedDistance(lapDistance(), currentCorner().marker);
    return d / std::max(speed_, kMinCueSpeed);
}

bool Car::cueActive() const {
    if (phase_ != CornerPhase::Approach || track_.corners().empty() || finished_ || retired_) return false;
    const double t = timeToMarker();
    return t <= brakeModel_->cueTime() && t >= -brakeModel_->missTime();
}

void Car::updateCornerPhase() {
    const auto& corners = track_.corners();
    if (corners.empty()) return;

    const Corner& c = currentCorner();
    const bool inside = track_.inRange(lapDistance(), c.entry, c.exit);

    switch (phase_) {
        case CornerPhase::Approach:
            if (inside) {
                // Reached the corner without braking at all.
                applyBrakeResult(BrakeResult::Late);
                phase_ = CornerPhase::Cornering;
            } else if (timeToMarker() < -brakeModel_->missTime()) {
                applyBrakeResult(BrakeResult::Late);  // missed the cue
            } else if (finished_ && timeToMarker() <= 0.0) {
                applyBrakeResult(BrakeResult::Good);  // cool-down lap drives itself
            }
            break;
        case CornerPhase::Braking:
            if (inside) phase_ = CornerPhase::Cornering;
            break;
        case CornerPhase::Cornering:
            if (!inside) {
                if (lastResult_ == BrakeResult::Perfect) exitBoostTimer_ = kExitBoostTime;
                cornerIndex_ = (cornerIndex_ + 1) % static_cast<int>(corners.size());
                ++cornersPassed_;
                phase_ = CornerPhase::Approach;
                cornerMultiplier_ = 1.0;
                duelFactor_ = 1.0;
                wideTarget_ = 0.0;
            }
            break;
    }
}

void Car::applyBrakeResult(BrakeResult result) {
    const Corner& c = currentCorner();
    lastResult_ = result;
    resultTimer_ = 1.2;
    aero_.close();  // Straight Mode closes automatically when braking
    aeroZone_ = -1;

    cornerMultiplier_ = 1.0;
    if (result == BrakeResult::Perfect) {
        cornerMultiplier_ = kPerfectCornerBonus;
    } else if (result == BrakeResult::Late) {
        cornerMultiplier_ = kLateCornerPenalty;
        tyres_.lockUp();
        lockUpTimer_ = kLockUpTime;
        wideTarget_ = -c.turn * kRunWide;  // slide to the outside of the turn
    }

    const double toEntry = std::max(1.0, track_.signedDistance(lapDistance(), c.entry));
    const double cornerSpeed = cornerTargetSpeed();
    switch (result) {
        case BrakeResult::Perfect:
        case BrakeResult::Good: {
            // Judged right: brake exactly hard enough to reach corner speed at the entry.
            const double needed = (speed_ * speed_ - cornerSpeed * cornerSpeed) / (2.0 * toEntry);
            brakeDecel_ = std::clamp(needed, kMinGoodDecel, kMaxBrakeDecel);
            break;
        }
        case BrakeResult::Early:
            brakeDecel_ = kEarlyBrakeDecel;  // slows down too soon and crawls to the corner
            break;
        case BrakeResult::Late:
        case BrakeResult::None:
            brakeDecel_ = kBrakeDecel;       // too late: arrives too fast and runs wide
            break;
    }
    phase_ = CornerPhase::Braking;
    overtakeActive_ = false;  // Overtake Mode lasts for one straight: it ends at the braking zone
}

// ---------------------------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------------------------

void Car::pressBrake() {
    if (phase_ != CornerPhase::Approach || spinning() || track_.corners().empty()) return;
    const double t = timeToMarker();
    if (t > brakeModel_->cueTime()) return;  // no cue on screen yet
    applyBrakeResult(brakeModel_->judge(t));
}

void Car::pressStraightMode(Random& rng) {
    if (aero_.isOpen()) {
        aero_.close();
        aeroZone_ = -1;
        return;
    }
    if (phase_ == CornerPhase::Braking || spinning() || inPitLane()) return;

    const double s = lapDistance();
    int zone = track_.zoneAt(s);
    if (zone >= 0 && phase_ == CornerPhase::Approach) {
        aero_.open();
        aeroZone_ = zone;
        return;
    }
    zone = track_.zoneStartingWithin(s, kStraightModeEarlyWindow);
    if (zone >= 0) {
        // Opened before the corner exit is finished: the rear may step out.
        aero_.open();
        aeroZone_ = zone;
        if (rng.chance(kEarlyOpenSpinChance)) startSpin();
        return;
    }
    deniedTimer_ = 1.0;  // not allowed here; the HUD shows it
}

void Car::startSpin() {
    spinTimer_ = kSpinTime;
    aero_.close();
    aeroZone_ = -1;
}

// The power unit has failed, or the car is too damaged: it is out of the race.
void Car::retire(double raceTime, RetireCause cause) {
    retired_ = true;
    retireTime_ = raceTime;
    retireCause_ = cause;
    closeDuel();
    passTarget_ = nullptr;
    passBoost_ = 0.0;
    overtakeAvailable_ = false;
    contactWith_ = nullptr;
    retireSide_ = lateral_ + wide_ >= 0.0 ? 1.0 : -1.0;
    pitRequested_ = false;
    aero_.close();
    aeroZone_ = -1;
    spinTimer_ = 0.0;
    exitBoostTimer_ = 0.0;
    braking_ = false;
}

// Coast to a stop and pull off the track.
void Car::updateRetired(double dt) {
    if (speed_ <= 0.0) return;
    speed_ = std::max(0.0, speed_ - kRetireDecel * dt);
    totalDistance_ += speed_ * dt;
    const double park = retireSide_ * (track_.width() / 2.0 + kParkOffTrack);
    lateral_ += std::clamp(park - (lateral_ + wide_), -kRetireSideSpeed * dt, kRetireSideSpeed * dt);
}

// ---------------------------------------------------------------------------------------------
// Duels, Overtake Mode and other cars
// ---------------------------------------------------------------------------------------------

void Car::pressOvertake() {
    if (!overtakeAvailable_ || overtakeActive_ || finished_ || inPitLane()) return;
    pu_.addCharge(kOvertakeCharge);
    overtakeActive_ = true;
    overtakeAvailable_ = false;
}

void Car::openDuel(DuelRole role) {
    duelRole_ = role;
    duelSide_ = Side::None;
}

void Car::closeDuel() {
    duelRole_ = DuelRole::None;
}

void Car::chooseDuelSide(Side side) {
    if (duelRole_ == DuelRole::None || side == Side::None) return;
    duelSide_ = side;
    // Move over at once, so the choice is visible on track.
    lateralTarget_ = sideSign(side) * kDuelLine;
    lineTimer_ = kDuelLineTime;
}

void Car::startPass(const Car& defender, Side side, double duration) {
    passTarget_ = &defender;
    passTimer_ = kPassTime;
    passDuration_ = duration;
    if (side != Side::None) {
        lateralTarget_ = sideSign(side) * kDuelLine;
        lineTimer_ = std::max(lineTimer_, duration + 1.5);
    }
}

void Car::losePlace(Side side) {
    duelFactor_ = std::min(duelFactor_, kLostPlaceFactor);
    lateralTarget_ = sideSign(side) * kDuelLine;
    lineTimer_ = kDuelLineTime;
}

void Car::loseDuelTime() {
    duelFactor_ = std::min(duelFactor_, kFailedAttackFactor);
}

void Car::takeContact(Damage damage, bool retireNow, double raceTime) {
    speed_ *= kContactSpeedLoss;
    duelFactor_ = std::min(duelFactor_, kContactFactor);
    contactTimer_ = 1.5;
    // A second hit on a damaged car makes it heavy damage.
    if (damage == Damage::Heavy || damage_ != Damage::None) damage_ = Damage::Heavy;
    else damage_ = damage;
    passTarget_ = nullptr;
    passBoost_ = 0.0;
    if (retireNow) retire(raceTime, RetireCause::Collision);
}

void Car::startContact(Car& other, double side, bool closingIn, Damage damage, bool retireNow) {
    contactWith_ = &other;
    contactSide_ = side;
    contactClosing_ = closingIn;
    contactHit_ = false;
    contactRun_ = kContactRunTime;
    contactDamage_ = damage;
    contactRetire_ = retireNow;
    passTarget_ = nullptr;
    // The attacker stays on its line; the defender squeezes across towards it.
    if (closingIn) lateralTarget_ = -side * kDuelLine;
    else lateralTarget_ = side * (kDuelLine - kContactSqueeze);
    lineTimer_ = std::max(lineTimer_, kContactRunTime + 1.0);
}

// Before the touch: run up to the other car. After it: let the gap open up again.
void Car::updateContact(double dt, double raceTime) {
    if (contactWith_ == nullptr) return;
    if (contactHit_) {
        if (contactTimer_ <= 0.0) contactWith_ = nullptr;
        return;
    }
    contactRun_ -= dt;
    const Vec2 me = worldPosition(), it = contactWith_->worldPosition();
    const bool touching = std::hypot(me.x - it.x, me.y - it.y) <= kTouchDistance;
    if (touching || contactRun_ <= 0.0 || contactWith_->outOfRace() || contactWith_->inPitLane() || inPitLane()) {
        hitNow(raceTime);
        return;
    }
    if (contactClosing_) {
        const double need = contactWith_->totalDistance_ - kContactGap - totalDistance_;
        passBoost_ = std::clamp(need / 0.4, 0.0, kPassMaxBoost);
    }
}

void Car::hitNow(double raceTime) {
    Car* other = contactWith_;  // (a crash below forgets it)
    contactHit_ = true;
    contactTimer_ = kContactShow;
    impactTimer_ = kImpactTime;
    passBoost_ = 0.0;
    // Knocked apart, away from the other car
    lateralTarget_ = std::clamp(lateral_ - contactSide_ * 1.8, -kDuelLine - 0.5, kDuelLine + 0.5);
    lineTimer_ = std::max(lineTimer_, 1.2);
    if (contactDamage_ != Damage::None) takeContact(contactDamage_, contactRetire_, raceTime);
    else speed_ *= 0.95;  // not hurt, but it still costs a moment
    // The other car is hit in the same moment.
    if (other != nullptr && other->contactWith_ == this && !other->contactHit_) other->hitNow(raceTime);
}

double Car::minGapTo(const Car& ahead) const {
    if (contactWith_ != &ahead) return kMinGap;
    if (!contactHit_) return kContactGap;
    const double k = std::clamp(contactTimer_ / kContactShow, 0.0, 1.0);  // 1 at the touch .. 0
    return kMinGap - (kMinGap - kContactGap) * k;
}

void Car::setCarAhead(const Car* ahead, double gap) {
    ahead_ = ahead;
    aheadGap_ = gap;
}

void Car::keepBehind(const Car& ahead, double gap) {
    const double minGap = minGapTo(ahead);
    if (gap >= minGap - kOverlapTolerance) return;
    totalDistance_ -= minGap - gap;
    speed_ = std::min(speed_, ahead.speed_);
}

void Car::giveWay(double side) {
    lateralTarget_ = side * kDuelLine;
    lineTimer_ = std::max(lineTimer_, 1.0);
}

// Duel lines time out; a won duel gives extra speed until the defender is cleared.
void Car::updateDuelMotion(double dt) {
    lineTimer_ = std::max(0.0, lineTimer_ - dt);
    passBoost_ = 0.0;
    if (passTarget_ == nullptr) return;
    passTimer_ -= dt;
    const double need = passTarget_->totalDistance_ + kPassClear - totalDistance_;
    if (need <= 0.0 || passTimer_ <= 0.0 || passTarget_->outOfRace() || passTarget_->inPitLane()) {
        passTarget_ = nullptr;
        return;
    }
    passBoost_ = std::clamp(need / passDuration_, kPassMinBoost, kPassMaxBoost);
}

void Car::cycleEnergyMode() {
    pu_.cycleMode();
}

void Car::setEnergyMode(EnergyMode mode) {
    pu_.setMode(mode);
}

void Car::pressBoost() {
    if (inPitLane() || spinning() || finished_) return;
    pu_.startBoost();
}

void Car::togglePitRequest() {
    if (finished_ || inPitLane() || !track_.pitLane().exists) return;
    if (pitClosed_ && !pitRequested_) return;  // no new requests on the final lap
    pitRequested_ = !pitRequested_;
    if (pitRequested_ && !pitTyreChosen_) pitTyre_ = suggestedPitTyre();
    if (!pitRequested_) {
        pitTyreChosen_ = false;
        pitTyreConfirmed_ = false;
    }
}

void Car::confirmPitTyre() {
    if (!choosingPitTyre() || tyreChoiceLocked_) return;
    pitTyreChosen_ = true;
    pitTyreConfirmed_ = true;
}

void Car::selectPitTyre(Compound compound) {
    pitTyre_ = compound;
    pitTyreChosen_ = true;
}

bool Car::choosingPitTyre() const {
    return pitRequested_ || pitPhase_ == PitPhase::ToBox || pitPhase_ == PitPhase::Stopped;
}

void Car::cyclePitTyre(int direction) {
    if (!choosingPitTyre() || tyreChoiceLocked_ || pitTyreConfirmed_) return;
    const int next = (static_cast<int>(pitTyre_) + direction + 3) % 3;
    selectPitTyre(static_cast<Compound>(next));
}

// ---------------------------------------------------------------------------------------------
// Pit lane
// ---------------------------------------------------------------------------------------------

bool Car::boxTaken() const {
    if (teammate_ == nullptr) return false;
    if (teammate_->pitPhase_ == PitPhase::Stopped) return true;
    // Both cars on their way in: the one in front goes first.
    return teammate_->pitPhase_ == PitPhase::ToBox &&
           track_.signedDistance(lapDistance(), teammate_->lapDistance()) > 0.0;
}

double Car::stopPoint() const {
    return queued_ ? track_.wrap(boxPosition_ - kQueueGap) : boxPosition_;
}

Compound Car::suggestedPitTyre() const {
    // A different compound always satisfies the two-compound rule.
    return tyres_.compound() == Compound::Medium ? Compound::Hard : Compound::Medium;
}

void Car::updatePitLane(double before, double after, Random& rng) {
    const PitLane& pit = track_.pitLane();
    if (!pit.exists) return;

    switch (pitPhase_) {
        case PitPhase::None:
            if (pitRequested_ && track_.crossed(before, after, pit.entry)) {
                pitPhase_ = PitPhase::ToBox;
                boxPosition_ = track_.boxPosition(teamIndex_);
                aero_.close();
                aeroZone_ = -1;
            }
            break;
        case PitPhase::ToBox:
            queued_ = boxTaken();
            if (queued_) break;  // the teammate is being serviced: wait behind the box
            if (track_.crossed(before, after, boxPosition_) || track_.forwardDistance(after, boxPosition_) < 0.5) {
                totalDistance_ += track_.signedDistance(after, boxPosition_);  // line up with the box
                speed_ = 0.0;
                pitPhase_ = PitPhase::Stopped;
                lastStopTime_ = kPitStopBase + kPitStopPerCrewPoint * (10 - team_.pitCrew) +
                                rng.uniform(0.0, kPitStopRandom) + pitPenalty_;
                pitStopLeft_ = lastStopTime_;
            }
            break;
        case PitPhase::Leaving:
            if (track_.crossed(before, after, pit.exit)) pitPhase_ = PitPhase::None;
            break;
        case PitPhase::Stopped:
            break;
    }
}

void Car::finishPitStop() {
    queued_ = false;
    tyres_.fit(pitTyre_);
    compoundMask_ |= compoundBit(pitTyre_);
    damage_ = Damage::None;
    ++pitStops_;
    pitRequested_ = false;
    pitTyreChosen_ = false;
    pitTyreConfirmed_ = false;
    pitStopLeft_ = 0.0;
    pitPhase_ = PitPhase::Leaving;
}

int Car::compoundsUsed() const {
    int count = 0;
    for (unsigned m = compoundMask_; m != 0; m >>= 1) count += static_cast<int>(m & 1u);
    return count;
}

// ---------------------------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------------------------

void Car::startLapClock(double raceTime) {
    lapStart_ = raceTime;
}

void Car::completeLap(double raceTime) {
    lastLap_ = raceTime - lapStart_;
    if (bestLap_ < 0.0 || lastLap_ < bestLap_) bestLap_ = lastLap_;
    lapStart_ = raceTime;
}

void Car::finishRace(int place, double raceTime) {
    finished_ = true;
    finishPlace_ = place;
    finishTime_ = raceTime;
    finishLaps_ = lapsCompleted();
    pitRequested_ = false;
    closeDuel();
    passTarget_ = nullptr;
    overtakeAvailable_ = false;
}

// ---------------------------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------------------------

double Car::lapDistance() const {
    return track_.wrap(totalDistance_);
}

int Car::lapsCompleted() const {
    return std::max(0, static_cast<int>(std::floor(totalDistance_ / track_.length())));
}

Vec2 Car::worldPosition() const {
    const double s = lapDistance();
    double lateral = lateral_ + wide_;
    if (inPitLane()) {
        const double pit = track_.pitLateral(s);
        const double blend = std::min(1.0, std::fabs(pit) / track_.pitLane().offset);
        lateral = pit + lateral * (1.0 - blend);
    }
    return track_.worldPosition(s, lateral);
}

double Car::heading() const {
    double h = track_.headingAt(lapDistance());
    if (spinTimer_ > 0.0) {
        // Fast at first, slowing down as the car comes to rest.
        const double k = 1.0 - spinTimer_ / kSpinTime;
        h += 2.0 * kPi * kSpinTurns * (1.0 - (1.0 - k) * (1.0 - k));
    }
    if (impactTimer_ > 0.0) {
        // The nose is knocked away from the other car and wobbles back straight.
        const double k = 1.0 - impactTimer_ / kImpactTime;
        h -= contactSide_ * kImpactTwitch * std::sin(k * 3.0 * kPi) * (1.0 - k);
    }
    return h;
}

// ---------------------------------------------------------------------------------------------
// Drawing (placeholder shapes; real art comes in phase 3)
// ---------------------------------------------------------------------------------------------

void Car::draw() const {
    const Vec2 p = worldPosition();
    ALLEGRO_TRANSFORM t, saved = *al_get_current_transform();
    al_identity_transform(&t);
    al_rotate_transform(&t, static_cast<float>(heading()));
    al_translate_transform(&t, static_cast<float>(p.x), static_cast<float>(p.y));
    al_compose_transform(&t, &saved);
    al_use_transform(&t);

    // Local frame: x points forward, y to the right. Drawn ~1.5x real size so it reads on screen.
    const float L = 8.0f, W = 3.4f;
    const ALLEGRO_COLOR primary = toColor(team_.primary);
    const ALLEGRO_COLOR secondary = toColor(team_.secondary);
    const ALLEGRO_COLOR tyre = al_map_rgb(25, 25, 25);
    const ALLEGRO_COLOR outline = al_map_rgb(240, 240, 240);

    al_draw_filled_rectangle(-L / 2 + 0.4f, -W / 2 + 0.4f, L / 2 + 0.4f, W / 2 + 0.4f, al_premul_rgba(0, 0, 0, 70));

    // Boost: exhaust flame
    if (pu_.boosting()) {
        const float flicker = static_cast<float>(std::fmod(totalDistance_, 3.0));
        al_draw_filled_triangle(-L / 2, -0.6f, -L / 2, 0.6f, -L / 2 - 2.5f - flicker, 0.0f, al_map_rgb(255, 150, 30));
    }

    // Wheels
    for (float x : {-L * 0.32f, L * 0.28f}) {
        for (float side : {-1.0f, 1.0f}) {
            const float y = side * (W / 2 - 0.35f);
            al_draw_filled_rectangle(x - 0.75f, y - 0.4f, x + 0.75f, y + 0.4f, tyre);
        }
    }

    // Rear wing: cyan while Straight Mode is open
    al_draw_filled_rectangle(-L / 2, -W / 2 * 0.85f, -L / 2 + 0.8f, W / 2 * 0.85f,
                             aero_.isOpen() ? al_map_rgb(60, 220, 255) : secondary);
    // Body, sidepods, nose stripe, front wing, cockpit
    al_draw_filled_rectangle(-L * 0.42f, -0.75f, L * 0.45f, 0.75f, primary);
    al_draw_filled_rectangle(-L * 0.20f, -1.25f, L * 0.10f, 1.25f, primary);
    al_draw_line(-L * 0.30f, 0.0f, L * 0.45f, 0.0f, secondary, 0.45f);
    // Front wing: half of it is gone with light damage, all of it with heavy damage.
    if (damage_ == Damage::None) al_draw_filled_rectangle(L / 2 - 0.6f, -W / 2, L / 2, W / 2, secondary);
    else if (damage_ == Damage::Light) al_draw_filled_rectangle(L / 2 - 0.6f, -W / 2, L / 2, 0.2f, secondary);
    al_draw_filled_circle(-0.3f, 0.0f, 0.45f, tyre);
    al_draw_rectangle(-L * 0.42f, -1.25f, L * 0.45f, 1.25f, outline, 0.15f);

    // Brake lights
    if (braking_) al_draw_filled_rectangle(-L / 2 - 0.3f, -0.5f, -L / 2, 0.5f, al_map_rgb(255, 30, 30));

    // A failed power unit smokes from the back while the car coasts to a stop.
    if (retired_ && speed_ > 0.0) {
        const float phase = static_cast<float>(std::fmod(totalDistance_ * 0.15, 1.0));
        for (int i = 0; i < 3; ++i) {
            const float k = std::fmod(phase + i / 3.0f, 1.0f);
            al_draw_filled_circle(-L / 2 - 1.0f - 5.0f * k, 0.0f, 1.0f + 2.0f * k,
                                  al_premul_rgba(150, 150, 150, static_cast<int>(170 * (1.0f - k))));
        }
    }

    // Lock-up smoke at the front wheels
    if (lockUpTimer_ > 0.0) {
        const float a = static_cast<float>(lockUpTimer_ / kLockUpTime);
        for (float side : {-1.0f, 1.0f}) {
            al_draw_filled_circle(L * 0.28f - 1.5f, side * (W / 2 - 0.3f), 1.2f + (1.0f - a) * 1.5f,
                                  al_premul_rgba(220, 220, 220, static_cast<int>(160 * a)));
        }
    }

    if (impactTimer_ > 0.0) drawImpact(L, W);

    al_use_transform(&saved);

    // A spin leaves a cloud of tyre smoke where it happened (drawn without the car's rotation).
    if (spinTimer_ > 0.0) {
        const float k = static_cast<float>(1.0 - spinTimer_ / kSpinTime);
        const float a = std::min(1.0f, 4.0f * (1.0f - k));
        for (int i = 0; i < 5; ++i) {
            const float ang = static_cast<float>(i * 1.3 + k * 2.0);
            const float r = 2.0f + 6.0f * k;
            al_draw_filled_circle(static_cast<float>(p.x) + std::cos(ang) * r, static_cast<float>(p.y) + std::sin(ang) * r,
                                  2.0f + 3.5f * k, al_premul_rgba(215, 215, 215, static_cast<int>(120 * a)));
        }
    }
}

// Contact: a flash and sparks where the wheels touched, and bits of carbon flying off behind.
// Drawn in the car's own frame (x forward, y right).
void Car::drawImpact(float L, float W) const {
    const float k = static_cast<float>(1.0 - impactTimer_ / kImpactTime);  // 0 at the touch .. 1
    const float fade = 1.0f - k;
    // The attacker is hit at its front wheel, the defender at its rear wheel, on the side of the other car.
    const float px = contactClosing_ ? L * 0.28f : -L * 0.32f;
    const float side = static_cast<float>(contactSide_);
    const float py = side * W / 2;
    if (k < 0.25f) {
        al_draw_filled_circle(px, py, 1.2f + 6.0f * k, al_premul_rgba(255, 245, 200, static_cast<int>(230 * (1.0f - 4.0f * k))));
    }
    for (int i = 0; i < 9; ++i) {
        // Sparks fan out backwards (the car drives on, so they trail behind it)
        const float ang = static_cast<float>(kPi) + (-1.1f + 2.2f * i / 8.0f);
        const float dx = std::cos(ang), dy = std::sin(ang);
        const float r0 = 1.0f + 7.0f * k * (0.6f + 0.08f * i), r1 = r0 + 1.6f * fade;
        const ALLEGRO_COLOR c = i % 3 == 0 ? al_premul_rgba(255, 240, 150, static_cast<int>(255 * fade))
                                           : al_premul_rgba(255, 150, 40, static_cast<int>(235 * fade));
        al_draw_line(px + dx * r0, py + dy * r0, px + dx * r1, py + dy * r1, c, 0.35f);
    }
    for (int i = 0; i < 4; ++i) {
        // Carbon fibre bits
        const float bx = px - (3.0f + 2.5f * i) * k * 2.0f, by = py + side * (1.0f + 1.4f * i) * k * 1.6f;
        const float s = 0.35f + 0.1f * (i % 2);
        al_draw_filled_rectangle(bx - s, by - s, bx + s, by + s, al_premul_rgba(30, 30, 34, static_cast<int>(255 * fade)));
    }
}
