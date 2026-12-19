// Drawing of the circuit with Allegro primitives. Coordinates are metres; the camera
// transform (see Camera) turns them into pixels.

#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>

#include <cmath>

#include "track/Track.h"

namespace {

constexpr double kKerbLength = 4.0;   // metres per red / white kerb stripe
constexpr double kDashLength = 6.0;   // Straight Mode zone dashes
constexpr double kDashGap = 5.0;
constexpr int kGridSlotsDrawn = 22;
constexpr double kGroundStripe = 30.0;  // metres; stripes on the ground make speed visible
constexpr double kLampSpacing = 45.0;   // night: metres between street lights on each side
constexpr float kLampGlow = 11.0f;      // night: radius of the pool of light on the ground
constexpr int kGlowSegments = 14;

void pushVertex(std::vector<float>& v, const Vec2& p) {
    v.push_back(static_cast<float>(p.x));
    v.push_back(static_cast<float>(p.y));
}

}  // namespace

void Track::buildDrawData() {
    // Racing line (every 2nd sample is enough for drawing)
    lineVerts_.clear();
    for (size_t i = 0; i < samples_.size(); i += 2) pushVertex(lineVerts_, samples_[i]);

    // Pit lane
    pitVerts_.clear();
    if (pit_.exists) {
        const double laneLength = forwardDistance(pit_.entry, pit_.exit);
        for (double d = 0.0; d <= laneLength; d += 4.0) {
            const double s = pit_.entry + d;
            pushVertex(pitVerts_, worldPosition(s, pitLateral(s)));
        }
    }

    // Red / white kerbs on both edges of every corner
    kerbs_.clear();
    const double edge = width_ * 0.5 - 0.6;
    for (const Corner& c : corners_) {
        const double length = forwardDistance(c.entry, c.exit) + 16.0;
        int stripe = 0;
        for (double d = 0.0; d < length; d += kKerbLength, ++stripe) {
            const double s0 = c.entry - 8.0 + d;
            const double s1 = s0 + kKerbLength;
            for (int side = -1; side <= 1; side += 2) {
                const Vec2 a = worldPosition(s0, side * edge);
                const Vec2 b = worldPosition(s1, side * edge);
                kerbs_.push_back({static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(b.x),
                                  static_cast<float>(b.y), stripe % 2 == 0});
            }
        }
    }

    // Night: street lights on both sides. Each lamp lights a round pool; the pools are one
    // triangle list whose colour fades to nothing at the rim (added on top of the asphalt).
    lightPools_.clear();
    lamps_.clear();
    if (night_) {
        const ALLEGRO_COLOR warm = al_map_rgba_f(0.45f, 0.33f, 0.16f, 0.0f);  // alpha 0: adds light
        const ALLEGRO_COLOR none = al_map_rgba_f(0, 0, 0, 0);
        int i = 0;
        for (double s = 0.0; s < length_; s += kLampSpacing, ++i) {
            const double side = i % 2 == 0 ? 1.0 : -1.0;  // alternate sides, staggered
            const Vec2 p = worldPosition(s, side * (width_ * 0.5 + 4.0));
            lamps_.push_back(p);
            for (int k = 0; k < kGlowSegments; ++k) {
                const double a0 = 2.0 * 3.14159265358979 * k / kGlowSegments;
                const double a1 = 2.0 * 3.14159265358979 * (k + 1) / kGlowSegments;
                const float x = static_cast<float>(p.x), y = static_cast<float>(p.y);
                lightPools_.push_back({x, y, 0, 0, 0, warm});
                lightPools_.push_back({x + kLampGlow * static_cast<float>(std::cos(a0)),
                                       y + kLampGlow * static_cast<float>(std::sin(a0)), 0, 0, 0, none});
                lightPools_.push_back({x + kLampGlow * static_cast<float>(std::cos(a1)),
                                       y + kLampGlow * static_cast<float>(std::sin(a1)), 0, 0, 0, none});
            }
        }
    }

    // Dashed line along the left edge of each Straight Mode zone
    zoneDashes_.clear();
    const double zoneLateral = -(width_ * 0.5 + 2.0);
    for (const StraightZone& z : zones_) {
        const double length = forwardDistance(z.from, z.to);
        for (double d = 0.0; d < length; d += kDashLength + kDashGap) {
            const Vec2 a = worldPosition(z.from + d, zoneLateral);
            const Vec2 b = worldPosition(z.from + std::min(d + kDashLength, length), zoneLateral);
            zoneDashes_.push_back({static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(b.x),
                                   static_cast<float>(b.y), false});
        }
    }
}

