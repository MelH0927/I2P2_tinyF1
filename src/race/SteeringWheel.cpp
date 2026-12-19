#include "race/SteeringWheel.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "car/Car.h"
#include "race/RaceDirector.h"
#include "track/Track.h"
#include "ui/Format.h"
#include "ui/HudStyle.h"
#include "ui/Screen.h"

using namespace hud;

namespace {

constexpr float kPi = 3.14159265f;
constexpr int kLeds = 15;
constexpr float kButtonRadius = 19.0f;

// Steering (see SteeringWheel::update)
constexpr double kWheelbase = 3.6;         // metres
constexpr double kSteeringRatio = 6.0;     // wheel turns this much more than the front tyres
constexpr double kMaxSteer = 0.40;         // radians (23 degrees), so the grips stay clear of the HUD
constexpr double kCurvatureProbe = 6.0;    // metres before and after the car
constexpr double kSteerSmoothing = 0.12;   // seconds

struct P2 {
    float x, y;
};

P2 bezier(P2 a, P2 b, P2 c, P2 d, float t) {
    const float u = 1.0f - t;
    const float wa = u * u * u, wb = 3 * u * u * t, wc = 3 * u * t * t, wd = t * t * t;
    return {wa * a.x + wb * b.x + wc * c.x + wd * d.x, wa * a.y + wb * b.y + wc * c.y + wd * d.y};
}

// One grip: a rubber tube along a cubic curve, thicker in the middle where the hand goes.
void drawGrip(P2 a, P2 b, P2 c, P2 d) {
    constexpr int kSteps = 32;
    P2 centre[kSteps + 1], normal[kSteps + 1];
    float radius[kSteps + 1];
    for (int i = 0; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        centre[i] = bezier(a, b, c, d, t);
        radius[i] = 34.0f + 8.0f * std::sin(kPi * t);
    }
    for (int i = 0; i <= kSteps; ++i) {
        const P2 p = centre[std::max(0, i - 1)], q = centre[std::min(kSteps, i + 1)];
        const float len = std::max(0.001f, std::hypot(q.x - p.x, q.y - p.y));
        normal[i] = {-(q.y - p.y) / len, (q.x - p.x) / len};
    }

    const ALLEGRO_COLOR rubber = rgb(20, 20, 23);
    ALLEGRO_VERTEX v[2 * (kSteps + 1)];
    for (int i = 0; i <= kSteps; ++i) {
        for (int k = 0; k < 2; ++k) {
            const float side = k == 0 ? 1.0f : -1.0f;
            ALLEGRO_VERTEX& out = v[2 * i + k];
            out.x = centre[i].x + side * normal[i].x * radius[i];
            out.y = centre[i].y + side * normal[i].y * radius[i];
            out.z = 0;
            out.u = out.v = 0;
            out.color = rubber;
        }
    }
    al_draw_prim(v, nullptr, nullptr, 0, 2 * (kSteps + 1), ALLEGRO_PRIM_TRIANGLE_STRIP);
    al_draw_filled_circle(a.x, a.y, radius[0], rubber);
    al_draw_filled_circle(d.x, d.y, radius[kSteps], rubber);

    // Grip texture across the tube, and a soft highlight along the outer edge.
    const float outward = a.x < 0 ? 1.0f : -1.0f;  // which normal points away from the hub
    for (int i = 3; i < kSteps - 2; i += 2) {
        const P2 p = centre[i], n = normal[i];
        const float r = radius[i] * 0.78f;
        al_draw_line(p.x - n.x * r, p.y - n.y * r, p.x + n.x * r, p.y + n.y * r, rgb(31, 31, 36), 2.0f);
    }
    std::vector<float> shine;
    for (int i = 2; i <= kSteps - 2; ++i) {
        const float sign = (normal[i].x * outward > 0) ? -1.0f : 1.0f;
        shine.push_back(centre[i].x + sign * normal[i].x * radius[i] * 0.55f);
        shine.push_back(centre[i].y + sign * normal[i].y * radius[i] * 0.55f);
    }
    al_draw_polyline(shine.data(), 2 * sizeof(float), static_cast<int>(shine.size() / 2), ALLEGRO_LINE_JOIN_ROUND,
                     ALLEGRO_LINE_CAP_ROUND, rgb(52, 52, 58), 5.0f, 1.0f);
}

ALLEGRO_COLOR energyColor(EnergyMode mode) {
    switch (mode) {
        case EnergyMode::Harvest: return green();
        case EnergyMode::Balanced: return rgb(200, 200, 210);
        case EnergyMode::Deploy: return orange();
    }
    return white();
}

// A round button on the wheel face. Lit buttons are filled with their colour.
void wheelButton(float x, float y, const char* key, const std::string& label, bool lit, ALLEGRO_COLOR color,
                 ALLEGRO_COLOR labelColor) {
    if (lit) {
        al_draw_filled_circle(x, y, kButtonRadius + 5, al_premul_rgba(255, 255, 255, 25));  // glow
        al_draw_filled_circle(x, y, kButtonRadius, color);
    } else {
        al_draw_filled_circle(x, y, kButtonRadius, rgb(24, 26, 30));
        al_draw_circle(x, y, kButtonRadius, dim(), 2);
    }
    Text::draw(x, y - Text::lineHeight(22) / 2.0f, lit ? rgb(15, 15, 20) : white(), 22, ALLEGRO_ALIGN_CENTRE, key);
    Text::draw(x, y + kButtonRadius + 6, labelColor, 12, ALLEGRO_ALIGN_CENTRE, label);
}

void lamp(float x, float y, const char* label, ALLEGRO_COLOR color, bool on) {
    al_draw_filled_circle(x, y, 6, on ? color : rgb(40, 42, 48));
    if (on) al_draw_filled_circle(x, y, 10, al_premul_rgba(255, 255, 255, 20));
    Text::draw(x + 11, y - 7, on ? color : grey(), 12, ALLEGRO_ALIGN_LEFT, label);
}

// `color` faded to `alpha` (0..1), for Allegro's premultiplied-alpha blending.
ALLEGRO_COLOR fade(ALLEGRO_COLOR color, float alpha) {
    float r, g, b;
    al_unmap_rgb_f(color, &r, &g, &b);
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    return al_map_rgba_f(r * alpha, g * alpha, b * alpha, alpha);
}

// The brake cue: a red-hot, cross-drilled brake disc that spins as it slides in.
void drawBrakeDisc(float x, float y, float r, float spin) {
    al_draw_filled_circle(x + 1.5f, y + 2.0f, r, al_map_rgba_f(0, 0, 0, 0.45f));  // shadow
    al_draw_filled_circle(x, y, r, rgb(222, 58, 42));
    al_draw_filled_circle(x, y, r * 0.78f, rgb(196, 42, 32));
    for (int i = 0; i < 8; ++i) {  // drilled holes
        const float a = spin + i * kPi / 4.0f;
        al_draw_filled_circle(x + std::cos(a) * r * 0.6f, y + std::sin(a) * r * 0.6f, 1.4f, rgb(110, 22, 18));
    }
    al_draw_filled_circle(x, y, r * 0.34f, rgb(44, 46, 52));  // hub
    al_draw_circle(x, y, r * 0.34f, rgb(190, 192, 200), 1.0f);
    al_draw_circle(x, y, r - 1.0f, rgb(255, 232, 220), 2.0f);  // rim
    al_draw_arc(x, y, r * 0.72f, -2.7f, 1.1f, al_map_rgba_f(0.55f, 0.55f, 0.55f, 0.55f), 2.0f);  // shine
}

void triangle(float x, float y, bool up, ALLEGRO_COLOR color) {
    if (up) al_draw_filled_triangle(x, y + 9, x + 10, y + 9, x + 5, y, color);
    else al_draw_filled_triangle(x, y, x + 10, y, x + 5, y + 9, color);
}

}  // namespace

