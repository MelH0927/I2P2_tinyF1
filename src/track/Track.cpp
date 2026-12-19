#include "track/Track.h"

#include <algorithm>
#include <cmath>

#include "data/DataFile.h"

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kSplineSubdivisions = 24;  // curve points between two control points
constexpr double kSampleStep = 2.0;      // metres between stored racing-line samples
constexpr double kPitTaper = 60.0;       // metres to move from the track into the pit lane
constexpr double kGridFirstSlot = 12.0;  // pole position is this far behind the line
constexpr double kGridSpacing = 8.0;     // metres between grid slots
constexpr double kGridLateral = 3.0;     // cars alternate left / right of the racing line

Vec2 lerp(const Vec2& a, const Vec2& b, double t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

double wrapAngle(double a) {
    while (a > kPi) a -= 2.0 * kPi;
    while (a < -kPi) a += 2.0 * kPi;
    return a;
}

// Centripetal Catmull-Rom spline: a smooth curve through p1..p2 that never forms
// loops or cusps, even when chicane points are close together.
Vec2 catmullRom(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3, double t) {
    auto knot = [](double ti, const Vec2& a, const Vec2& b) {
        return ti + std::sqrt(std::max(std::hypot(b.x - a.x, b.y - a.y), 1e-6));
    };
    const double t0 = 0.0;
    const double t1 = knot(t0, p0, p1);
    const double t2 = knot(t1, p1, p2);
    const double t3 = knot(t2, p2, p3);
    const double u = t1 + (t2 - t1) * t;

    const Vec2 a1 = lerp(p0, p1, (u - t0) / (t1 - t0));
    const Vec2 a2 = lerp(p1, p2, (u - t1) / (t2 - t1));
    const Vec2 a3 = lerp(p2, p3, (u - t2) / (t3 - t2));
    const Vec2 b1 = lerp(a1, a2, (u - t0) / (t2 - t0));
    const Vec2 b2 = lerp(a2, a3, (u - t1) / (t3 - t1));
    return lerp(b1, b2, (u - t1) / (t2 - t1));
}

// Records that refer to control points; resolved to lap distances once the line is built.
struct RawSection {
    std::string name;
    SectionType type;
    int first, last;
    double speed;
    double brake;
};

}  // namespace

// ---------------------------------------------------------------------------------------------
// Loading
// ---------------------------------------------------------------------------------------------

