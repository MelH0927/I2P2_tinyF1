#include "race/DuelSystem.h"

#include <algorithm>

#include "core/Random.h"
#include "race/RaceContext.h"
#include "track/Track.h"

namespace {

// Timing of corner duels, as the attacker's time to its braking marker (s). The brake cue
// appears at 1.6 s, so the side is chosen before the player has to think about braking.
constexpr double kPromptLead = 4.8;        // a corner duel can start this long before the marker
constexpr double kDecideAt = 2.3;          // ...and is decided by this point (up to 2.5 s to choose)
constexpr double kPlayerMinWindow = 1.5;   // less time than this for the player: no duel here
constexpr double kNpcMinWindow = 0.6;      // NPCs react faster
// Straight duels: decided early enough to finish the pass before the braking zone.
constexpr double kStraightDecideAt = 5.5;
constexpr double kPlayerStraightWindow = 2.5;
constexpr double kNpcStraightWindow = 1.0;
constexpr double kResultTime = 2.0;        // seconds the result stays on the HUD

// The dice roll (corners)
constexpr double kPassUncovered = 0.50;  // the defender covered the other side
constexpr double kPassCovered = 0.15;    // the defender covered the attacker's side
constexpr double kInsideBonus = 0.05;    // the inside line is shorter
constexpr double kPerStatPoint = 0.035;  // Attack minus Defense
constexpr double kEnergyBonus = 0.12;    // Boost or Overtake Mode
constexpr double kPerBatteryPoint = 0.002;
constexpr double kPerTyreWear = 0.5;     // tyre wear difference (0..1)
constexpr double kDamagePenalty[] = {0.0, 0.05, 0.12};  // None, Light, Heavy
constexpr double kContactCovered = 0.05;    // both went for the same piece of track
constexpr double kContactUncovered = 0.015;
constexpr double kFirstLapContact = 1.5;    // lap 1 is busier
constexpr double kHeavyDamageChance = 0.25;
constexpr double kRetireAfterHeavy = 0.10;  // a heavy hit ends the race this often
// The dice roll (straights): the speed advantage counts instead of the energy terms.
constexpr double kStraightUncovered = 0.40;
constexpr double kStraightCovered = 0.12;
constexpr double kPerAdvantage = 4.0;       // +4% pass chance per 1% of extra speed above the minimum
constexpr double kStraightInside = 0.03;    // the inside for the next corner
constexpr double kStraightContactCovered = 0.03;
constexpr double kStraightContactUncovered = 0.01;
// Passing a car that spun or locked up
constexpr double kMistakeRange = 45.0;      // metres behind it
constexpr double kMistakePassTime = 1.2;    // seconds to get by
constexpr double kCornerPassTime = 1.6;
constexpr double kStraightPassTime = 2.5;   // a drag past on the straight takes longer
// Rest: in corner counts (a car's count goes up by one at every corner exit)
constexpr int kRematchRest = 2;   // after a pass, the car that lost the place waits one corner
constexpr int kContactRest = 2;   // after contact, both cars wait one corner

bool racing(const Car& car) {
    return !car.outOfRace() && !car.finished() && !car.inPitLane();
}

Side otherSide(Side side) {
    return side == Side::Left ? Side::Right : Side::Left;
}

double damagePenalty(const Car& car) {
    return kDamagePenalty[static_cast<int>(car.damage())];
}

}  // namespace

bool DuelSystem::canDuel(const Car& car) const {
    return racing(car) && !car.spinning() && car.cornerPhase() == CornerPhase::Approach;
}

bool DuelSystem::busy(const Car& car) const {
    return std::any_of(duels_.begin(), duels_.end(), [&car](const Duel& d) {
        return d.outcome == DuelOutcome::Pending && (d.attacker == &car || d.defender == &car);
    });
}

// The nearest car ahead on track that this car is racing (not one it is lapping).
const Car* DuelSystem::carAheadOnTrack(const Car& car, const std::vector<std::unique_ptr<Car>>& cars,
                                       const Track& track) const {
    const Car* best = nullptr;
    double bestGap = 0.0;
    for (const auto& other : cars) {
        if (other.get() == &car || !racing(*other) || other->totalDistance() <= car.totalDistance()) continue;
        const double gap = track.wrap(other->totalDistance() - car.totalDistance());
        if (best == nullptr || gap < bestGap) {
            best = other.get();
            bestGap = gap;
        }
    }
    return best;
}

