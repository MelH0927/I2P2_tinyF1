#pragma once

enum class EnergyMode { Harvest, Balanced, Deploy };

const char* energyModeName(EnergyMode mode);

// The hybrid power unit: battery, energy mode, Boost and power unit stress.
// Under the 2026 rules about half the power is electric, so battery use decides speed.
class PowerUnit {
public:
    static constexpr double kBoostDuration = 3.0;     // seconds of maximum power per Boost
    static constexpr double kPowerCutRecovery = 10.0; // battery % needed after running flat
    static constexpr double kStressCaution = 50.0;    // amber lamp: failure risk starts to climb
    static constexpr double kFailureWarning = 0.05;   // red lamp + engineer warning: >= 5% per lap

    // braking: the car is braking this step (charges the battery in any mode)
    void update(double dt, bool braking);

    double speedFactor() const;  // the "energy" factor of the speed formula
    double accelFactor() const;  // more electric power also means faster acceleration

    void cycleMode();            // Harvest -> Balanced -> Deploy -> Harvest
    void setMode(EnergyMode mode);
    bool startBoost();           // false if not possible right now
    void addCharge(double percent);

    // Reliability: the chance that the power unit fails during one lap. The team's
    // Reliability stat (1-10) sets it, and stress above 50 raises it sharply.
    double failureChancePerLap(int reliability) const;
    // The red warning depends on the team: a reliable power unit can take more stress.
    bool failureWarning(int reliability) const { return failureChancePerLap(reliability) >= kFailureWarning; }

    EnergyMode mode() const { return mode_; }
    double battery() const { return battery_; }
    double stress() const { return stress_; }
    bool boosting() const { return boostLeft_ > 0.0; }
    double boostLeft() const { return boostLeft_; }
    bool powerCut() const { return powerCut_; }

private:
    EnergyMode mode_ = EnergyMode::Balanced;
    double battery_ = 100.0;  // %
    double stress_ = 0.0;     // 0-100, raised by Boost and Deploy
    double boostLeft_ = 0.0;  // seconds
    bool powerCut_ = false;   // battery ran flat: forced Harvest until it recovers
};
