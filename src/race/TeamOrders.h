#pragma once

#include <map>
#include <string>

#include "car/TyreSet.h"

class Car;
class RaceDirector;
class RadioSystem;
class Random;

// What the team asks the player on the radio (answered with Y / N).
enum class OrderKind { LetTeammateBy, HoldPosition, BoxNow };

struct TeamQuestion {
    OrderKind kind = OrderKind::BoxNow;
    double window = 8.0;      // seconds to answer
    double timeLeft = 8.0;
    Compound tyre = Compound::Medium;  // BoxNow: the compound the team wants
};

// Team orders and Team trust (0-100, starts at 50). Obeying an order raises trust,
// refusing or ignoring it lowers it.
//
// Who goes first when the two teammates meet depends on the team (data/teams.txt):
//   - lead driver: the team's lead driver, always
//   - Papaya rules (McLaren): the faster one
//   - random (Ferrari): whoever the pit wall picks, again every lap
// When the teammate goes first, the player is asked to let them through (teammate right behind)
// or to hold position (stuck behind them). When the player goes first, the team tells the
// teammate ahead to move over (the NPC usually obeys, sometimes ignores it).
//
// Trust changes:
//   - tyre choice: at 50 or above the player picks the compound at a stop; below, the team does
//   - pit stop time: below 50, the crew is slower, up to +1.5 s at 0 trust
//   - Papaya rules: being faster is not enough, the team moves the teammate over only at 70 or above
// The team also asks to box when the tyres are worn.
class TeamOrders {
public:
    static constexpr int kStartTrust = 50;
    static constexpr int kTyreChoiceTrust = 50;  // at or above: the player picks the tyres
    static constexpr int kSwapTrust = 70;        // at or above: the teammate is told to move over
    static constexpr double kMaxPitPenalty = 1.5;

    void update(double dt, Car& player, RaceDirector& director, RadioSystem& radio, Random& rng);
    void answer(bool yes, Car& player, RaceDirector& director, RadioSystem& radio);  // Y / N

    int trust() const { return trust_; }
    const TeamQuestion* question() const { return asking_ ? &question_ : nullptr; }
    // The last trust change (e.g. +12), shown next to the trust bar for a moment.
    int lastChange() const { return lastChange_; }
    double changeTimer() const { return changeTimer_; }
    double pitPenalty() const;

private:
    void ask(OrderKind kind, const std::string& text, RadioSystem& radio, Compound tyre = Compound::Medium);
    void resolve(bool obeyed, bool ignored, Car& player, RaceDirector& director, RadioSystem& radio);
    void changeTrust(int delta);
    enum class First { Player, Teammate, Neither };
    First whoGoesFirst(const Car& player, const Car& mate, Random& rng);
    bool teammateMovesOver(const Car& player, const Car& mate, Random& rng);  // for the player
    bool pairSettled(const Car& player) const;  // no new orders between the teammates for now
    void considerQuestions(double dt, Car& player, RaceDirector& director, RadioSystem& radio, Random& rng);
    void considerSwap(double dt, Car& player, RaceDirector& director, RadioSystem& radio, Random& rng);
    int lapsLeft(const Car& player, const RaceDirector& director) const;

    int trust_ = kStartTrust;
    int lastChange_ = 0;
    double changeTimer_ = 0.0;

    bool asking_ = false;
    TeamQuestion question_;
    double sinceQuestion_ = 0.0;           // no new question too soon after the last one
    std::map<OrderKind, int> askedOnLap_;  // the lap each kind was last asked on
    int boxAskedAtStops_ = -1;             // BoxNow: once per set of tyres...
    bool boxAskedAgain_ = false;           // ...plus a second time when they are really worn

    double behindMate_ = 0.0;              // seconds spent right behind the teammate
    int holdUntilLap_ = -1;                // hold position until this many laps are completed
    int swapAskedOnLap_ = -1;
    double swapDelay_ = -1.0;              // the teammate moves over after this (-1: no swap coming)
    bool swapObeys_ = false;
    int settledOnLap_ = -100;              // a swap / let-by / hold was carried out: it stands for a while
    int coinLap_ = -1;                     // random team orders: the lap the coin was tossed
    bool coinForPlayer_ = false;
};