// The car ahead, as a non-const pointer (it is one of `cars`).
Car* DuelSystem::carAheadToFight(const Car& attacker, const std::vector<std::unique_ptr<Car>>& cars,
                                 const Track& track) const {
    const Car* ahead = carAheadOnTrack(attacker, cars, track);
    for (const auto& car : cars) {
        if (car.get() == ahead) return car.get();
    }
    return nullptr;
}

// Someone has won a duel against this car and is still going by.
bool DuelSystem::beingPassed(const Car& car, const std::vector<std::unique_ptr<Car>>& cars) {
    return std::any_of(cars.begin(), cars.end(), [&car](const auto& other) { return other->passing(car); });
}

bool DuelSystem::resting(const Car& attacker, const Car& defender) const {
    const int count = attacker.cornersPassed();
    const auto rest = restUntil_.find(attacker.id());
    if (rest != restUntil_.end() && count < rest->second) return true;
    const auto rematch = noRematch_.find({attacker.id(), defender.id()});
    return rematch != noRematch_.end() && count < rematch->second;
}

void DuelSystem::update(double dt, std::vector<std::unique_ptr<Car>>& cars, const Track& track, Random& rng,
                        double /*raceTime*/, bool firstLap) {
    // Pending duels count down; a car that pits, spins or drops out calls the duel off.
    for (Duel& d : duels_) {
        if (d.outcome != DuelOutcome::Pending) {
            d.shownFor -= dt;
            continue;
        }
        if (!racing(*d.attacker) || !racing(*d.defender) || d.attacker->spinning() || d.defender->spinning()) {
            d.attacker->closeDuel();
            d.defender->closeDuel();
            d.outcome = DuelOutcome::Held;
            d.shownFor = 0.0;
            continue;
        }
        d.timeLeft -= dt;
        if (d.timeLeft <= 0.0) resolve(d, rng, firstLap);
    }
    duels_.erase(std::remove_if(duels_.begin(), duels_.end(),
                                [](const Duel& d) { return d.outcome != DuelOutcome::Pending && d.shownFor <= 0.0; }),
                 duels_.end());

    // A car that spun or locked up is simply driven past.
    for (auto& car : cars) tryMistakePass(*car, cars, track);

    // New duels, from the front of each pack backwards, so a car that is defending
    // is not also attacking. The player's own attack is looked at first.
    std::vector<Car*> order;
    for (auto& car : cars) {
        if (canDuel(*car) && !busy(*car)) order.push_back(car.get());
    }
    std::sort(order.begin(), order.end(), [](const Car* a, const Car* b) {
        if (a->isPlayer() != b->isPlayer()) return a->isPlayer();
        return a->totalDistance() > b->totalDistance();
    });
    for (Car* car : order) {
        if (!busy(*car)) tryStart(*car, cars, track);
    }
}

void DuelSystem::tryMistakePass(Car& attacker, const std::vector<std::unique_ptr<Car>>& cars, const Track& track) {
    if (!racing(attacker) || attacker.spinning() || attacker.lockedUp() || busy(attacker)) return;
    if (beingPassed(attacker, cars)) return;  // the car passing it goes first
    Car* ahead = carAheadToFight(attacker, cars, track);
    if (ahead == nullptr || attacker.passing(*ahead) || busy(*ahead)) return;
    if (!ahead->spinning() && !ahead->lockedUp()) return;
    if (track.wrap(ahead->totalDistance() - attacker.totalDistance()) > kMistakeRange) return;

    // Go by on the side the stricken car is not on.
    const Side side = ahead->lateral() >= 0.0 ? Side::Left : Side::Right;
    attacker.startPass(*ahead, side, kMistakePassTime);

    Duel d;
    d.id = nextId_++;
    d.kind = DuelKind::Mistake;
    d.spin = ahead->spinning();
    d.attacker = &attacker;
    d.defender = ahead;
    d.corner = attacker.cornerIndex();
    d.attack = side;
    d.outcome = DuelOutcome::Pass;
    d.shownFor = kResultTime;
    duels_.push_back(d);
    ++mistakePasses_;
}