SteeringWheel::SteeringWheel(int screenWidth, int screenHeight) {
    cx_ = screenWidth / 2.0f;
    pivotY_ = screenHeight - 128.0f;
    bodyTop_ = pivotY_ - 122.0f;
    bodyBottom_ = screenHeight - 4.0f;
    screenL_ = cx_ - 220;
    screenR_ = cx_ + 220;
    screenT_ = bodyTop_ + 28;
    screenB_ = bodyBottom_ - 14;
    leftButtonsX_ = screenL_ - 44;
    rightButtonsX_ = screenR_ + 44;
}

// The wheel follows how sharply the racing line bends under the car: steering angle =
// ratio x atan(wheelbase x curvature), smoothed so it moves like a pair of hands.
void SteeringWheel::update(double dt, const Car& player, const Track& track) {
    time_ += dt;
    double target = 0.0;
    if (player.spinning()) {
        target = 0.45 * std::sin(time_ * 16.0);  // fighting the slide
    } else if (player.speed() > 1.0 && !player.stopped()) {
        const double s = player.lapDistance();
        const double turn = std::remainder(track.headingAt(s + kCurvatureProbe) - track.headingAt(s - kCurvatureProbe),
                                           2.0 * kPi);
        const double curvature = turn / (2.0 * kCurvatureProbe);  // 1 / radius
        target = kSteeringRatio * std::atan(kWheelbase * curvature);
    }
    target = std::clamp(target, -kMaxSteer, kMaxSteer);
    angle_ += static_cast<float>((target - angle_) * std::min(1.0, dt / kSteerSmoothing));
}

