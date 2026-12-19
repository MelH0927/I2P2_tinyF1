#include "race/TeamOrders.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "car/Car.h"
#include "car/NPCController.h"
#include "core/Random.h"
#include "race/RaceDirector.h"
#include "race/RadioSystem.h"

namespace {

constexpr double kAnswerTime = 8.0;       // seconds to answer Y / N
constexpr double kQuestionGap = 20.0;     // seconds between two questions
constexpr double kFirstQuestionAt = 15.0; // nothing during the start
constexpr int kLapsBetweenSame = 2;       // the same order is not repeated for this many laps
constexpr double kCloseGap = 1.0;         // seconds: "right behind" / "right ahead"
constexpr double kHoldAfter = 4.0;        // seconds stuck behind the teammate before "hold position"
constexpr double kSwapDelay = 2.5;        // seconds for the teammate to react to the call
constexpr double kNpcObeys = 0.8;         // NPCs usually obey, sometimes ignore
constexpr double kBoxWear = 0.62;         // tyre wear for "box this lap?"
constexpr double kBoxWearAgain = 0.8;     // ...and a second time

// Trust changes: {obey, refuse or ignore}
constexpr int kLetByTrust[] = {12, -15};
constexpr int kHoldTrust[] = {8, -10};
constexpr int kBoxTrust[] = {6, -6};

bool racing(const Car& car) {
    return !car.outOfRace() && !car.finished() && !car.inPitLane();
}

// Metres from `car` forward to `other` (negative: other is behind), if they are close on track.
double gapTo(const Car& car, const Car& other) {
    return other.totalDistance() - car.totalDistance();
}

bool rightBehind(const Car& car, const Car& other) {
    const double d = gapTo(car, other);
    return d < 0.0 && -d <= std::max(car.speed(), 1.0) * kCloseGap;
}

bool rightAhead(const Car& car, const Car& other) {
    const double d = gapTo(car, other);
    return d > 0.0 && d <= std::max(car.speed(), 1.0) * kCloseGap;
}

// Why `a` is faster than `b` (empty: it is not clearly faster).
std::string fasterReason(const Car& a, const Car& b) {
    if (b.tyres().wear() - a.tyres().wear() > 0.15) return "fresher tyres";
    if (static_cast<int>(a.damage()) < static_cast<int>(b.damage())) return "less damage";
    if (a.lastLap() > 0.0 && b.lastLap() > 0.0 && a.lastLap() < b.lastLap() - 0.5) return "quicker lap times";
    return "";
}

// The teammate as a car we can give orders to.
Car* mutableTeammate(const Car& player, RaceDirector& director) {
    for (Car* car : director.order()) {
        if (car == player.teammate()) return car;
    }
    return nullptr;
}

}  // namespace

double TeamOrders::pitPenalty() const {
    return kMaxPitPenalty * std::clamp((kTyreChoiceTrust - trust_) / static_cast<double>(kTyreChoiceTrust), 0.0, 1.0);
}

int TeamOrders::lapsLeft(const Car& player, const RaceDirector& director) const {
    return director.totalLaps() - player.lapsCompleted() - director.lapsBehindLeader(player);
}

void TeamOrders::changeTrust(int delta) {
    trust_ = std::clamp(trust_ + delta, 0, 100);
    lastChange_ = delta;
    changeTimer_ = 3.0;
}

void TeamOrders::update(double dt, Car& player, RaceDirector& director, RadioSystem& radio, Random& rng) {
    changeTimer_ = std::max(0.0, changeTimer_ - dt);
    sinceQuestion_ += dt;
    Car* mate = mutableTeammate(player, director);

    if (player.outOfRace() || player.finished()) {
        asking_ = false;
        return;
    }

    // What trust changes, every tick.
    const bool locked = trust_ < kTyreChoiceTrust;
    player.setTyreChoiceLocked(locked);
    player.setPitPenalty(pitPenalty());
    if (locked && (player.pitRequested() || player.pitPhase() == PitPhase::ToBox)) {
        const Compound choice = NPCController::chooseCompound(player, lapsLeft(player, director), director.totalLaps());
        if (player.pitTyre() != choice) player.selectPitTyre(choice);
    }

    // Hold position ends after the next lap (or when the teammate is gone).
    if (holdUntilLap_ >= 0 && (player.lapsCompleted() > holdUntilLap_ || mate == nullptr || mate->outOfRace())) {
        if (mate != nullptr) director.duels().setNoAttack(player, *mate, false);
        holdUntilLap_ = -1;
        settledOnLap_ = player.lapsCompleted() - 1;  // one quiet lap before the next order
        if (mate != nullptr && !mate->outOfRace()) radio.say("You're free to race " + mate->driver().code + ".");
    }

    // A question waiting for Y / N.
    if (asking_) {
        question_.timeLeft -= dt;
        if (question_.timeLeft <= 0.0) resolve(false, true, player, director, radio);
        return;
    }
    if (director.phase() != RaceDirector::Phase::Racing || director.raceTime() < kFirstQuestionAt) return;

    considerSwap(dt, player, director, radio, rng);
    considerQuestions(dt, player, director, radio, rng);
}

