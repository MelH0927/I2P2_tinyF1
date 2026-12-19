#include "race/RadioSystem.h"

#include "car/Car.h"
#include "race/DuelSystem.h"
#include "race/RaceDirector.h"
#include "ui/Format.h"

namespace {

constexpr size_t kMaxMessages = 4;

}  // namespace

void RadioSystem::say(const std::string& text, Speaker speaker, double seconds) {
    messages_.push_front({text, seconds, speaker});
    new_.push_back(messages_.front());
    while (messages_.size() > kMaxMessages) messages_.pop_back();
}

std::vector<RadioMessage> RadioSystem::takeNew() {
    std::vector<RadioMessage> out;
    out.swap(new_);
    return out;
}

void RadioSystem::update(double dt) {
    for (RadioMessage& m : messages_) m.timeLeft -= dt;
    while (!messages_.empty() && messages_.back().timeLeft <= 0.0) messages_.pop_back();
}

void RadioSystem::watch(const Car& player, const RaceDirector& director) {
    if (!started_ && director.phase() == RaceDirector::Phase::Racing) {
        started_ = true;
        say("Lights out! Go, go, go!");
        // A two-lap race: the final lap has a closed pit lane, so the only stop is on lap 1
        // (the usual "last chance" call comes at the end of a lap, too late here).
        if (director.totalLaps() == 2) say("Two laps only: box this lap for the second compound.");
    }

    const PowerUnit& pu = player.powerUnit();
    // Warn together with the red PU lamp; warn again only after the risk has come well down.
    const double failure = pu.failureChancePerLap(player.team().reliability);
    if (!stressWarned_ && failure >= PowerUnit::kFailureWarning) {
        stressWarned_ = true;
        say("PU stress is critical. Go easy on the Boost.");
    } else if (stressWarned_ && failure < PowerUnit::kFailureWarning / 2.0) {
        stressWarned_ = false;
    }

    if (pu.powerCut() && !powerCutSaid_) {
        powerCutSaid_ = true;
        driverSays("I've got no battery!");
        say("It's flat. Harvesting until 10%.");
    } else if (!pu.powerCut()) {
        powerCutSaid_ = false;
    }

    // (Worn tyres: TeamOrders asks "box this lap?" with a Y / N answer.)

    if (player.pitStops() != pitStops_) {
        pitStops_ = player.pitStops();
        pitRequested_ = false;
        // The engineer grades the stop (2.0 s is the best crew on a perfect day).
        const double t = player.lastPitStopTime();
        const std::string time = fmt::format("%.2f", t) + " s";
        if (player.pitPenalty() >= 0.25) say("Slow stop, " + time + ". The crew isn't happy with you. Push now.");
        else if (t < 2.4) say("Great stop, " + time + "! Push now!");
        else if (t < 2.9) say("Good stop, " + time + ". Push now!");
        else if (t < 3.5) say("Bit of a slow stop, " + time + ". Push now.");
        else say("Slow stop, " + time + ". Push now.");
    } else if (player.pitRequested() != pitRequested_) {
        pitRequested_ = player.pitRequested();
        if (pitRequested_) {
            driverSays("Box this lap.");
            const Car* mate = player.teammate();
            if (mate != nullptr && (mate->pitRequested() || mate->pitPhase() == PitPhase::ToBox ||
                                    mate->pitPhase() == PitPhase::Stopped)) {
                say("Double stack with " + mate->driver().code + ". The second car in waits.");
            } else {
                say("Copy. Box, box. We're ready for you.");
            }
        } else if (player.pitLaneClosed()) {
            say("Too late, the pit lane is closed. Stay out.");
        } else {
            driverSays("Staying out.");
            say("Copy, stay out.");
        }
    }

    if (player.lapsCompleted() > lapsSeen_ && !player.finished()) {
        lapsSeen_ = player.lapsCompleted();
        const int position = director.positionOf(player);
        say("P" + std::to_string(position) + ", last lap " + fmt::lapTime(player.lastLap()));
        if (lapsSeen_ == director.totalLaps() - 2 && player.compoundsUsed() < 2 && !player.pitRequested()) {
            say("Box this lap! Last chance for the second compound.");
        }
        if (lapsSeen_ == director.totalLaps() - 1) {
            say("Final lap!");
            if (player.compoundsUsed() < 2 && !player.inPitLane()) say("No second compound. We'll be disqualified.");
        }
    }

    // Duel results (once each), damage, and the first time Overtake Mode is on offer.
    if (const Duel* duel = director.duels().duelFor(player);
        duel != nullptr && duel->outcome != DuelOutcome::Pending && duel->id != duelSeen_ && !player.retired() &&
        duel->kind != DuelKind::TeamOrder) {  // TeamOrders talks about team-order swaps itself
        duelSeen_ = duel->id;
        const bool attacking = duel->attacker == &player;
        const std::string rival = (attacking ? duel->defender : duel->attacker)->driver().code;
        switch (duel->outcome) {
            case DuelOutcome::Pass:
                if (duel->kind == DuelKind::Mistake) {
                    const std::string what = duel->spin ? "spun" : "locked up";
                    if (attacking) say(rival + " " + what + ", you're through. P" + std::to_string(director.positionOf(player)) + ".");
                    else say("You " + what + ". " + rival + " is through.");
                } else if (attacking) {
                    driverSays("Got him!");
                    say("Great move on " + rival + (duel->kind == DuelKind::Straight ? " down the straight" : "") + ". P" +
                        std::to_string(director.positionOf(player)) + ".");
                } else {
                    say(rival + " is through. Get him back.");
                }
                break;
            case DuelOutcome::Held:
                if (!attacking) say("Good defending, " + rival + " stays behind.");
                else if (duel->attack != Side::None) say(rival + " covered it. Go again at the next corner.");
                break;
            case DuelOutcome::Contact:
                driverSays("We touched! " + rival + " hit me!");
                break;
            case DuelOutcome::Pending:
                break;
        }
    }
    const int damage = static_cast<int>(player.damage());
    if (damage > damageSeen_ && !player.retired()) {
        say(damage == 2 ? "Heavy damage. Box this lap for a new front wing."
                        : "Light damage on the front wing. The car is OK, keep going.");
    }
    damageSeen_ = damage;
    if (player.overtakeAvailable() && !overtakeExplained_) {
        overtakeExplained_ = true;
        say("Overtake Mode available. Press R for extra energy.");
    }

    // Every DNF: the player's own first, then the rest of the field.
    retiredSaid_.resize(director.order().size(), false);
    for (const Car* car : director.order()) {
        if (!car->retired() || retiredSaid_[car->id()]) continue;
        retiredSaid_[car->id()] = true;
        const bool crash = car->retireCause() == RetireCause::Collision;
        if (car == &player) {
            if (crash) {
                driverSays("The car is broken. I can't continue.");
                say("Too much damage. Stop the car, we're out.");
            } else {
                driverSays("No power! I've lost the engine!");
                say("Power unit failure. Stop the car, we're out.");
            }
        } else {
            say(car->driver().code + " is out: " + (crash ? "crash damage." : "power unit failure."));
        }
    }

    if (player.finished() && !finishedSaid_) {
        finishedSaid_ = true;
        if (player.disqualified()) {
            say("We're disqualified. We never made the stop for a second compound.");
        } else {
            const int position = director.positionOf(player);
            say("Chequered flag! P" + std::to_string(position) + ".");
            driverSays(position <= 3 ? "Yes! What a race, thank you guys!" : "Thanks guys. We'll get them next time.");
        }
    }
}