void SteeringWheel::draw(const Car& player, const RaceDirector& director, const Track& track, double clock) const {
    drawRim(player);
    drawHub();
    drawBatteryLeds(player, clock);
    drawBrakeLane(player);
    drawRaceNumbers(player, director);
    drawBottomRow(player, director);
    drawButtons(player, track, clock);
    drawLamps(player, clock);
    drawBrakeResult(player);
}

// The yoke and the two curved grips, in wheel coordinates (origin = pivot, y down),
// rotated by the steering angle.
void SteeringWheel::drawRim(const Car& player) const {
    ALLEGRO_TRANSFORM t;
    const ALLEGRO_TRANSFORM saved = *al_get_current_transform();
    al_identity_transform(&t);
    al_rotate_transform(&t, angle_);
    al_translate_transform(&t, cx_, pivotY_);
    al_compose_transform(&t, &saved);
    al_use_transform(&t);

    // Yoke: arched top, narrow waist beside the hub (the holes behind the grips), arched bottom.
    std::vector<float> yoke;
    const auto add = [&yoke](float x, float y) {
        yoke.push_back(x);
        yoke.push_back(y);
    };
    for (int i = 0; i <= 20; ++i) {  // top arch, left to right
        const float x = -400.0f + 40.0f * i;
        add(x, -150.0f + 32.0f * (x / 400.0f) * (x / 400.0f));
    }
    add(372, -62);
    add(350, 10);
    add(352, 88);
    add(384, 126);
    for (int i = 0; i <= 20; ++i) {  // bottom arch, right to left
        const float x = 384.0f - 38.4f * i;
        add(x, 150.0f - 24.0f * (x / 384.0f) * (x / 384.0f));
    }
    add(-352, 88);
    add(-350, 10);
    add(-372, -62);
    // al_draw_filled_polygon wants the points counter-clockwise on screen: reverse the list.
    std::vector<float> ccw;
    for (size_t i = yoke.size(); i >= 2; i -= 2) {
        ccw.push_back(yoke[i - 2]);
        ccw.push_back(yoke[i - 1]);
    }
    yoke.swap(ccw);
    const int n = static_cast<int>(yoke.size() / 2);
    al_draw_filled_polygon(yoke.data(), n, rgb(28, 30, 35));
    al_draw_polygon(yoke.data(), n, ALLEGRO_LINE_JOIN_ROUND, rgb(62, 66, 76), 2.0f, 1.0f);

    // Team-coloured stripe along the top arch: it shows the wheel turning against the level hub.
    std::vector<float> stripe;
    for (int i = 0; i <= 16; ++i) {
        const float x = -320.0f + 40.0f * i;
        stripe.push_back(x);
        stripe.push_back(-143.0f + 32.0f * (x / 400.0f) * (x / 400.0f));
    }
    const Rgb& team = player.team().primary;
    al_draw_polyline(stripe.data(), 2 * sizeof(float), static_cast<int>(stripe.size() / 2), ALLEGRO_LINE_JOIN_ROUND,
                     ALLEGRO_LINE_CAP_ROUND, rgb(team.r, team.g, team.b), 4.0f, 1.0f);

    // Grips: thick rubber tubes that bow outward, like a real F1 wheel.
    for (float side : {-1.0f, 1.0f}) {
        drawGrip({side * 392.0f, -112.0f}, {side * 484.0f, -70.0f}, {side * 480.0f, 92.0f}, {side * 388.0f, 136.0f});
    }

    al_use_transform(&saved);
}

