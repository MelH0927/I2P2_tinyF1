#pragma once

#include <memory>

#include "car/Aero.h"
#include "car/BrakeModel.h"
#include "car/PowerUnit.h"
#include "car/TyreSet.h"
#include "data/Driver.h"
#include "data/Team.h"
#include "track/Track.h"

class Controller;
class Random;
struct RaceContext;

enum class CornerPhase { Approach, Braking, Cornering };
enum class Damage { None, Light, Heavy };
enum class PitPhase { None, ToBox, Stopped, Leaving };
enum class DuelRole { None, Attacker, Defender };
enum class Side { None, Left, Right };            // left / right of the car, as seen on screen
enum class RetireCause { PowerUnit, Collision };

// +1 for Right, -1 for Left: sideways positions use "+ = right of the racing line".
inline double sideSign(Side side) { return side == Side::Right ? 1.0 : side == Side::Left ? -1.0 : 0.0; }

// One race car. The same class is used for the player and for all NPCs:
// a Controller decides which actions to take, the Car applies the rules.
//
// Speed model (rule based, not physics). Every tick the car moves toward
//   target = segment speed x pace x tyre grip x damage x aero x energy
class Car {
public:
    static constexpr double kStraightModeEarlyWindow = 80.0;  // m before a zone: opening here may spin
    static constexpr double kMinGap = 7.5;          // m to the car ahead: cars never drive through each other
    static constexpr double kOvertakeGap = 1.0;     // s behind the car ahead at the detection line
    static constexpr double kOvertakeCharge = 20.0; // battery % that Overtake Mode adds, once
    static constexpr double kOvertakeSpeed = 1.02;  // ...and +2% top speed until the next braking zone
    static constexpr double kSlipstreamGap = 0.6;   // s behind a car on a straight: in its tow
    static constexpr double kSlipstreamTow = 1.02;  // less drag in the tow

    Car(int id, const Driver& driver, const Team& team, int teamIndex, const Track& track,
        std::unique_ptr<Controller> controller, std::unique_ptr<BrakeModel> brakeModel,
        Compound startingTyre);
    ~Car();

    Car(const Car&) = delete;
    Car& operator=(const Car&) = delete;

    void placeOnGrid(double totalDistance, double lateral);
    void update(double dt, const RaceContext& ctx);
    void draw() const;

    // ----- Actions: the Controller decides when to call these -----
    void pressBrake();
    void pressStraightMode(Random& rng);
    void cycleEnergyMode();
    void setEnergyMode(EnergyMode mode);
    void pressBoost();
    void togglePitRequest();
    void selectPitTyre(Compound compound);
    void cyclePitTyre(int direction);
    // ENTER: the tyre choice is final for this stop; LEFT / RIGHT no longer change it
    // (so a late duel key cannot change the tyres by accident).
    void confirmPitTyre();
    // Team trust (player only): below 50 the team picks the tyres, and low trust slows the crew.
    void setTyreChoiceLocked(bool locked) { tyreChoiceLocked_ = locked; }
    void setPitPenalty(double seconds) { pitPenalty_ = seconds; }
    double pitPenalty() const { return pitPenalty_; }
    void pressOvertake();                 // R: Overtake Mode, when it is available this lap
    void chooseDuelSide(Side side);       // left / right while a duel prompt is open

    // ----- Called by the DuelSystem -----
    void openDuel(DuelRole role);
    void closeDuel();
    // Won the duel (or the car ahead made a mistake): drive past `defender` on `side`,
    // taking about `duration` seconds to clear it.
    void startPass(const Car& defender, Side side, double duration);
    void losePlace(Side side);            // lost the duel as defender: compromised line on `side`
    void loseDuelTime();                  // the attack failed: a slower corner behind the defender
    // Contact in a duel: speed lost, damage (Light / Heavy); a heavy hit may end the race.
    void takeContact(Damage damage, bool retireNow, double raceTime);
    // A duel ended in contact, shown on track: the attacker (closingIn) runs up to `other`
    // and the defender squeezes over until they touch wheel to wheel; then sparks, both cars
    // twitch and bounce apart, and the damage (None = this car is not hurt) is taken.
    // side: +1 when `other` is to this car's right, -1 to its left.
    void startContact(Car& other, double side, bool closingIn, Damage damage, bool retireNow);

    // ----- Called by the RaceDirector: cars cannot drive through each other -----
    // The car this one is racing directly behind, `gap` metres up the track (nullptr: none).
    // Set before each tick; the car then never drives into it.
    void setCarAhead(const Car* ahead, double gap);
    // Safety net after the tick: if still too close (e.g. merging from the pit lane), drop back.
    void keepBehind(const Car& ahead, double gap);
    void giveWay(double side);                           // being lapped: move over to this side
    void setTeammate(const Car* teammate) { teammate_ = teammate; }  // shares the pit box (double stack)