TeamOrders::First TeamOrders::whoGoesFirst(const Car& player, const Car& mate, Random& rng) {
    const Team& team = player.team();
    switch (team.orders) {
        case OrderPolicy::LeadDriver:
            return team.leadDriver == player.driver().code ? First::Player : First::Teammate;
        case OrderPolicy::Papaya:
            if (!fasterReason(player, mate).empty()) return First::Player;
            if (!fasterReason(mate, player).empty()) return First::Teammate;
            return First::Neither;
        case OrderPolicy::Random:
            if (coinLap_ != player.lapsCompleted()) {  // a new lap, a new decision
                coinLap_ = player.lapsCompleted();
                coinForPlayer_ = rng.chance(0.5);
            }
            return coinForPlayer_ ? First::Player : First::Teammate;
    }
    return First::Neither;
}

// After a swap, a let-by or a hold, the order stands for two laps (no flip-flopping orders).
bool TeamOrders::pairSettled(const Car& player) const {
    return holdUntilLap_ >= 0 || player.lapsCompleted() - settledOnLap_ < kLapsBetweenSame;
}

// Does the team tell the teammate ahead to let the player through?
bool TeamOrders::teammateMovesOver(const Car& player, const Car& mate, Random& rng) {
    if (whoGoesFirst(player, mate, rng) != First::Player) return false;
    return player.team().orders != OrderPolicy::Papaya || trust_ >= kSwapTrust;
}

// High trust: the team tells the slower teammate ahead to let the player through.
void TeamOrders::considerSwap(double dt, Car& player, RaceDirector& director, RadioSystem& radio, Random& rng) {
    Car* mate = mutableTeammate(player, director);
    if (mate == nullptr) return;

    if (swapDelay_ >= 0.0) {
        swapDelay_ -= dt;
        if (swapDelay_ > 0.0) return;
        swapDelay_ = -1.0;
        const bool stillThere = racing(*mate) && racing(player) && rightAhead(player, *mate);
        if (!stillThere) return;
        if (swapObeys_ && !director.duels().inDuel(player) && !director.duels().inDuel(*mate)) {
            director.duels().teamOrderPass(player, *mate);
            settledOnLap_ = player.lapsCompleted();
        } else if (!swapObeys_) {
            radio.say(mate->driver().code + " is ignoring the call. Sorry, you'll have to pass.");
        }
        return;
    }

    const int lap = player.lapsCompleted();
    if (!racing(player) || !racing(*mate) || !rightAhead(player, *mate) || pairSettled(player)) return;
    if (swapAskedOnLap_ >= 0 && lap - swapAskedOnLap_ < kLapsBetweenSame) return;
    if (!teammateMovesOver(player, *mate, rng)) return;
    swapAskedOnLap_ = lap;
    swapObeys_ = rng.chance(kNpcObeys);
    swapDelay_ = kSwapDelay;
    const std::string code = mate->driver().code;
    switch (player.team().orders) {
        case OrderPolicy::LeadDriver:
            radio.say("You're the lead car. We've asked " + code + " to let you through.");
            break;
        case OrderPolicy::Papaya:
            radio.say("Papaya rules: you're faster. We've asked " + code + " to let you through.");
            break;
        case OrderPolicy::Random:
            radio.say("Plan F. We've asked " + code + " to let you through.");
            break;
    }
}

