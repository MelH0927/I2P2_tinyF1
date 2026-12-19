#pragma once

class Random;

enum class BrakeResult { None, Perfect, Good, Early, Late };

const char* brakeResultName(BrakeResult result);

// Turns a brake press into a result. timeToMarker is how many seconds the car
// still needs to reach the corner's braking marker (negative once it is past it).
class BrakeModel {
public:
    virtual ~BrakeModel() = default;

    virtual BrakeResult judge(double timeToMarker) const = 0;

    // When an NPC that wants `wanted` should press (as a timeToMarker value).
    // This way NPCs press the same button and are judged by the same rules as the player.
    virtual double pressTimeFor(BrakeResult wanted, Random& rng) const = 0;

    virtual double cueTime() const = 0;        // the cue appears this many seconds before the marker
    virtual double missTime() const = 0;       // no press by this many seconds after it = Late
    virtual double perfectWindow() const = 0;  // +/- seconds, for drawing the cue
    virtual double goodWindow() const = 0;
};

// Taiko-style timing: press as the sliding cue hits the marker.
class TimingBrake : public BrakeModel {
public:
    BrakeResult judge(double timeToMarker) const override;
    double pressTimeFor(BrakeResult wanted, Random& rng) const override;
    double cueTime() const override { return 1.6; }
    double missTime() const override { return 0.32; }
    double perfectWindow() const override { return 0.07; }
    double goodWindow() const override { return 0.20; }
};