// The level centre plate that carries the screen and the buttons.
void SteeringWheel::drawHub() const {
    al_draw_filled_rounded_rectangle(cx_ - 305, bodyTop_, cx_ + 305, bodyBottom_, 28, 28, rgb(36, 38, 44));
    al_draw_rounded_rectangle(cx_ - 305, bodyTop_, cx_ + 305, bodyBottom_, 28, 28, rgb(75, 80, 90), 2);
    al_draw_filled_rounded_rectangle(screenL_ - 4, bodyTop_ + 6, screenR_ + 4, bodyTop_ + 24, 6, 6, rgb(10, 10, 12));
    al_draw_filled_rounded_rectangle(screenL_, screenT_, screenR_, screenB_, 8, 8, rgb(8, 10, 14));
    al_draw_rounded_rectangle(screenL_, screenT_, screenR_, screenB_, 8, 8, rgb(60, 64, 72), 2);
}

// The LED strip shows the battery: more LEDs = more charge. Flashes red during a power cut.
void SteeringWheel::drawBatteryLeds(const Car& player, double clock) const {
    const PowerUnit& pu = player.powerUnit();
    const bool flash = std::fmod(clock, 0.4) < 0.2;
    const int lit = static_cast<int>(std::lround(pu.battery() / 100.0 * kLeds));
    const float y = bodyTop_ + 15, x0 = screenL_ + 16, step = (screenR_ - screenL_ - 32) / (kLeds - 1);
    for (int i = 0; i < kLeds; ++i) {
        ALLEGRO_COLOR c = rgb(35, 37, 42);
        if (pu.powerCut()) c = flash ? red() : rgb(35, 37, 42);
        else if (i < lit) c = levelColor(pu.battery() / 100.0);
        al_draw_filled_circle(x0 + i * step, y, 5, c);
    }
}