bool Track::load(const std::string& path, std::string& error) {
    std::vector<DataLine> lines;
    if (!readDataFile(path, lines, error)) return false;

    double scale = 1.0;
    std::vector<Vec2> points;
    std::vector<RawSection> rawSections;
    std::vector<std::pair<int, int>> rawZones;
    int rawDetection = -1;
    int rawPitEntry = -1, rawPitExit = -1, rawFirstBox = -1;

    for (const DataLine& line : lines) {
        const auto& t = line.tokens;
        const std::string& key = t[0];
        auto bad = [&](const std::string& usage) {
            error = lineError(path, line, "expected: " + usage);
            return false;
        };

        if (key == "name") {
            if (t.size() < 2) return bad("name <name>");
            name_ = displayName(t[1]);
        } else if (key == "theme") {
            if (t.size() != 2 || (t[1] != "day" && t[1] != "night")) return bad("theme <day | night>");
            night_ = t[1] == "night";
        } else if (key == "scale") {
            if (t.size() != 2 || !parseDouble(t[1], scale) || scale <= 0) return bad("scale <factor>");
        } else if (key == "width") {
            if (t.size() != 2 || !parseDouble(t[1], width_) || width_ <= 0) return bad("width <metres>");
        } else if (key == "straight_speed") {
            if (t.size() != 2 || !parseDouble(t[1], straightSpeedKmh_)) return bad("straight_speed <km/h>");
        } else if (key == "point") {
            Vec2 p;
            if (t.size() != 3 || !parseDouble(t[1], p.x) || !parseDouble(t[2], p.y)) return bad("point <x> <y>");
            points.push_back(p);
        } else if (key == "corner") {
            RawSection r{"", SectionType::Corner, 0, 0, 0, 0};
            if (t.size() != 6 || !parseInt(t[2], r.first) || !parseInt(t[3], r.last) ||
                !parseDouble(t[4], r.speed) || !parseDouble(t[5], r.brake)) {
                return bad("corner <name> <first point> <last point> <speed> <brake distance>");
            }
            r.name = displayName(t[1]);
            rawSections.push_back(r);
        } else if (key == "fast") {
            RawSection r{"", SectionType::Fast, 0, 0, 0, 0};
            if (t.size() != 5 || !parseInt(t[2], r.first) || !parseInt(t[3], r.last) ||
                !parseDouble(t[4], r.speed)) {
                return bad("fast <name> <first point> <last point> <speed>");
            }
            r.name = displayName(t[1]);
            rawSections.push_back(r);
        } else if (key == "straight_zone") {
            int a = 0, b = 0;
            if (t.size() != 3 || !parseInt(t[1], a) || !parseInt(t[2], b)) {
                return bad("straight_zone <first point> <last point>");
            }
            rawZones.push_back({a, b});
        } else if (key == "detection") {
            if (t.size() != 2 || !parseInt(t[1], rawDetection)) return bad("detection <point>");
        } else if (key == "pit") {
            if (t.size() != 7 || !parseInt(t[1], rawPitEntry) || !parseInt(t[2], rawPitExit) ||
                !parseInt(t[3], pit_.side) || !parseDouble(t[4], pit_.offset) ||
                !parseDouble(t[5], pit_.limitKmh) || !parseInt(t[6], rawFirstBox)) {
                return bad("pit <entry point> <exit point> <side> <offset> <limit> <first box point>");
            }
            pit_.exists = true;
            pit_.side = pit_.side >= 0 ? 1 : -1;
        } else if (key == "grid") {
            grid_.assign(t.begin() + 1, t.end());
        } else {
            error = lineError(path, line, "unknown keyword '" + key + "'");
            return false;
        }
    }

    if (points.size() < 4) {
        error = path + ": a circuit needs at least 4 points";
        return false;
    }
    for (Vec2& p : points) {
        p.x *= scale;
        p.y *= scale;
    }
    if (!buildGeometry(points, error)) return false;

    const int pointCount = static_cast<int>(points.size());
    auto validPoint = [&](int i) { return i >= 0 && i < pointCount; };
    auto pointError = [&](const std::string& what) {
        error = path + ": " + what + " refers to a point that does not exist";
        return false;
    };

    straight_ = Section{"Straight", SectionType::Straight, 0.0, length_, straightSpeedKmh_};
    sections_.clear();
    corners_.clear();
    for (const RawSection& r : rawSections) {
        if (!validPoint(r.first) || !validPoint(r.last)) return pointError(r.name);
        Section section{r.name, r.type, pointDistance_[r.first], pointDistance_[r.last], r.speed};
        sections_.push_back(section);

        if (r.type == SectionType::Corner) {
            Corner c;
            c.name = r.name;
            c.entry = section.from;
            c.exit = section.to;
            c.speedKmh = r.speed;
            c.brakeDistance = r.brake;
            c.marker = wrap(c.entry - r.brake);
            // Which way does the corner turn first? Look at the heading change over its first 40%.
            const double probe = 0.4 * forwardDistance(c.entry, c.exit);
            const double change = wrapAngle(headingAt(c.entry + probe) - headingAt(c.entry));
            c.turn = change >= 0.0 ? 1 : -1;
            corners_.push_back(c);
        }
    }
    std::sort(corners_.begin(), corners_.end(),
              [](const Corner& a, const Corner& b) { return a.entry < b.entry; });

    // Tag every sample with the section it belongs to.
    sectionOfSample_.assign(samples_.size(), -1);
    for (size_t i = 0; i < samples_.size(); ++i) {
        const double s = static_cast<double>(i) * step_;
        for (size_t k = 0; k < sections_.size(); ++k) {
            if (inRange(s, sections_[k].from, sections_[k].to)) {
                sectionOfSample_[i] = static_cast<int>(k);
                break;
            }
        }
    }

    zones_.clear();
    for (const auto& z : rawZones) {
        if (!validPoint(z.first) || !validPoint(z.second)) return pointError("straight_zone");
        zones_.push_back({pointDistance_[z.first], pointDistance_[z.second]});
    }

    if (rawDetection >= 0) {
        if (!validPoint(rawDetection)) return pointError("detection");
        detection_ = pointDistance_[rawDetection];
    }

    if (pit_.exists) {
        if (!validPoint(rawPitEntry) || !validPoint(rawPitExit) || !validPoint(rawFirstBox)) {
            return pointError("pit");
        }
        pit_.entry = pointDistance_[rawPitEntry];
        pit_.exit = pointDistance_[rawPitExit];
        pit_.firstBox = pointDistance_[rawFirstBox];
    }

    buildDrawData();
    return true;
}