void Track::drawCrossLine(double s, double fromLateral, double toLateral, float thickness, unsigned char r,
                          unsigned char g, unsigned char b) const {
    const Vec2 a = worldPosition(s, fromLateral);
    const Vec2 c = worldPosition(s, toLateral);
    al_draw_line(static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(c.x),
                 static_cast<float>(c.y), al_map_rgb(r, g, b), thickness);
}

void Track::drawGround(const Vec2& topLeft, const Vec2& bottomRight) const {
    al_clear_to_color(night_ ? al_map_rgb(20, 22, 31) : al_map_rgb(48, 104, 54));
    const ALLEGRO_COLOR stripe = night_ ? al_map_rgb(25, 27, 38) : al_map_rgb(54, 114, 60);
    for (double x = std::floor(topLeft.x / (2 * kGroundStripe)) * 2 * kGroundStripe; x < bottomRight.x;
         x += 2 * kGroundStripe) {
        al_draw_filled_rectangle(static_cast<float>(x), static_cast<float>(topLeft.y),
                                 static_cast<float>(x + kGroundStripe), static_cast<float>(bottomRight.y), stripe);
    }
}

void Track::draw(const std::vector<Team>& teams) const {
    const ALLEGRO_COLOR white = al_map_rgb(235, 235, 235);
    const ALLEGRO_COLOR asphalt = night_ ? al_map_rgb(44, 46, 54) : al_map_rgb(62, 64, 70);
    const ALLEGRO_COLOR pitAsphalt = night_ ? al_map_rgb(54, 56, 64) : al_map_rgb(72, 74, 80);
    const float half = static_cast<float>(width_ * 0.5);

    // Pit lane, underneath everything else
    if (pitVerts_.size() >= 4) {
        const int count = static_cast<int>(pitVerts_.size() / 2);
        al_draw_polyline(pitVerts_.data(), 2 * sizeof(float), count, ALLEGRO_LINE_JOIN_ROUND,
                         ALLEGRO_LINE_CAP_ROUND, white, 11.0f, 1.0f);
        al_draw_polyline(pitVerts_.data(), 2 * sizeof(float), count, ALLEGRO_LINE_JOIN_ROUND,
                         ALLEGRO_LINE_CAP_ROUND, pitAsphalt, 9.6f, 1.0f);

        // One box per team, on the far side of the pit lane
        for (size_t t = 0; t < teams.size(); ++t) {
            const double s = boxPosition(static_cast<int>(t));
            const double lateral = pitLateral(s) + pit_.side * 7.5;
            const Vec2 p = worldPosition(s, lateral);
            const double h = headingAt(s);
            ALLEGRO_TRANSFORM tr, saved = *al_get_current_transform();
            al_identity_transform(&tr);
            al_rotate_transform(&tr, static_cast<float>(h));
            al_translate_transform(&tr, static_cast<float>(p.x), static_cast<float>(p.y));
            al_compose_transform(&tr, &saved);
            al_use_transform(&tr);
            const Rgb& c = teams[t].primary;
            al_draw_filled_rectangle(-5.5f, -2.5f, 5.5f, 2.5f, al_map_rgb(c.r, c.g, c.b));
            al_draw_rectangle(-5.5f, -2.5f, 5.5f, 2.5f, white, 0.4f);
            al_use_transform(&saved);
        }
    }

    // Track surface: white limit lines, then asphalt on top
    const int count = static_cast<int>(lineVerts_.size() / 2);
    al_draw_polyline(lineVerts_.data(), 2 * sizeof(float), count, ALLEGRO_LINE_JOIN_ROUND,
                     ALLEGRO_LINE_CAP_CLOSED, white, static_cast<float>(width_) + 1.2f, 1.0f);
    al_draw_polyline(lineVerts_.data(), 2 * sizeof(float), count, ALLEGRO_LINE_JOIN_ROUND,
                     ALLEGRO_LINE_CAP_CLOSED, asphalt, static_cast<float>(width_), 1.0f);

    // Night: pools of light on the track, then the lamps themselves
    if (!lightPools_.empty()) {
        al_draw_prim(lightPools_.data(), nullptr, nullptr, 0, static_cast<int>(lightPools_.size()),
                     ALLEGRO_PRIM_TRIANGLE_LIST);
        for (const Vec2& p : lamps_) {
            al_draw_filled_circle(static_cast<float>(p.x), static_cast<float>(p.y), 0.7f, al_map_rgb(255, 225, 170));
        }
    }

    // Kerbs
    const ALLEGRO_COLOR kerbRed = al_map_rgb(200, 40, 40);
    for (const Stripe& k : kerbs_) {
        al_draw_line(k.x1, k.y1, k.x2, k.y2, k.red ? kerbRed : white, 1.2f);
    }

    // Straight Mode zones: cyan dashes beside the track and a line where each zone starts
    const ALLEGRO_COLOR zoneColor = al_map_rgb(60, 220, 255);
    for (const Stripe& d : zoneDashes_) al_draw_line(d.x1, d.y1, d.x2, d.y2, zoneColor, 1.0f);
    for (const StraightZone& z : zones_) drawCrossLine(z.from, -half, half, 0.6f, 60, 220, 255);

    // Braking markers: a yellow line across the track and a board on the outside of the turn
    for (const Corner& c : corners_) {
        drawCrossLine(c.marker, -half, half, 0.8f, 255, 210, 0);
        const double outside = -c.turn * (half + 3.0);
        for (int board = 0; board < 3; ++board) {
            const Vec2 p = worldPosition(c.marker - board * 25.0, outside);
            const float x = static_cast<float>(p.x), y = static_cast<float>(p.y);
            al_draw_filled_rectangle(x - 1.2f, y - 1.2f, x + 1.2f, y + 1.2f, board == 0 ? al_map_rgb(255, 210, 0) : white);
        }
    }

    // Overtake Mode detection line (dashed magenta)
    for (double l = -half; l < half; l += 2.0) {
        drawCrossLine(detection_, l, std::min(l + 1.2, static_cast<double>(half)), 0.6f, 230, 60, 230);
    }

    // Start / finish line: two rows of chequered squares
    {
        const double h = headingAt(0.0);
        const Vec2 p = centerAt(0.0);
        ALLEGRO_TRANSFORM tr, saved = *al_get_current_transform();
        al_identity_transform(&tr);
        al_rotate_transform(&tr, static_cast<float>(h));
        al_translate_transform(&tr, static_cast<float>(p.x), static_cast<float>(p.y));
        al_compose_transform(&tr, &saved);
        al_use_transform(&tr);
        const float sq = 1.4f;
        int i = 0;
        for (float y = -half; y < half - 0.01f; y += sq, ++i) {
            for (int row = 0; row < 2; ++row) {
                const bool black = (i + row) % 2 == 0;
                al_draw_filled_rectangle(row * sq - sq, y, row * sq, y + sq,
                                         black ? al_map_rgb(20, 20, 20) : white);
            }
        }
        al_use_transform(&saved);
    }

    // Grid slots
    for (int i = 0; i < kGridSlotsDrawn; ++i) {
        double dist = 0.0, lateral = 0.0;
        gridSlot(i, dist, lateral);
        drawCrossLine(dist + 4.5, lateral - 1.6, lateral + 1.6, 0.4f, 235, 235, 235);
    }
}
