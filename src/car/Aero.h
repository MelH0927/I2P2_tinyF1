#pragma once

// Active aerodynamics. Straight Mode opens the wings for less drag and a higher
// top speed, but only counts on straights.
class Aero {
public:
    static constexpr double kStraightModeFactor = 1.06;

    void open() { straightMode_ = true; }
    void close() { straightMode_ = false; }
    bool isOpen() const { return straightMode_; }

    // The "aero" factor of the speed formula.
    double factor(bool onStraight) const {
        return (straightMode_ && onStraight) ? kStraightModeFactor : 1.0;
    }

private:
    bool straightMode_ = false;
};