// Taiko-style lane: a glowing brake disc slides along the lane into the target slot on the
// left; press SPACE as it lands. The green band is Perfect, the amber band Good.
void SteeringWheel::drawBrakeLane(const Car& player) const {
    const BrakeModel& model = player.brakeModel();
    const float laneY = screenT_ + 41, laneL = screenL_ + 12, laneR = screenR_ - 12;
    const float targetX = screenL_ + 66, endX = screenR_ - 20;
    const bool active = player.cueActive();
    const double t = player.timeToMarker();
    const float pulse = 0.5f + 0.5f * static_cast<float>(std::sin(time_ * 10.0));

    // Header: the corner coming up, and the key (glowing while the cue is live).
    if (player.cornerPhase() == CornerPhase::Approach && !player.finished() && !player.retired()) {
        const Corner& c = player.currentCorner();
        Text::draw(screenL_ + 14, screenT_ + 5, active ? white() : grey(), 14, ALLEGRO_ALIGN_LEFT,
                   "NEXT  " + c.name + "   " + fmt::format("%.0f km/h", c.speedKmh));
    }
    const float keyX = screenR_ - 66;
    if (active) {
        const float keyW = std::max(18.0f, Text::width("SPACE", 13) + 8);  // same width as keyChip
        al_draw_filled_rounded_rectangle(keyX - 4, screenT_ + 1, keyX + keyW + 4, screenT_ + 27, 6, 6,
                                         fade(rgb(235, 70, 50), 0.25f + 0.35f * pulse));
    }
    keyChip(keyX, screenT_ + 5, "SPACE");

    const float pxPerSecond = (endX - targetX) / static_cast<float>(model.cueTime());
    const float good = static_cast<float>(model.goodWindow()) * pxPerSecond;
    const float perfect = static_cast<float>(model.perfectWindow()) * pxPerSecond;

    // Clip to the screen so the bands and a late cue never spill onto the wheel body.
    int cx, cy, cw, ch;
    al_get_clipping_rectangle(&cx, &cy, &cw, &ch);
    Screen::clip(screenL_ + 2, screenT_, screenR_ - screenL_ - 4, 64);

    // The lane: a dark rounded channel with tick marks that scroll with the cue.
    al_draw_filled_rounded_rectangle(laneL, laneY - 16, laneR, laneY + 16, 16, 16, rgb(15, 17, 23));
    al_draw_rounded_rectangle(laneL, laneY - 16, laneR, laneY + 16, 16, 16, active ? rgb(78, 82, 94) : rgb(46, 49, 57),
                              1.5f);
    const float tickGap = 22.0f;
    const float scroll = active ? std::fmod(static_cast<float>(t) * pxPerSecond, tickGap) : 0.0f;
    for (float x = targetX + good + 8 + scroll; x < laneR - 10; x += tickGap) {
        al_draw_line(x, laneY - 6, x, laneY + 6, active ? rgb(48, 52, 62) : rgb(32, 35, 42), 2);
    }

    // Judgement windows: Good (amber) and Perfect (green), with crisp edges.
    al_draw_filled_rounded_rectangle(targetX - good, laneY - 15, targetX + good, laneY + 15, 6, 6,
                                     fade(amber(), active ? 0.22f : 0.12f));
    al_draw_filled_rectangle(targetX - perfect, laneY - 15, targetX + perfect, laneY + 15,
                             fade(green(), active ? 0.50f : 0.25f));
    for (float side : {-1.0f, 1.0f}) {
        al_draw_line(targetX + side * good, laneY - 15, targetX + side * good, laneY + 15, fade(amber(), 0.55f), 1);
        // Perfect window: green brackets that stick out above and below the target slot.
        const float px = targetX + side * perfect;
        al_draw_line(px, laneY - 21, px, laneY - 11, green(), 2.5f);
        al_draw_line(px, laneY + 11, px, laneY + 21, green(), 2.5f);
    }

    // Target slot: glows brighter as the cue gets close.
    const float near = active ? std::clamp(1.0f - static_cast<float>(std::fabs(t)) / 0.5f, 0.0f, 1.0f) : 0.0f;
    if (near > 0.0f) al_draw_filled_circle(targetX, laneY, 22, fade(white(), 0.18f * near));
    al_draw_filled_circle(targetX, laneY, 13, rgb(10, 11, 15));
    al_draw_circle(targetX, laneY, 13, rgb(70, 74, 84), 1.5f);
    al_draw_circle(targetX, laneY, 4.5f, rgb(70, 74, 84), 1.5f);
    al_draw_circle(targetX, laneY, 17, active ? white() : rgb(130, 134, 144), 2.5f);

    // Hit burst: a ring and sparks in the result colour for a moment after each brake.
    const double since = 1.2 - player.brakeResultTimer();
    if (player.lastBrakeResult() != BrakeResult::None && player.brakeResultTimer() > 0.0 && since < 0.45) {
        const float k = static_cast<float>(since / 0.45);
        const ALLEGRO_COLOR c = resultColor(player.lastBrakeResult());
        al_draw_filled_circle(targetX, laneY, 13, fade(c, 0.7f * (1.0f - k)));
        al_draw_circle(targetX, laneY, 17 + 24 * k, fade(c, 1.0f - k), 1.0f + 3.0f * (1.0f - k));
        for (int i = 0; i < 8; ++i) {
            const float a = i * kPi / 4.0f + kPi / 8.0f;
            const float r0 = 19 + 12 * k, r1 = 25 + 20 * k;
            al_draw_line(targetX + std::cos(a) * r0, laneY + std::sin(a) * r0, targetX + std::cos(a) * r1,
                         laneY + std::sin(a) * r1, fade(c, 1.0f - k), 2.0f);
        }
    }

    // The cue, with a short motion trail behind it.
    if (active) {
        const float cueX = targetX + static_cast<float>(t) * pxPerSecond;
        for (int i = 5; i >= 1; --i) {
            al_draw_filled_circle(cueX + i * 7.0f, laneY, 12.0f - i * 1.3f, fade(rgb(235, 80, 50), 0.32f * (1.0f - i / 6.0f)));
        }
        drawBrakeDisc(cueX, laneY, 12, static_cast<float>(time_ * 9.0));
    }

    al_set_clipping_rectangle(cx, cy, cw, ch);
    al_draw_line(screenL_ + 10, screenT_ + 64, screenR_ - 10, screenT_ + 64, rgb(40, 43, 50), 1);
}