void DuelSystem::tryStart(Car& attacker, const std::vector<std::unique_ptr<Car>>& cars, const Track& track) {
    if (track.corners().empty()) return;
    Car* ahead = carAheadToFight(attacker, cars, track);
    if (ahead == nullptr || !canDuel(*ahead) || busy(*ahead) || attacker.passing(*ahead)) return;
    // A won pass finishes first: the car losing the place cannot attack the car ahead meanwhile
    // (it would pull away and leave the winner stuck behind that car), and a car still going
    // by someone cannot be attacked.
    if (beingPassed(attacker, cars) || ahead->passingSomeone()) return;
    if (ahead->cornerIndex() != attacker.cornerIndex()) return;  // not on the same straight
    if (resting(attacker, *ahead)) return;
    if (noAttack_.count({attacker.id(), ahead->id()})) return;  // team orders: hold position

    const bool player = attacker.isPlayer() || ahead->isPlayer();
    const double t = attacker.timeToMarker();
    const double metres = track.wrap(ahead->totalDistance() - attacker.totalDistance());

    // Corner duel: close enough before the braking zone.
    const double minWindow = player ? kPlayerMinWindow : kNpcMinWindow;
    if (t <= kPromptLead && t >= kDecideAt + minWindow) {
        if (metres / std::max(attacker.speed(), 1.0) > kTriggerGap) return;
        open(DuelKind::Corner, attacker, *ahead, t - kDecideAt);
        return;
    }

    // Straight duel: in the slipstream with enough of a speed advantage, once per straight.
    const double window = player ? kPlayerStraightWindow : kNpcStraightWindow;
    if (t < kStraightDecideAt + window || !attacker.inSlipstream()) return;
    const auto tried = straightTried_.find(attacker.id());
    if (tried != straightTried_.end() && tried->second == attacker.cornersPassed()) return;
    const double advantage = attacker.straightPace() / std::max(ahead->straightPace(), 1.0) - 1.0;
    if (advantage < kMinAdvantage) return;
    straightTried_[attacker.id()] = attacker.cornersPassed();
    open(DuelKind::Straight, attacker, *ahead, window);
}

void DuelSystem::open(DuelKind kind, Car& attacker, Car& defender, double window) {
    Duel d;
    d.id = nextId_++;
    d.kind = kind;
    d.attacker = &attacker;
    d.defender = &defender;
    d.corner = attacker.cornerIndex();
    d.window = window;
    d.timeLeft = window;
    d.inside = attacker.currentCorner().turn > 0 ? Side::Right : Side::Left;
    duels_.push_back(d);
    attacker.openDuel(DuelRole::Attacker);
    defender.openDuel(DuelRole::Defender);
    ++started_;
}