void TeamOrders::considerQuestions(double dt, Car& player, RaceDirector& director, RadioSystem& radio, Random& rng) {
    const Car* mate = player.teammate();
    const int lap = player.lapsCompleted();
    const auto recently = [&](OrderKind kind) {
        const auto it = askedOnLap_.find(kind);
        return it != askedOnLap_.end() && lap - it->second < kLapsBetweenSame;
    };
    const bool mateRacing = mate != nullptr && racing(*mate) && racing(player);

    // Stuck right behind the teammate: count the time (for "hold position").
    if (mateRacing && rightAhead(player, *mate)) behindMate_ += dt;
    else behindMate_ = 0.0;

    if (sinceQuestion_ < kQuestionGap) return;

    const OrderPolicy policy = player.team().orders;
    const std::string code = mate != nullptr ? mate->driver().code : "";

    // 1. The teammate right behind goes first: let them through?
    const bool settled = pairSettled(player);
    if (mateRacing && !settled && rightBehind(player, *mate) && !recently(OrderKind::LetTeammateBy) &&
        whoGoesFirst(player, *mate, rng) == First::Teammate) {
        std::string text;
        switch (policy) {
            case OrderPolicy::LeadDriver:
                text = code + " is the lead car. Let " + code + " through?";
                break;
            case OrderPolicy::Papaya:
                text = "Papaya rules: " + code + " is faster, " + fasterReason(*mate, player) + ". Let " + code +
                       " through?";
                break;
            case OrderPolicy::Random:
                text = "We are checking... Let " + code + " through?";
                break;
        }
        ask(OrderKind::LetTeammateBy, text, radio);
        return;
    }

    // 2. Stuck behind the teammate and the team won't move them over: hold position?
    if (mateRacing && !settled && behindMate_ >= kHoldAfter && swapDelay_ < 0.0 &&
        !teammateMovesOver(player, *mate, rng) && !recently(OrderKind::HoldPosition)) {
        std::string text;
        switch (policy) {
            case OrderPolicy::LeadDriver:
                text = "Hold position behind " + code + ", the lead car, until the end of next lap. Copy?";
                break;
            case OrderPolicy::Papaya:
                text = "Hold position behind " + code + " until the end of next lap. Copy?";
                break;
            case OrderPolicy::Random:
                text = "Hold position behind " + code + " until the end of next lap. Don't ask why. Copy?";
                break;
        }
        ask(OrderKind::HoldPosition, text, radio);
        return;
    }

    // 3. Worn tyres: box this lap?
    const double wear = player.tyres().wear();
    const bool firstCall = wear > kBoxWear && boxAskedAtStops_ != player.pitStops();
    const bool secondCall = wear > kBoxWearAgain && !boxAskedAgain_;
    const int left = lapsLeft(player, director);
    const bool worthIt = player.compoundsUsed() < 2 || left >= 3;
    if ((firstCall || secondCall) && worthIt && !player.pitRequested() && !player.inPitLane() &&
        !player.pitLaneClosed()) {
        if (firstCall) {
            boxAskedAtStops_ = player.pitStops();
            boxAskedAgain_ = false;
        } else {
            boxAskedAgain_ = true;
        }
        const Compound tyre = NPCController::chooseCompound(player, left, director.totalLaps());
        std::string name = compoundName(tyre);
        for (char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        ask(OrderKind::BoxNow, "The tyres are gone. Box this lap for " + name + "s?", radio, tyre);
    }
}

void TeamOrders::ask(OrderKind kind, const std::string& text, RadioSystem& radio, Compound tyre) {
    asking_ = true;
    question_.kind = kind;
    question_.window = kAnswerTime;
    question_.timeLeft = kAnswerTime;
    question_.tyre = tyre;
    sinceQuestion_ = 0.0;
    radio.say(text, Speaker::Engineer, kAnswerTime + 1.0);  // stays on the card until answered
}

void TeamOrders::answer(bool yes, Car& player, RaceDirector& director, RadioSystem& radio) {
    if (!asking_) return;
    resolve(yes, false, player, director, radio);
}

void TeamOrders::resolve(bool obeyed, bool ignored, Car& player, RaceDirector& director, RadioSystem& radio) {
    asking_ = false;
    askedOnLap_[question_.kind] = player.lapsCompleted();
    Car* mate = mutableTeammate(player, director);
    const std::string code = mate != nullptr ? mate->driver().code : "your teammate";
    if (ignored) radio.say("No answer. We'll take that as a no.");

    switch (question_.kind) {
        case OrderKind::LetTeammateBy:
            changeTrust(kLetByTrust[obeyed ? 0 : 1]);
            if (obeyed) {
                radio.driverSays("Copy, letting " + code + " by.");
                if (mate != nullptr && racing(*mate) && racing(player) && gapTo(player, *mate) < 0.0 &&
                    gapTo(player, *mate) > -80.0 && !director.duels().inDuel(player) && !director.duels().inDuel(*mate)) {
                    director.duels().teamOrderPass(*mate, player);
                }
                // ...and stay behind until the end of the next lap.
                settledOnLap_ = player.lapsCompleted();
                if (mate != nullptr) {
                    holdUntilLap_ = player.lapsCompleted() + 1;
                    director.duels().setNoAttack(player, *mate, true);
                }
            } else if (!ignored) {
                radio.driverSays("No. I'm staying ahead.");
                radio.say("Understood. The team won't forget that.");
            }
            break;
        case OrderKind::HoldPosition:
            changeTrust(kHoldTrust[obeyed ? 0 : 1]);
            if (obeyed) {
                radio.driverSays("Copy, holding position.");
                settledOnLap_ = player.lapsCompleted();
                if (mate != nullptr) {
                    holdUntilLap_ = player.lapsCompleted() + 1;
                    director.duels().setNoAttack(player, *mate, true);
                }
            } else if (!ignored) {
                radio.driverSays("Negative. I'm going for it.");
                radio.say("Copy. Noted.");
            }
            break;
        case OrderKind::BoxNow:
            changeTrust(kBoxTrust[obeyed ? 0 : 1]);
            if (obeyed) {
                if (!player.pitRequested()) player.togglePitRequest();  // the radio answers "Box, box"
                player.selectPitTyre(question_.tyre);
            } else if (!ignored) {
                radio.driverSays("No, staying out.");
                radio.say("Copy, stay out.");
            }
            break;
    }
}