// Middle of the screen: position, speed, lap and lap time.
void SteeringWheel::drawRaceNumbers(const Car& player, const RaceDirector& director) const {
    const float y = screenT_ + 70;

    const std::string pos = player.disqualified() ? "DSQ"
                            : player.retired()    ? "DNF"
                                                  : "P" + std::to_string(director.positionOf(player));
    Text::draw(screenL_ + 16, y, grey(), 12, ALLEGRO_ALIGN_LEFT, "POSITION");
    Text::draw(screenL_ + 16, y + 16, player.outOfRace() ? red() : white(), 46, ALLEGRO_ALIGN_LEFT, pos);
    if (!player.outOfRace()) {
        Text::draw(screenL_ + 20 + Text::width(pos, 46), y + 40, grey(), 16, ALLEGRO_ALIGN_LEFT,
                   "/" + std::to_string(director.order().size()));
    }

    Text::draw(cx_, y, white(), 60, ALLEGRO_ALIGN_CENTRE, fmt::format("%.0f", player.speedKmh()));
    Text::draw(cx_, y + 64, grey(), 12, ALLEGRO_ALIGN_CENTRE, "KM/H");

    const int lap = std::min(director.totalLaps(), player.lapsCompleted() + 1);
    const bool racing = director.phase() == RaceDirector::Phase::Racing && !player.finished() && !player.retired();
    Text::draw(screenR_ - 16, y, white(), 16, ALLEGRO_ALIGN_RIGHT,
               "LAP " + std::to_string(lap) + " / " + std::to_string(director.totalLaps()));
    Text::draw(screenR_ - 16, y + 20, white(), 26, ALLEGRO_ALIGN_RIGHT,
               fmt::lapTime(racing ? player.currentLapTime(director.raceTime()) : -1.0));
    Text::draw(screenR_ - 16, y + 54, purple(), 14, ALLEGRO_ALIGN_RIGHT, "BEST " + fmt::lapTime(player.bestLap()));

    al_draw_line(screenL_ + 10, screenT_ + 152, screenR_ - 10, screenT_ + 152, rgb(40, 43, 50), 1);
}