bool Track::buildGeometry(const std::vector<Vec2>& points, std::string& error) {
    const int n = static_cast<int>(points.size());

    // 1. A dense closed curve through all control points.
    std::vector<Vec2> dense;
    dense.reserve(static_cast<size_t>(n) * kSplineSubdivisions);
    for (int k = 0; k < n; ++k) {
        const Vec2& p0 = points[(k - 1 + n) % n];
        const Vec2& p1 = points[k];
        const Vec2& p2 = points[(k + 1) % n];
        const Vec2& p3 = points[(k + 2) % n];
        for (int j = 0; j < kSplineSubdivisions; ++j) {
            dense.push_back(catmullRom(p0, p1, p2, p3, static_cast<double>(j) / kSplineSubdivisions));
        }
    }

    // 2. Cumulative length along it.
    std::vector<double> cumulative(dense.size() + 1, 0.0);
    for (size_t i = 0; i < dense.size(); ++i) {
        const Vec2& a = dense[i];
        const Vec2& b = dense[(i + 1) % dense.size()];
        cumulative[i + 1] = cumulative[i] + std::hypot(b.x - a.x, b.y - a.y);
    }
    length_ = cumulative.back();
    if (length_ < 100.0) {
        error = "circuit is too short";
        return false;
    }

    pointDistance_.resize(n);
    for (int k = 0; k < n; ++k) pointDistance_[k] = cumulative[static_cast<size_t>(k) * kSplineSubdivisions];

    // 3. Resample at an even step so lookups by distance are O(1).
    const int count = std::max(16, static_cast<int>(std::round(length_ / kSampleStep)));
    step_ = length_ / count;
    samples_.resize(count);
    size_t segment = 0;
    for (int i = 0; i < count; ++i) {
        const double s = i * step_;
        while (segment + 1 < dense.size() && cumulative[segment + 1] < s) ++segment;
        const double segLength = cumulative[segment + 1] - cumulative[segment];
        const double t = segLength > 0.0 ? (s - cumulative[segment]) / segLength : 0.0;
        samples_[i] = lerp(dense[segment], dense[(segment + 1) % dense.size()], t);
    }

    headings_.resize(count);
    for (int i = 0; i < count; ++i) {
        const Vec2& a = samples_[(i - 1 + count) % count];
        const Vec2& b = samples_[(i + 1) % count];
        headings_[i] = std::atan2(b.y - a.y, b.x - a.x);
    }
    return true;
}

// ---------------------------------------------------------------------------------------------
// Lap distance helpers
// ---------------------------------------------------------------------------------------------

double Track::wrap(double s) const {
    s = std::fmod(s, length_);
    if (s < 0.0) s += length_;
    return s;
}