void DuelSystem::resolve(Duel& d, Random& rng, bool firstLap) {
    Car& a = *d.attacker;
    Car& def = *d.defender;
    d.attack = a.duelSide();
    d.cover = def.duelSide();
    d.shownFor = kResultTime;
    a.closeDuel();
    def.closeDuel();

    // The attacker did not pick a line: no attempt, nothing happens.
    if (d.attack == Side::None) {
        d.outcome = DuelOutcome::Held;
        return;
    }

    const bool straight = d.kind == DuelKind::Straight;
    const bool covered = d.cover == d.attack;
    double pass;
    if (straight) {
        const double advantage = a.straightPace() / std::max(def.straightPace(), 1.0) - 1.0;
        pass = covered ? kStraightCovered : kStraightUncovered;
        pass += kPerAdvantage * (advantage - kMinAdvantage);
        if (d.attack == d.inside) pass += kStraightInside;
    } else {
        pass = covered ? kPassCovered : kPassUncovered;
        if (d.attack == d.inside) pass += kInsideBonus;
        if (a.powerUnit().boosting()) pass += kEnergyBonus;
        if (a.overtakeActive()) pass += kEnergyBonus;
        if (def.powerUnit().boosting()) pass -= kEnergyBonus;
        pass += kPerBatteryPoint * (a.powerUnit().battery() - def.powerUnit().battery());
    }
    pass += kPerStatPoint * (a.driver().attack - def.driver().defense);
    pass += kPerTyreWear * (def.tyres().wear() - a.tyres().wear());
    pass += damagePenalty(def) - damagePenalty(a);
    pass = std::clamp(pass, 0.05, 0.85);

    // Careful drivers touch less.
    const double care = 1.3 - 0.06 * (a.driver().consistency + def.driver().consistency) / 2.0;
    const double base = straight ? (covered ? kStraightContactCovered : kStraightContactUncovered)
                                 : (covered ? kContactCovered : kContactUncovered);
    const double contact = base * (firstLap ? kFirstLapContact : 1.0) * care;

    const int count = a.cornersPassed();
    const double roll = rng.uniform(0.0, 1.0);
    if (roll < contact) {
        d.outcome = DuelOutcome::Contact;
        ++contacts_;
        restUntil_[a.id()] = count + kContactRest;
        restUntil_[def.id()] = def.cornersPassed() + kContactRest;
        // Who gets hurt: both cars half the time, otherwise one of them.
        const double who = rng.uniform(0.0, 1.0);
        Damage damage[2] = {Damage::None, Damage::None};
        bool out[2] = {false, false};
        Car* pair[2] = {&a, &def};
        for (int i = 0; i < 2; ++i) {
            const bool hit = who < 0.5 || (who < 0.75 ? i == 0 : i == 1);
            if (!hit) continue;
            const bool heavy = rng.chance(kHeavyDamageChance);
            damage[i] = heavy ? Damage::Heavy : Damage::Light;
            const bool demoNpc = demo_ && !pair[i]->isPlayer();
            out[i] = heavy && rng.chance(demoNpc ? kDemoRetireAfterHeavy : kRetireAfterHeavy);
        }
        // Shown on track: the attacker runs up beside the defender on its line, the defender
        // squeezes across, they touch; the damage is taken at the touch.
        const double s = sideSign(d.attack == Side::None ? Side::Right : d.attack);
        pair[0]->startContact(*pair[1], -s, true, damage[0], out[0]);
        pair[1]->startContact(*pair[0], s, false, damage[1], out[1]);
    } else if (roll < contact + pass) {
        d.outcome = DuelOutcome::Pass;
        ++passes_;
        if (straight) ++straightPasses_;
        noRematch_[{def.id(), a.id()}] = def.cornersPassed() + kRematchRest;
        a.startPass(def, d.attack, straight ? kStraightPassTime : kCornerPassTime);
        if (straight) def.giveWay(sideSign(otherSide(d.attack)));  // squeezed over, no time lost
        else def.losePlace(otherSide(d.attack));                  // compromised corner
    } else {
        d.outcome = DuelOutcome::Held;
        if (!straight) a.loseDuelTime();  // a held attack can be tried again at the next chance
    }
}

void DuelSystem::teamOrderPass(Car& faster, Car& slower) {
    const Side side = slower.lateral() >= 0.0 ? Side::Left : Side::Right;
    slower.giveWay(sideSign(side) * -1.0);
    faster.startPass(slower, side, kStraightPassTime);
    noRematch_[{slower.id(), faster.id()}] = slower.cornersPassed() + kRematchRest;

    Duel d;
    d.id = nextId_++;
    d.kind = DuelKind::TeamOrder;
    d.attacker = &faster;
    d.defender = &slower;
    d.corner = faster.cornerIndex();
    d.attack = side;
    d.outcome = DuelOutcome::Pass;
    d.shownFor = kResultTime;
    duels_.push_back(d);
}

void DuelSystem::setNoAttack(const Car& attacker, const Car& defender, bool on) {
    const auto key = std::make_pair(attacker.id(), defender.id());
    if (on) noAttack_[key] = true;
    else noAttack_.erase(key);
}

const Duel* DuelSystem::duelFor(const Car& car) const {
    for (auto it = duels_.rbegin(); it != duels_.rend(); ++it) {
        if (it->attacker == &car || it->defender == &car) return &*it;
    }
    return nullptr;
}