// Bottom of the screen: power unit stress, tyres, gaps. (The battery is the LED strip on top.)
void SteeringWheel::drawBottomRow(const Car& player, const RaceDirector& director) const {
    const float y = screenT_ + 158;
    const auto& order = director.order();
    const int position = director.positionOf(player);

    // Power unit stress: amber once it raises the failure risk, red when a failure is likely
    const PowerUnit& pu = player.powerUnit();
    const ALLEGRO_COLOR stressColor = pu.failureWarning(player.team().reliability) ? red()
                                      : pu.stress() >= PowerUnit::kStressCaution ? amber()
                                                                                 : green();
    Text::draw(screenL_ + 16, y, grey(), 12, ALLEGRO_ALIGN_LEFT, "PU STRESS");
    Text::draw(screenL_ + 16, y + 14, stressColor, 26, ALLEGRO_ALIGN_LEFT, fmt::format("%.0f%%", pu.stress()));

    // Tyres
    const TyreSet& tyres = player.tyres();
    const float tx = cx_ - 75;
    tyreIcon(tx, y + 18, 12, tyres.compound(), 13);
    Text::draw(tx + 20, y, white(), 13, ALLEGRO_ALIGN_LEFT, compoundName(tyres.compound()));
    Text::draw(cx_ + 80, y, white(), 13, ALLEGRO_ALIGN_RIGHT, fmt::format("%.0f%%", tyres.wear() * 100.0));
    bar(tx + 20, y + 19, cx_ + 80 - (tx + 20), 6, tyres.wear(),
        tyres.wear() < 0.5 ? green() : tyres.wear() < 0.75 ? amber() : red());
    const bool twoCompounds = player.compoundsUsed() >= 2;
    Text::draw(tx + 20, y + 28, twoCompounds ? green() : grey(), 12, ALLEGRO_ALIGN_LEFT,
               "COMPOUNDS " + std::to_string(player.compoundsUsed()) + "/2");

    // Gaps to the cars ahead and behind, right-aligned with the triangle at the end
    const double ahead = director.gapAhead(player);
    const double behind = director.gapBehind(player);
    const float gx = screenR_ - 28;
    triangle(gx + 2, y + 4, true, rgb(255, 120, 120));
    Text::draw(gx - 6, y, rgb(255, 120, 120), 15, ALLEGRO_ALIGN_RIGHT,
               position > 1 && ahead >= 0.0 ? order[position - 2]->driver().code + fmt::format("  %.1f s", ahead)
                                            : "--");
    triangle(gx + 2, y + 26, false, rgb(120, 220, 140));
    Text::draw(gx - 6, y + 21, rgb(120, 220, 140), 15, ALLEGRO_ALIGN_RIGHT,
               position < static_cast<int>(order.size()) && behind >= 0.0
                   ? order[position]->driver().code + fmt::format("  %.1f s", behind)
                   : "--");
}

void SteeringWheel::drawButtons(const Car& player, const Track& track, double clock) const {
    const PowerUnit& pu = player.powerUnit();
    const bool blink = std::fmod(clock, 0.6) < 0.3;
    const float upperY = screenT_ + 46, lowerY = screenT_ + 136;            // right column: W, P
    const float leftY[] = {screenT_ + 28, screenT_ + 87, screenT_ + 146};   // left column: E, Q, R

    // E: energy mode (always lit in the mode's colour)
    if (pu.powerCut()) {
        wheelButton(leftButtonsX_, leftY[0], "E", blink ? "POWER CUT" : "", true, red(), red());
    } else {
        wheelButton(leftButtonsX_, leftY[0], "E", energyModeName(pu.mode()), true, energyColor(pu.mode()),
                    energyColor(pu.mode()));
    }

    // Q: Boost, with a ring that empties as it runs out
    wheelButton(leftButtonsX_, leftY[1], "Q", "BOOST", pu.boosting(), orange(), pu.boosting() ? orange() : grey());
    if (pu.boosting()) {
        const float fraction = static_cast<float>(pu.boostLeft() / PowerUnit::kBoostDuration);
        al_draw_arc(leftButtonsX_, leftY[1], kButtonRadius + 5, -kPi / 2, 2 * kPi * fraction, orange(), 3);
    }

    // R: Overtake Mode, like W: the ring flashes while it can be used (within 1.0 s at the detection
    // line), the button is lit while it is on, and goes dark by itself at the next braking zone.
    const ALLEGRO_COLOR magenta = rgb(230, 70, 230);
    if (player.overtakeActive()) {
        wheelButton(leftButtonsX_, leftY[2], "R", "OVERTAKE +20%", true, magenta, magenta);
    } else if (player.overtakeAvailable()) {
        wheelButton(leftButtonsX_, leftY[2], "R", "OVERTAKE", false, magenta, magenta);
        if (blink) al_draw_circle(leftButtonsX_, leftY[2], kButtonRadius + 2, magenta, 3);
    } else {
        wheelButton(leftButtonsX_, leftY[2], "R", "OVERTAKE", false, magenta, grey());
    }

    // W: Straight Mode (open / ready in a zone / refused)
    const bool inZone = track.zoneAt(player.lapDistance()) >= 0 && player.cornerPhase() == CornerPhase::Approach &&
                        !player.inPitLane() && !player.finished();
    if (player.aero().isOpen()) {
        wheelButton(rightButtonsX_, upperY, "W", "STRAIGHT", true, cyan(), cyan());
    } else if (player.straightModeDeniedTimer() > 0.0) {
        wheelButton(rightButtonsX_, upperY, "W", "NO ZONE", false, cyan(), red());
        al_draw_circle(rightButtonsX_, upperY, kButtonRadius, red(), 3);
    } else if (inZone) {
        wheelButton(rightButtonsX_, upperY, "W", "READY", false, cyan(), cyan());
        if (blink) al_draw_circle(rightButtonsX_, upperY, kButtonRadius + 2, cyan(), 3);
    } else {
        wheelButton(rightButtonsX_, upperY, "W", "STRAIGHT", false, cyan(), grey());
    }

    // P: box this lap
    const bool boxing = player.pitRequested() || player.inPitLane();
    const bool closed = player.pitLaneClosed() && !boxing && !player.outOfRace();  // final lap
    wheelButton(rightButtonsX_, lowerY, "P", player.inPitLane() ? "PIT LANE" : closed ? "CLOSED" : "BOX", boxing,
                pitBlue(), boxing ? pitBlue() : closed ? dim() : grey());
}