double Track::forwardDistance(double from, double to) const {
    return wrap(to - from);
}

double Track::signedDistance(double from, double to) const {
    double d = forwardDistance(from, to);
    if (d > length_ * 0.5) d -= length_;
    return d;
}

bool Track::inRange(double s, double from, double to) const {
    return forwardDistance(from, s) <= forwardDistance(from, to);
}

bool Track::crossed(double before, double after, double point) const {
    const double moved = forwardDistance(before, after);
    if (moved <= 0.0 || moved > length_ * 0.5) return false;
    const double d = forwardDistance(before, point);
    return d > 0.0 && d <= moved;
}

// ---------------------------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------------------------

Vec2 Track::centerAt(double s) const {
    const double f = wrap(s) / step_;
    const int count = static_cast<int>(samples_.size());
    const int i = static_cast<int>(f) % count;
    return lerp(samples_[i], samples_[(i + 1) % count], f - std::floor(f));
}

double Track::headingAt(double s) const {
    const double f = wrap(s) / step_;
    const int count = static_cast<int>(headings_.size());
    const int i = static_cast<int>(f) % count;
    const double h0 = headings_[i];
    const double h1 = headings_[(i + 1) % count];
    return h0 + wrapAngle(h1 - h0) * (f - std::floor(f));
}

Vec2 Track::worldPosition(double s, double lateral) const {
    const Vec2 c = centerAt(s);
    const double h = headingAt(s);
    // The right-hand side of a car heading h is (-sin h, cos h) with y pointing down.
    return {c.x - std::sin(h) * lateral, c.y + std::cos(h) * lateral};
}

// ---------------------------------------------------------------------------------------------
// Race data
// ---------------------------------------------------------------------------------------------

const Section& Track::sectionAt(double s) const {
    const int i = static_cast<int>(wrap(s) / step_) % static_cast<int>(sectionOfSample_.size());
    const int k = sectionOfSample_[i];
    return k >= 0 ? sections_[k] : straight_;
}

int Track::nextCorner(double s) const {
    int best = -1;
    double bestDistance = length_ + 1.0;
    for (size_t i = 0; i < corners_.size(); ++i) {
        const double d = forwardDistance(s, corners_[i].entry);
        if (d < bestDistance) {
            bestDistance = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

int Track::cornerContaining(double s) const {
    for (size_t i = 0; i < corners_.size(); ++i) {
        if (inRange(s, corners_[i].entry, corners_[i].exit)) return static_cast<int>(i);
    }
    return -1;
}

int Track::zoneAt(double s) const {
    for (size_t i = 0; i < zones_.size(); ++i) {
        if (inRange(s, zones_[i].from, zones_[i].to)) return static_cast<int>(i);
    }
    return -1;
}

int Track::zoneStartingWithin(double s, double ahead) const {
    for (size_t i = 0; i < zones_.size(); ++i) {
        const double d = forwardDistance(s, zones_[i].from);
        if (d > 0.0 && d <= ahead) return static_cast<int>(i);
    }
    return -1;
}

double Track::pitLateral(double s) const {
    if (!pit_.exists || !inRange(s, pit_.entry, pit_.exit)) return 0.0;
    const double fromEntry = forwardDistance(pit_.entry, s);
    const double toExit = forwardDistance(s, pit_.exit);
    double f = std::min(1.0, std::min(fromEntry, toExit) / kPitTaper);
    f = f * f * (3.0 - 2.0 * f);  // smoothstep: ease in and out of the lane
    return pit_.side * pit_.offset * f;
}

double Track::boxPosition(int teamIndex) const {
    return wrap(pit_.firstBox + teamIndex * pit_.boxSpacing);
}

void Track::gridSlot(int position, double& totalDistance, double& lateral) const {
    totalDistance = -(kGridFirstSlot + kGridSpacing * position);
    lateral = (position % 2 == 0) ? -kGridLateral : kGridLateral;
}
