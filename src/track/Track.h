#pragma once

#include <allegro5/allegro_primitives.h>

#include <string>
#include <vector>

#include "data/Team.h"

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

enum class SectionType { Straight, Corner, Fast };

// A part of the lap with its own segment speed.
// Anything not covered by a corner or fast curve is a straight at the track's default speed.
struct Section {
    std::string name;
    SectionType type = SectionType::Straight;
    double from = 0.0, to = 0.0;  // lap distance (m)
    double speedKmh = 0.0;
};

// A braking corner: one brake press at its marker (the Taiko-style cue).
struct Corner {
    std::string name;
    double entry = 0.0, exit = 0.0;  // lap distance (m)
    double marker = 0.0;             // lap distance of the braking marker
    double brakeDistance = 0.0;      // the marker is this far before entry
    double speedKmh = 0.0;
    int turn = 1;                    // +1 first turn is a right-hander, -1 left (used to run wide)
};

// Straight Mode (low-drag active aero) is allowed from `from` to `to`.
struct StraightZone {
    double from = 0.0, to = 0.0;
};

struct PitLane {
    bool exists = false;
    double entry = 0.0, exit = 0.0;  // lap distance where the pit lane leaves / rejoins the track
    double firstBox = 0.0;           // lap distance of team 0's box; other teams follow
    double boxSpacing = 13.0;
    int side = 1;                    // +1: right of the racing line, -1: left
    double offset = 26.0;            // sideways distance from the racing line (m)
    double limitKmh = 80.0;
};

// A circuit loaded from a data file (see data/tracks/monza.txt).
// Positions along the lap are "lap distance" s in metres, 0 = start/finish line.
class Track {
public:
    bool load(const std::string& path, std::string& error);

    const std::string& name() const { return name_; }
    bool night() const { return night_; }  // `theme night`: dark city ground and street lights
    double length() const { return length_; }
    double width() const { return width_; }

    // ----- lap distance helpers -----
    double wrap(double s) const;                                 // into [0, length)
    double forwardDistance(double from, double to) const;        // driving forward, [0, length)
    double signedDistance(double from, double to) const;         // nearest way, (-length/2, length/2]
    bool inRange(double s, double from, double to) const;        // from..to in driving direction
    bool crossed(double before, double after, double point) const;  // passed point this step?

    // ----- geometry (metres, screen axes: x right, y down) -----
    Vec2 centerAt(double s) const;
    double headingAt(double s) const;                     // radians
    Vec2 worldPosition(double s, double lateral) const;   // lateral > 0 = right of the racing line

    // ----- race data -----
    const Section& sectionAt(double s) const;
    const std::vector<Corner>& corners() const { return corners_; }
    int nextCorner(double s) const;        // the corner whose entry comes next
    int cornerContaining(double s) const;  // -1 if s is not inside a corner
    const std::vector<StraightZone>& straightZones() const { return zones_; }
    int zoneAt(double s) const;                            // -1 if not in a zone
    int zoneStartingWithin(double s, double ahead) const;  // a zone that starts less than `ahead` m ahead
    double detectionLine() const { return detection_; }
    const PitLane& pitLane() const { return pit_; }
    double pitLateral(double s) const;   // sideways offset of a car driving in the pit lane
    double boxPosition(int teamIndex) const;
    const std::vector<std::string>& grid() const { return grid_; }
    void gridSlot(int position, double& totalDistance, double& lateral) const;  // position from 0

    // ----- drawing (TrackDraw.cpp); expects the camera transform to be active -----
    void drawGround(const Vec2& topLeft, const Vec2& bottomRight) const;  // grass, or the city at night
    void draw(const std::vector<Team>& teams) const;
    const std::vector<Vec2>& samples() const { return samples_; }

private:
    bool buildGeometry(const std::vector<Vec2>& points, std::string& error);
    void buildDrawData();
    void drawCrossLine(double s, double fromLateral, double toLateral, float thickness, unsigned char r,
                       unsigned char g, unsigned char b) const;

    std::string name_ = "Track";
    bool night_ = false;
    double width_ = 14.0;
    double straightSpeedKmh_ = 300.0;

    // racing line, resampled every step_ metres
    double length_ = 0.0;
    double step_ = 2.0;
    std::vector<Vec2> samples_;
    std::vector<double> headings_;
    std::vector<double> pointDistance_;  // lap distance of each control point
    std::vector<int> sectionOfSample_;   // index into sections_, -1 = straight

    Section straight_;
    std::vector<Section> sections_;
    std::vector<Corner> corners_;
    std::vector<StraightZone> zones_;
    double detection_ = 0.0;
    PitLane pit_;
    std::vector<std::string> grid_;

    // cached vertices for drawing
    std::vector<float> lineVerts_;
    std::vector<float> pitVerts_;
    struct Stripe {
        float x1, y1, x2, y2;
        bool red;
    };
    std::vector<Stripe> kerbs_;
    std::vector<Stripe> zoneDashes_;
    std::vector<ALLEGRO_VERTEX> lightPools_;  // night: the glow of the street lights, one triangle list
    std::vector<Vec2> lamps_;
};