// Warning lamps under the buttons: power unit stress and damage.
void SteeringWheel::drawLamps(const Car& player, double clock) const {
    const float y = bodyBottom_ - 20;
    // PU lamp: amber once stress starts to raise the failure risk, flashing red once the
    // chance of a failure this lap reaches 5% (that depends on the team's Reliability).
    const PowerUnit& pu = player.powerUnit();
    const bool blink = std::fmod(clock, 0.5) < 0.25;
    if (pu.failureWarning(player.team().reliability)) lamp(leftButtonsX_ - 14, y, "PU", red(), blink);
    else lamp(leftButtonsX_ - 14, y, "PU", amber(), pu.stress() >= PowerUnit::kStressCaution);

    const Damage d = player.damage();
    lamp(rightButtonsX_ - 20, y, "DMG", d == Damage::Heavy ? red() : amber(), d != Damage::None);
}

// The brake result above the wheel: a pill in the result colour that rises a little and fades out.
void SteeringWheel::drawBrakeResult(const Car& player) const {
    const double timer = player.brakeResultTimer();
    if (timer <= 0.0 || player.lastBrakeResult() == BrakeResult::None) return;
    const BrakeResult r = player.lastBrakeResult();
    std::string label = brakeResultName(r);
    if (r == BrakeResult::Late) label += "  LOCK-UP!";

    const float alpha = static_cast<float>(std::min(1.0, timer / 0.3));  // fade over the last 0.3 s
    const float rise = static_cast<float>((1.2 - timer) * 8.0);
    const ALLEGRO_COLOR c = resultColor(r);
    const float w = Text::width(label, 30) + 64, h = 44;
    const float x = cx_ - w / 2, y = top() - 62 - rise - resultLift_;
    al_draw_filled_rounded_rectangle(x, y, x + w, y + h, h / 2, h / 2, al_map_rgba_f(0.05f * alpha, 0.055f * alpha,
                                                                                      0.08f * alpha, 0.88f * alpha));
    al_draw_rounded_rectangle(x, y, x + w, y + h, h / 2, h / 2, fade(c, alpha), 2.5f);
    al_draw_filled_circle(x + 20, y + h / 2, 4, fade(c, alpha));
    al_draw_filled_circle(x + w - 20, y + h / 2, 4, fade(c, alpha));
    Text::draw(cx_, y + (h - Text::lineHeight(30)) / 2.0f, fade(c, alpha), 30, ALLEGRO_ALIGN_CENTRE, label);
}
