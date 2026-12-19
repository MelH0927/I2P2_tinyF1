#pragma once

#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "car/Car.h"

class Random;
class Track;

enum class DuelOutcome { Pending, Pass, Held, Contact };

// Where the duel is fought:
//   Corner:   into a braking zone (the classic dive down the inside)
//   Straight: in the slipstream on a straight, with a speed advantage (Monza style)
//   Mistake:  the car ahead spun or locked up: no duel, the car behind simply drives past
//   TeamOrder: the team told the slower teammate to let the faster one by
enum class DuelKind { Corner, Straight, Mistake, TeamOrder };

// One overtaking duel between two cars.
struct Duel {
    int id = 0;
    DuelKind kind = DuelKind::Corner;
    bool spin = false;         // Mistake: the defender spun (else it locked up)
    Car* attacker = nullptr;
    Car* defender = nullptr;
    int corner = -1;           // the corner it is fought for
    double window = 0.0;       // seconds to choose a side
    double timeLeft = 0.0;
    Side attack = Side::None;  // the line the attacker took
    Side cover = Side::None;   // the side the defender covered
    Side inside = Side::None;  // the inside of the corner
    DuelOutcome outcome = DuelOutcome::Pending;
    double shownFor = 0.0;     // seconds the result stays on the HUD
};

// Overtaking duels (see the proposal's "Overtaking and defending"):
//   - Corner:   within 1.0 s of the car ahead before a braking zone
//   - Straight: in the slipstream (0.6 s) on a straight and at least 4% faster
//               (tow, Overtake Mode, Boost, Deploy, a stronger engine...)
//   - both cars pick a side (the player with left / right, NPCs from their stats)
//   - a weighted dice roll decides: pass, held position, or contact
// A held attack can be tried again at the next straight or corner. After a pass the car that
// lost the place waits one corner before striking back, and after contact both cars do.
class DuelSystem {
public:
    static constexpr double kTriggerGap = 1.0;      // seconds behind the car ahead (corner duels)
    static constexpr double kMinAdvantage = 0.04;   // straight duels: this much faster on the straight

    void update(double dt, std::vector<std::unique_ptr<Car>>& cars, const Track& track, Random& rng,
                double raceTime, bool firstLap);
    // Demo mode: heavy contact damage puts an NPC car out more often.
    void setDemo(bool demo) { demo_ = demo; }

    // The player's current duel, or the last one while its result is on screen.
    const Duel* duelFor(const Car& car) const;
    bool inDuel(const Car& car) const { return busy(car); }

    // Team orders: `slower` moves over and `faster` drives past.
    void teamOrderPass(Car& faster, Car& slower);
    // Team orders: `attacker` may not attack `defender` (hold position) while this is on.
    void setNoAttack(const Car& attacker, const Car& defender, bool on);

    // Numbers for the --sim report.
    int started() const { return started_; }
    int passes() const { return passes_; }
    int contacts() const { return contacts_; }
    int straightPasses() const { return straightPasses_; }
    int mistakePasses() const { return mistakePasses_; }

private:
    bool canDuel(const Car& car) const;
    const Car* carAheadOnTrack(const Car& car, const std::vector<std::unique_ptr<Car>>& cars,
                               const Track& track) const;
    Car* carAheadToFight(const Car& attacker, const std::vector<std::unique_ptr<Car>>& cars,
                         const Track& track) const;
    static bool beingPassed(const Car& car, const std::vector<std::unique_ptr<Car>>& cars);
    bool resting(const Car& attacker, const Car& defender) const;
    void tryMistakePass(Car& attacker, const std::vector<std::unique_ptr<Car>>& cars, const Track& track);
    void tryStart(Car& attacker, const std::vector<std::unique_ptr<Car>>& cars, const Track& track);
    void open(DuelKind kind, Car& attacker, Car& defender, double window);
    void resolve(Duel& duel, Random& rng, bool firstLap);
    bool busy(const Car& car) const;

    std::vector<Duel> duels_;                    // pending ones and results still on screen
    std::map<int, int> restUntil_;               // car id -> may not attack before this corner count
    std::map<std::pair<int, int>, int> noRematch_;  // (attacker, defender) -> not before this count
    std::map<int, int> straightTried_;           // car id -> corner count of its last straight duel
    std::map<std::pair<int, int>, bool> noAttack_;  // (attacker, defender): hold position
    int nextId_ = 1;
    bool demo_ = false;
    int started_ = 0, passes_ = 0, contacts_ = 0, straightPasses_ = 0, mistakePasses_ = 0;
};