    // ----- Called by the RaceDirector -----
    void startLapClock(double raceTime);
    void completeLap(double raceTime);
    void finishRace(int place, double raceTime);
    void disqualify() { disqualified_ = true; }  // finished without using two compounds

    // ----- Identity -----
    int id() const { return id_; }
    const Driver& driver() const { return driver_; }
    const Team& team() const { return team_; }
    int teamIndex() const { return teamIndex_; }
    bool isPlayer() const;

    // ----- Progress -----
    double totalDistance() const { return totalDistance_; }  // metres since the start line
    double lapDistance() const;
    int lapsCompleted() const;
    double speed() const { return speed_; }                    // m/s
    double speedKmh() const { return speed_ * 3.6; }
    Vec2 worldPosition() const;
    double lateral() const { return lateral_ + wide_; }        // metres right of the racing line
    double heading() const;

    // ----- Braking at corners -----
    CornerPhase cornerPhase() const { return phase_; }
    int cornerIndex() const { return cornerIndex_; }
    int cornersPassed() const { return cornersPassed_; }  // corner exits since the start
    const Corner& currentCorner() const;
    double timeToMarker() const;
    bool cueActive() const;
    const BrakeModel& brakeModel() const { return *brakeModel_; }
    BrakeResult lastBrakeResult() const { return lastResult_; }
    double brakeResultTimer() const { return resultTimer_; }

    // ----- Parts and state -----
    const PowerUnit& powerUnit() const { return pu_; }
    const TyreSet& tyres() const { return tyres_; }
    const Aero& aero() const { return aero_; }
    Damage damage() const { return damage_; }
    bool isBraking() const { return braking_; }
    bool spinning() const { return spinTimer_ > 0.0; }
    bool lockedUp() const { return lockUpTimer_ > 0.0; }  // a Late brake: smoke, running wide
    // In the tow of the car ahead on a straight (a little faster: it can close up and pass).
    bool inSlipstream() const;
    // The speed this car would reach on the current straight with nobody in front (m/s).
    double straightPace() const;
    double straightModeDeniedTimer() const { return deniedTimer_; }

    // ----- Duels and Overtake Mode -----
    DuelRole duelRole() const { return duelRole_; }
    bool duelOpen() const { return duelRole_ != DuelRole::None; }
    Side duelSide() const { return duelSide_; }
    bool passing(const Car& other) const { return passTarget_ == &other; }
    bool passingSomeone() const { return passTarget_ != nullptr; }  // a won pass still under way
    bool overtakeAvailable() const { return overtakeAvailable_; }
    bool overtakeActive() const { return overtakeActive_; }
    double contactTimer() const { return contactTimer_; }
    const Car* teammate() const { return teammate_; }

    // ----- Pit stops -----
    bool pitRequested() const { return pitRequested_; }
    PitPhase pitPhase() const { return pitPhase_; }
    bool inPitLane() const { return pitPhase_ != PitPhase::None; }
    Compound pitTyre() const { return pitTyre_; }
    bool pitTyreConfirmed() const { return pitTyreConfirmed_; }
    bool choosingPitTyre() const;  // box called (or in the pit lane on the way to the box)
    bool tyreChoiceLocked() const { return tyreChoiceLocked_; }
    double pitStopTimeLeft() const { return pitStopLeft_; }
    // Seconds the car has stood in its box: counts up from 0.00 like a real stop timer,
    // then holds the final time while the car drives out of the pit lane.
    double pitStopElapsed() const { return pitPhase_ == PitPhase::Stopped ? lastStopTime_ - pitStopLeft_ : lastStopTime_; }
    // On the final lap the pit lane is closed: a stop there could only happen after the flag.
    bool pitLaneClosed() const { return pitClosed_; }
    double lastPitStopTime() const { return lastStopTime_; }
    int pitStops() const { return pitStops_; }
    // Double stack: the teammate is in the shared box, so this car waits behind it.
    bool waitingForBox() const { return queued_; }
    int compoundsUsed() const;

    // ----- Timing -----
    double currentLapTime(double raceTime) const { return raceTime - lapStart_; }
    double lastLap() const { return lastLap_; }    // -1 if none yet
    double bestLap() const { return bestLap_; }    // -1 if none yet
    bool finished() const { return finished_; }
    int finishPlace() const { return finishPlace_; }
    double finishTime() const { return finishTime_; }
    int lapsAtFinish() const { return finishLaps_; }

