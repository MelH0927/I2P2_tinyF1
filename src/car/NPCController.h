#pragma once

#include "car/BrakeModel.h"
#include "car/Controller.h"
#include "car/TyreSet.h"

// Drives an NPC car from its driver's stats, fixed rules and dice rolls.
// Each decision has a best action; Consistency, Attack and Defense decide how
// often the NPC takes it. Mistakes cost the NPC exactly what they cost the player.
class NPCController : public Controller {
public:
    void think(Car& car, const RaceContext& ctx, double dt) override;

    // The team's tyre choice for a stop now: the softest compound that lasts to the flag
    // (and a different one if the car still needs its second compound). Also used for the
    // player when Team trust is too low to choose.
    static Compound chooseCompound(const Car& car, int lapsLeft, int totalLaps);

private:
    enum class StraightModePlan { OnTime, Late, Early };

    void planBraking(Car& car, const RaceContext& ctx);
    void planStraightMode(Car& car, const RaceContext& ctx, double dt);
    void chooseEnergyMode(Car& car, const RaceContext& ctx);
    void considerBoost(Car& car, const RaceContext& ctx, double dt);
    void considerPitStop(Car& car, const RaceContext& ctx);
    void chooseDuelSide(Car& car, const RaceContext& ctx, double dt);
    void considerOvertakeMode(Car& car, const RaceContext& ctx, double dt);

    // braking
    bool brakePlanned_ = false;
    double plannedPressTime_ = 0.0;

    // Straight Mode
    int smZone_ = -1;
    StraightModePlan smPlan_ = StraightModePlan::OnTime;
    bool smDone_ = false;
    double smDelay_ = 0.0;
    double smTimer_ = 0.0;

    // Boost
    double boostCooldown_ = 0.0;
    double boostCheckTimer_ = 0.0;

    // duels
    double duelReaction_ = -1.0;  // seconds until the NPC commits to a side (-1: no duel)

    // pit stops
    double pitThreshold_ = -1.0;  // tyre wear at which this NPC wants to stop
    int stopsSeen_ = 0;
};
