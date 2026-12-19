#pragma once

enum class Compound { Soft, Medium, Hard };

const char* compoundName(Compound compound);
char compoundLetter(Compound compound);

// The set of tyres currently on the car. Wear goes from 0 (new) to 1 (worn out).
class TyreSet {
public:
    explicit TyreSet(Compound compound = Compound::Medium) : compound_(compound) {}

    // Wear per lap as a fraction: Soft 12%, Medium 8%, Hard 5% in a 10-lap race,
    // scaled up for shorter races so a stop still matters.
    static double wearPerLap(Compound compound, int raceLaps);

    void fit(Compound compound);  // a new set at a pit stop
    void wearOver(double metres, double lapLength, int raceLaps);
    void lockUp();                // a Late brake: +1% wear

    double grip() const;          // corner speed factor
    double wear() const { return wear_; }
    Compound compound() const { return compound_; }

private:
    void addWear(double amount);

    Compound compound_;
    double wear_ = 0.0;
};