    // ----- Out of the race -----
    bool retired() const { return retired_; }            // DNF: power unit failure or crash damage
    RetireCause retireCause() const { return retireCause_; }
    double retireTime() const { return retireTime_; }
    bool stopped() const { return retired_ && speed_ <= 0.0; }  // parked beside the track
    bool disqualified() const { return disqualified_; }  // DSQ
    bool outOfRace() const { return retired_ || disqualified_; }

private:
    double sectionFactor(SectionType type) const;
    double cornerTargetSpeed() const;
    double targetSpeed(bool& needsBrakes) const;
    double acceleration() const;
    void updateCornerPhase();
    void applyBrakeResult(BrakeResult result);
    void updatePitLane(double before, double after, Random& rng);
    void finishPitStop();
    Compound suggestedPitTyre() const;
    void startSpin();
    void retire(double raceTime, RetireCause cause);
    void updateDuelMotion(double dt);
    void updateContact(double dt, double raceTime);
    void hitNow(double raceTime);
    double minGapTo(const Car& ahead) const;  // kMinGap, less while running into it in a contact
    void drawImpact(float L, float W) const;
    bool boxTaken() const;           // double stack: the teammate is in (or heading into) the box first
    double stopPoint() const;        // where the car stops in the pit lane: its box, or behind the teammate
    void updateRetired(double dt);

    // identity
    int id_;
    const Driver& driver_;
    const Team& team_;
    int teamIndex_;
    const Track& track_;
    std::unique_ptr<Controller> controller_;
    std::unique_ptr<BrakeModel> brakeModel_;

    // parts (composition)
    PowerUnit pu_;
    TyreSet tyres_;
    Aero aero_;
    Damage damage_ = Damage::None;

    // motion
    double totalDistance_ = 0.0;
    double speed_ = 0.0;
    double lateral_ = 0.0;        // sideways position on the track
    double lateralTarget_ = 0.0;
    double wide_ = 0.0;           // extra sideways slide after a Late brake
    double wideTarget_ = 0.0;
    bool braking_ = false;
    double spinTimer_ = 0.0;

    // corners
    int cornerIndex_ = 0;
    int cornersPassed_ = 0;
    CornerPhase phase_ = CornerPhase::Approach;
    double brakeDecel_ = 0.0;
    double cornerMultiplier_ = 1.0;
    BrakeResult lastResult_ = BrakeResult::None;
    double resultTimer_ = 0.0;
    double exitBoostTimer_ = 0.0;
    double lockUpTimer_ = 0.0;

    // Straight Mode
    int aeroZone_ = -1;
    double deniedTimer_ = 0.0;

    // pit
    bool pitRequested_ = false;
    bool pitClosed_ = false;     // set every tick: this is the car's final lap
    PitPhase pitPhase_ = PitPhase::None;
    Compound pitTyre_ = Compound::Medium;
    bool pitTyreChosen_ = false;
    bool pitTyreConfirmed_ = false;  // ENTER: locked in for this stop
    bool queued_ = false;        // double stack: waiting for the teammate to leave the box
    bool tyreChoiceLocked_ = false;
    double pitPenalty_ = 0.0;    // extra seconds at every stop (low Team trust)
    double boxPosition_ = 0.0;
    double pitStopLeft_ = 0.0;
    double lastStopTime_ = 0.0;
    int pitStops_ = 0;
    unsigned compoundMask_ = 0;  // bit per compound used in this race

    // duels and racing other cars
    double baseLane_ = 0.0;          // where the car drives when nothing else is going on
    const Car* ahead_ = nullptr;     // the car directly ahead on track (racing for position)
    double aheadGap_ = 0.0;
    DuelRole duelRole_ = DuelRole::None;
    Side duelSide_ = Side::None;
    double lineTimer_ = 0.0;         // seconds left on a duel / give-way line
    const Car* teammate_ = nullptr;
    const Car* passTarget_ = nullptr;  // the car being passed after a won duel
    double passTimer_ = 0.0;
    double passDuration_ = 1.6;      // seconds a pass should take
    double passBoost_ = 0.0;         // extra m/s while passing (out-braking the defender)
    double duelFactor_ = 1.0;        // corner speed after a duel (lost time / compromised line)
    double contactTimer_ = 0.0;
    // Contact shown on track (startContact)
    Car* contactWith_ = nullptr;     // the touch is felt by both cars at the same moment
    double contactSide_ = 0.0;       // +1: the other car is to the right
    bool contactClosing_ = false;    // the attacker: runs up to the other car
    bool contactHit_ = false;        // they have touched
    double contactRun_ = 0.0;        // seconds left to touch (then it happens anyway)
    Damage contactDamage_ = Damage::None;
    bool contactRetire_ = false;
    double impactTimer_ = 0.0;       // sparks and the twitch after the touch
    bool overtakeAvailable_ = false; // within 1.0 s at the detection line, for this lap
    bool overtakeActive_ = false;    // on until the next braking zone: counts in duels

    // timing
    double lapStart_ = 0.0;
    double lastLap_ = -1.0;
    double bestLap_ = -1.0;
    bool finished_ = false;
    int finishPlace_ = 0;
    double finishTime_ = 0.0;
    int finishLaps_ = 0;

    // out of the race
    bool retired_ = false;
    double retireTime_ = 0.0;
    RetireCause retireCause_ = RetireCause::PowerUnit;
    double retireSide_ = 1.0;   // which side of the track the car parks on
    bool disqualified_ = false;
};
