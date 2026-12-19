#include "race/HUD.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>

#include "car/Car.h"
#include "race/Camera.h"
#include "race/RaceDirector.h"
#include "race/RadioSystem.h"
#include "race/TeamOrders.h"
#include "ui/Format.h"
#include "ui/HudStyle.h"
#include "ui/TeamLogo.h"

using namespace hud;

namespace {

constexpr double kPitTimeShown = 4.0;   // seconds the final stop time stays up after release
constexpr double kPickerOpenTime = 2.5; // the tyre picker folds away after this long untouched
constexpr float kPickerH = 62, kPillH = 28;

ALLEGRO_COLOR teamColor(const Car& car) {
    const Rgb& c = car.team().primary;
    return rgb(c.r, c.g, c.b);
}

}  // namespace

HUD::HUD(const Track& track, int screenWidth, int screenHeight)
    : track_(track), width_(screenWidth), height_(screenHeight), wheel_(screenWidth, screenHeight) {
    miniW_ = 250;
    miniH_ = 180;
    miniX_ = width_ - miniW_ - 12;
    miniY_ = 12;

    // Fit the circuit into the mini-map box.
    double minX = std::numeric_limits<double>::max(), minY = minX;
    double maxX = -minX, maxY = -minX;
    for (const Vec2& p : track_.samples()) {
        minX = std::min(minX, p.x);
        minY = std::min(minY, p.y);
        maxX = std::max(maxX, p.x);
        maxY = std::max(maxY, p.y);
    }
    const double pad = 18.0;
    miniScale_ = std::min((miniW_ - 2 * pad) / (maxX - minX), (miniH_ - 2 * pad) / (maxY - minY));
    miniOrigin_ = {minX - (miniW_ / miniScale_ - (maxX - minX)) / 2, minY - (miniH_ / miniScale_ - (maxY - minY)) / 2};

    const auto& samples = track_.samples();
    for (size_t i = 0; i < samples.size(); i += 4) {
        const Vec2 m = toMiniMap(samples[i]);
        miniVerts_.push_back(static_cast<float>(m.x));
        miniVerts_.push_back(static_cast<float>(m.y));
    }
}

Vec2 HUD::toMiniMap(const Vec2& world) const {
    return {miniX_ + (world.x - miniOrigin_.x) * miniScale_, miniY_ + (world.y - miniOrigin_.y) * miniScale_};
}

void HUD::update(double dt, const Car& player) {
    wheel_.update(dt, player, track_);
    sinceRelease_ = player.pitPhase() == PitPhase::Leaving ? sinceRelease_ + dt : 0.0;

    // The tyre picker opens with the box call and with every change (< / >), and folds
    // into a small pill once the player has left it alone for a moment.
    const bool choosing = player.pitRequested() || player.pitPhase() == PitPhase::ToBox ||
                          player.pitPhase() == PitPhase::Stopped;
    if (choosing && (!wasChoosing_ || player.pitTyre() != lastPitTyre_)) pickerIdle_ = 0.0;
    else pickerIdle_ += dt;
    wasChoosing_ = choosing;
    lastPitTyre_ = player.pitTyre();

    const float panel = pitPanelHeight(player);
    wheel_.setResultLift(panel > 0.0f ? panel + 8.0f : 0.0f);
}

void HUD::draw(const Car& player, const std::vector<std::unique_ptr<Car>>& cars, const RaceDirector& director,
               const RadioSystem& radio, const TeamOrders& orders, const Camera& camera, double clock) const {
    drawCarLabels(player, cars, camera);
    drawTimingTower(player, director);
    drawMiniMap(player, cars);
    drawRadio(radio, orders, player, drawTrust(orders) + 8);
    drawStartLights(director);
    wheel_.draw(player, director, track_, clock);
    drawPitPanel(player);
    drawDuel(player, director);
    Text::draw(width_ - 12.0f, height_ - 22.0f, grey(), 13, ALLEGRO_ALIGN_RIGHT, "ESC pause");
}

// Driver codes above the cars on screen.
void HUD::drawCarLabels(const Car& player, const std::vector<std::unique_ptr<Car>>& cars,
                        const Camera& camera) const {
    for (const auto& car : cars) {
        const Vec2 p = camera.worldToScreen(car->worldPosition());
        if (p.x < -40 || p.x > width_ + 40 || p.y < -40 || p.y > height_ + 40) continue;
        const bool me = car.get() == &player;
        const std::string label = me ? "YOU" : car->driver().code;
        const float w = Text::width(label, 12) + 8;
        const float x = static_cast<float>(p.x) - w / 2, y = static_cast<float>(p.y) - 30;
        al_draw_filled_rounded_rectangle(x, y, x + w, y + 15, 3, 3, me ? rgb(255, 215, 0) : al_premul_rgba(0, 0, 0, 170));
        Text::draw(static_cast<float>(p.x), y + 1, me ? rgb(10, 10, 10) : white(), 12, ALLEGRO_ALIGN_CENTRE, label);
        if (car->spinning()) Text::draw(static_cast<float>(p.x), y - 16, red(), 12, ALLEGRO_ALIGN_CENTRE, "SPIN!");
        else if (car->contactTimer() > 0.0) Text::draw(static_cast<float>(p.x), y - 16, orange(), 12, ALLEGRO_ALIGN_CENTRE, "CONTACT!");
    }
}

void HUD::drawTimingTower(const Car& player, const RaceDirector& director) const {
    const float x = 12, y = 12, w = 214, rowH = 18;
    const auto& order = director.order();
    panel(x, y, w, 30 + rowH * order.size());

    const int lap = std::min(director.totalLaps(), director.leader() ? director.leader()->lapsCompleted() + 1 : 1);
    Text::draw(x + 10, y + 7, white(), 16, ALLEGRO_ALIGN_LEFT,
               director.phase() == RaceDirector::Phase::Racing
                   ? "LAP " + std::to_string(lap) + " / " + std::to_string(director.totalLaps())
                   : "STARTING GRID");
    if (director.chequeredFlag()) Text::draw(x + w - 10, y + 7, white(), 14, ALLEGRO_ALIGN_RIGHT, "FINISH");

    for (size_t i = 0; i < order.size(); ++i) {
        const Car& car = *order[i];
        const float ry = y + 30 + rowH * i;
        if (&car == &player) al_draw_filled_rectangle(x + 3, ry, x + w - 3, ry + rowH - 1, al_premul_rgba(255, 215, 0, 60));

        Text::draw(x + 26, ry + 2, car.outOfRace() ? grey() : white(), 14, ALLEGRO_ALIGN_RIGHT,
                   car.outOfRace() ? "-" : std::to_string(i + 1));
        al_draw_filled_rectangle(x + 33, ry + 3, x + 37, ry + rowH - 4, teamColor(car));
        Text::draw(x + 43, ry + 2, white(), 14, ALLEGRO_ALIGN_LEFT, car.driver().code);

        std::string gap;
        ALLEGRO_COLOR gapColor = grey();
        if (car.disqualified()) {
            gap = "DSQ";
            gapColor = red();
        } else if (car.retired()) {
            gap = "DNF";
            gapColor = red();
        } else if (car.inPitLane() && !car.finished()) {
            gap = "PIT";
            gapColor = pitBlue();
        } else if (director.phase() != RaceDirector::Phase::Racing) {
            gap = "";
        } else if (i == 0) {
            gap = car.finished() ? "WINNER" : "LEADER";
        } else if (int laps = director.lapsBehindLeader(car); laps > 0) {
            gap = "+" + std::to_string(laps) + (laps > 1 ? " LAPS" : " LAP");
        } else {
            gap = fmt::gap(director.gapToLeader(car));
        }
        Text::draw(x + 170, ry + 2, gapColor, 14, ALLEGRO_ALIGN_RIGHT, gap);
        tyreIcon(x + 193, ry + 9, 6.5f, car.tyres().compound(), 11);
    }
}

void HUD::drawMiniMap(const Car& player, const std::vector<std::unique_ptr<Car>>& cars) const {
    panel(miniX_, miniY_, miniW_, miniH_);
    al_draw_polyline(miniVerts_.data(), 2 * sizeof(float), static_cast<int>(miniVerts_.size() / 2),
                     ALLEGRO_LINE_JOIN_ROUND, ALLEGRO_LINE_CAP_CLOSED, rgb(200, 200, 205), 3.0f, 1.0f);
    const Vec2 start = toMiniMap(track_.centerAt(0.0));
    al_draw_filled_rectangle(start.x - 1.5f, start.y - 5, start.x + 1.5f, start.y + 5, white());

    for (const auto& car : cars) {
        if (car.get() == &player) continue;
        const Vec2 m = toMiniMap(car->worldPosition());
        if (car->retired()) al_draw_circle(m.x, m.y, 3.0f, grey(), 1.0f);  // parked beside the track
        else al_draw_filled_circle(m.x, m.y, 3.0f, teamColor(*car));
    }
    const Vec2 me = toMiniMap(player.worldPosition());
    al_draw_filled_circle(me.x, me.y, 5.5f, rgb(255, 215, 0));
    al_draw_circle(me.x, me.y, 5.5f, rgb(10, 10, 10), 1.5f);
    Text::draw(miniX_ + 8, miniY_ + 5, grey(), 13, ALLEGRO_ALIGN_LEFT, track_.name());
}

// Team radio card: "<SURNAME> RADIO" with the car number, the team emblem and colours, and the
// conversation in quotes, oldest at the top. The engineer speaks in white on the left,
// our driver in team colour on the right.
// Team trust under the mini-map: a bar with the 50 (tyre choice) and 70 (team swaps)
// marks, and a line saying what the current trust means.
float HUD::drawTrust(const TeamOrders& orders) const {
    const float x = miniX_, y = miniY_ + miniH_ + 8, w = miniW_, h = 42;
    panel(x, y, w, h);
    const int trust = orders.trust();
    const ALLEGRO_COLOR color = trust < TeamOrders::kTyreChoiceTrust ? red()
                                : trust < TeamOrders::kSwapTrust    ? amber()
                                                                    : green();
    Text::draw(x + 10, y + 6, grey(), 12, ALLEGRO_ALIGN_LEFT, "TEAM TRUST");
    const float bx = x + 92, bw = w - 92 - 44, by = y + 10;
    bar(bx, by, bw, 7, trust / 100.0, color);
    for (int mark : {TeamOrders::kTyreChoiceTrust, TeamOrders::kSwapTrust}) {
        const float mx = bx + bw * mark / 100.0f;
        al_draw_line(mx, by - 3, mx, by + 10, white(), 1.5f);
    }
    Text::draw(x + w - 10, y + 3, white(), 17, ALLEGRO_ALIGN_RIGHT, std::to_string(trust));
    if (orders.changeTimer() > 0.0) {
        const int d = orders.lastChange();
        const float a = static_cast<float>(std::min(1.0, orders.changeTimer()));
        float r, g, b;
        al_unmap_rgb_f(d >= 0 ? green() : red(), &r, &g, &b);
        Text::draw(x + w - 34, y + 4, al_map_rgba_f(r * a, g * a, b * a, a), 13, ALLEGRO_ALIGN_RIGHT,
                   (d >= 0 ? "+" : "") + std::to_string(d));
    }
    std::string meaning;
    if (trust < TeamOrders::kTyreChoiceTrust) {
        meaning = "Team picks your tyres, stops +" + fmt::format("%.1f", orders.pitPenalty()) + " s";
    } else if (trust < TeamOrders::kSwapTrust) {
        meaning = "You pick your tyres";
    } else {
        meaning = "Team swaps you past teammate";
    }
    Text::draw(x + 10, y + 23, trust < TeamOrders::kTyreChoiceTrust ? red() : grey(), 12, ALLEGRO_ALIGN_LEFT, meaning);
    return y + h;
}

void HUD::drawRadio(const RadioSystem& radio, const TeamOrders& orders, const Car& player, float top) const {
    const auto& messages = radio.messages();
    const TeamQuestion* question = orders.question();
    if (messages.empty() && question == nullptr) return;

    const Rgb& tc = player.team().primary;
    const ALLEGRO_COLOR team = rgb(tc.r, tc.g, tc.b);
    const float w = miniW_, x = miniX_, y = top;  // as wide as the mini-map
    const float pad = 12, textW = w - 2 * pad - 16, lineH = 16, headerH = 60;
    constexpr int kTextSize = 13;

    // Lay out the text first so the card fits it.
    struct Line {
        std::string text;
        bool driver;
        float alpha;
    };
    std::vector<Line> lines;
    std::vector<float> gaps;  // extra space before each line (between messages)
    for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
        const float alpha = static_cast<float>(std::clamp(it->timeLeft, 0.0, 1.0));
        std::string quoted = "\"" + fmt::upper(it->text) + "\"";
        bool first = true;
        for (const std::string& l : Text::wrap(quoted, kTextSize, textW)) {
            lines.push_back({l, it->speaker == Speaker::Driver, alpha});
            gaps.push_back(first && lines.size() > 1 ? 6.0f : 0.0f);
            first = false;
        }
    }
    float h = headerH + 10;
    for (float g : gaps) h += lineH + g;
    constexpr float kQuestionH = 38;
    if (question != nullptr) h += kQuestionH;

    al_draw_filled_rounded_rectangle(x, y, x + w, y + h, 12, 12, rgb(20, 22, 28));
    al_draw_rounded_rectangle(x, y, x + w, y + h, 12, 12, rgb(70, 74, 84), 1.5f);

    // Speed streak behind the number: team colour fading out to the right.
    {
        const float sx = x + 8, sy = y + 28, ex = x + w - 80;
        ALLEGRO_VERTEX v[4];
        const ALLEGRO_COLOR solid = al_map_rgba_f(tc.r / 255.0f * 0.55f, tc.g / 255.0f * 0.55f, tc.b / 255.0f * 0.55f, 0.55f);
        const ALLEGRO_COLOR clear = al_map_rgba_f(0, 0, 0, 0);
        v[0] = {sx + 8, sy, 0, 0, 0, solid};
        v[1] = {ex + 8, sy, 0, 0, 0, clear};
        v[2] = {sx, sy + 20, 0, 0, 0, solid};
        v[3] = {ex, sy + 20, 0, 0, 0, clear};
        al_draw_prim(v, nullptr, nullptr, 0, 4, ALLEGRO_PRIM_TRIANGLE_STRIP);
        for (int i = 0; i < 3; ++i) {  // thin streaks
            const float ly = sy + 3 + i * 6.5f;
            al_draw_line(sx + 30 + 18 * i, ly, ex - 30 - 22 * i, ly, al_premul_rgba(255, 255, 255, 22), 1.2f);
        }
    }
    Text::draw(x + 12, y + 6, team, 46, ALLEGRO_ALIGN_LEFT, std::to_string(player.driver().number));

    // "<SURNAME>" over "RADIO", right-aligned, with the team emblem beside RADIO.
    const std::string& name = player.driver().name;
    const std::string surname = fmt::upper(name.substr(name.find_last_of(' ') + 1));
    Text::draw(x + w - pad, y + 6, team, 20, ALLEGRO_ALIGN_RIGHT, surname);
    Text::draw(x + w - pad, y + 29, white(), 20, ALLEGRO_ALIGN_RIGHT, "RADIO");
    TeamLogo::draw(player.team().id, x + w - pad - Text::width("RADIO", 20) - 20, y + 40, 30);

    float ly = y + headerH + 4;
    for (size_t i = 0; i < lines.size(); ++i) {
        ly += gaps[i];
        const Line& l = lines[i];
        const ALLEGRO_COLOR base = l.driver ? team : white();
        float r, g, b;
        al_unmap_rgb_f(base, &r, &g, &b);
        const ALLEGRO_COLOR c = al_map_rgba_f(r * l.alpha, g * l.alpha, b * l.alpha, l.alpha);
        if (l.driver) Text::draw(x + w - pad, ly, c, kTextSize, ALLEGRO_ALIGN_RIGHT, l.text);
        else Text::draw(x + pad, ly, c, kTextSize, ALLEGRO_ALIGN_LEFT, l.text);
        ly += lineH;
    }

    // A team order waiting for an answer: Y / N and the time left.
    if (question != nullptr) {
        const float qy = y + h - kQuestionH + 2;
        al_draw_line(x + pad, qy, x + w - pad, qy, dim(), 1.0f);
        keyChip(x + pad, qy + 8, "Y");
        Text::draw(x + pad + 24, qy + 10, white(), 13, ALLEGRO_ALIGN_LEFT, "YES");
        keyChip(x + pad + 70, qy + 8, "N");
        Text::draw(x + pad + 94, qy + 10, white(), 13, ALLEGRO_ALIGN_LEFT, "NO");
        const float bx = x + pad + 130, bw = w - pad - (pad + 130);
        bar(bx, qy + 14, bw, 5, question->timeLeft / question->window, team);
    }
}

bool HUD::pitPickerOpen(const Car& player) const {
    const PitPhase phase = player.pitPhase();
    const bool choosing = player.pitRequested() || phase == PitPhase::ToBox || phase == PitPhase::Stopped;
    return choosing && pickerIdle_ < kPickerOpenTime && !player.pitTyreConfirmed();  // ENTER folds it at once
}

float HUD::pitPanelHeight(const Car& player) const {
    if (player.duelOpen()) return 0.0f;  // the duel prompt needs the space (and the arrow keys)
    const PitPhase phase = player.pitPhase();
    const bool choosing = player.pitRequested() || phase == PitPhase::ToBox || phase == PitPhase::Stopped;
    const bool leaving = phase == PitPhase::Leaving && sinceRelease_ <= kPitTimeShown;
    if (!choosing && !leaving) return 0.0f;
    return pitPickerOpen(player) ? kPickerH : kPillH;
}

// Pit stop panel, centred just above the steering wheel.
//   open:   tyre choice (< / >), and during the stop a timer counting up from 0.00
//   folded: a small pill with the chosen tyre (or the stop time); < / > opens it again
// After the release the final time stays up for a few seconds, in green.
void HUD::drawPitPanel(const Car& player) const {
    const float h = pitPanelHeight(player);
    if (h <= 0.0f) return;
    const PitPhase phase = player.pitPhase();
    const bool leaving = phase == PitPhase::Leaving;
    const bool timing = phase == PitPhase::Stopped || leaving;
    const float cx = width_ / 2.0f, y = wheel_.top() - h - 8;
    const std::string time = fmt::format("%.2f", player.pitStopElapsed());
    const ALLEGRO_COLOR timeColor = leaving ? green() : white();

    if (pitPickerOpen(player)) {
        const float w = 300, x = cx - w / 2;
        panel(x, y, w, h);
        if (timing) {
            Text::draw(x + 12, y + 8, pitBlue(), 14, ALLEGRO_ALIGN_LEFT, "PIT STOP");
            Text::draw(x + w - 26, y + 2, timeColor, 24, ALLEGRO_ALIGN_RIGHT, time);
            Text::draw(x + w - 12, y + 10, grey(), 14, ALLEGRO_ALIGN_RIGHT, "s");
        } else {
            const std::string action = player.tyreChoiceLocked() ? " - team picks tyres" : " - choose tyres";
            Text::draw(x + 12, y + 8, pitBlue(), 14, ALLEGRO_ALIGN_LEFT,
                       player.waitingForBox() ? "DOUBLE STACK - wait for " + player.teammate()->driver().code
                       : player.inPitLane()   ? "PIT LANE" + action
                                              : "BOX THIS LAP" + action);
        }
        if (!player.tyreChoiceLocked()) {
            keyChip(x + 12, y + 34, "<");
            keyChip(x + w - 30, y + 34, ">");
            if (!timing) {  // ENTER locks the choice in
                Text::draw(x + w - 12, y + 9, grey(), 12, ALLEGRO_ALIGN_RIGHT, "OK");
                keyChip(x + w - 12 - Text::width("OK", 12) - 4 - (Text::width("ENTER", 13) + 8), y + 6, "ENTER");
            }
        }
        const Compound options[] = {Compound::Soft, Compound::Medium, Compound::Hard};
        for (int i = 0; i < 3; ++i) {
            chip(x + 40 + i * 76, y + 33, 70, compoundName(options[i]), player.pitTyre() == options[i],
                 compoundColor(options[i]));
        }
        return;
    }

    // Folded pill: [title] [tyre] [time or < > hint]
    const std::string title = leaving                       ? "PIT STOP DONE"
                              : player.waitingForBox()      ? "DOUBLE STACK - WAIT"
                              : phase == PitPhase::Stopped  ? "PIT STOP"
                              : player.inPitLane()          ? "PIT LANE"
                                                            : "BOX THIS LAP";
    const std::string tyre = compoundName(player.pitTyre());
    const float titleW = Text::width(title, 14), tyreW = Text::width(tyre, 14) + 22;
    const bool confirmed = player.pitTyreConfirmed();
    const float enterW = Text::width("ENTER", 13) + 8;
    const float tailW = timing ? Text::width(time + " s", 16)
                        : player.tyreChoiceLocked() ? Text::width("TEAM", 14)
                        : confirmed                ? 16
                                                   : 44 + 4 + enterW;
    const float w = 14 + titleW + 14 + tyreW + 14 + tailW + 14, x = cx - w / 2;
    al_draw_filled_rounded_rectangle(x, y, x + w, y + h, h / 2, h / 2, al_premul_rgba(12, 14, 20, 215));
    al_draw_rounded_rectangle(x, y, x + w, y + h, h / 2, h / 2, pitBlue(), 1.5f);
    float px = x + 14;
    Text::draw(px, y + 6, pitBlue(), 14, ALLEGRO_ALIGN_LEFT, title);
    px += titleW + 14;
    tyreIcon(px + 7, y + h / 2, 6.5f, player.pitTyre(), 11);
    Text::draw(px + 18, y + 6, white(), 14, ALLEGRO_ALIGN_LEFT, tyre);
    px += tyreW + 14;
    if (timing) {
        Text::draw(px, y + 5, timeColor, 16, ALLEGRO_ALIGN_LEFT, time + " s");
    } else if (player.tyreChoiceLocked()) {
        Text::draw(px, y + 6, grey(), 14, ALLEGRO_ALIGN_LEFT, "TEAM");
    } else if (confirmed) {
        // A green tick: the tyre is locked in
        const float cy = y + h / 2;
        al_draw_line(px + 1, cy, px + 6, cy + 5, green(), 2.5f);
        al_draw_line(px + 6, cy + 5, px + 15, cy - 5, green(), 2.5f);
    } else {
        keyChip(px, y + 5, "<");
        keyChip(px + 22, y + 5, ">");
        keyChip(px + 48, y + 5, "ENTER");
    }
}

// Duel prompt above the wheel: who we are fighting, a countdown, and the two sides to pick
// (each labelled inside / outside for this corner). Then the result for a moment.
void HUD::drawDuel(const Car& player, const RaceDirector& director) const {
    const Duel* duel = director.duels().duelFor(player);
    if (duel == nullptr) return;
    const bool attacking = duel->attacker == &player;
    const Car& rival = attacking ? *duel->defender : *duel->attacker;
    const ALLEGRO_COLOR roleColor = attacking ? orange() : pitBlue();
    const float lift = pitPanelHeight(player);
    const float cx = width_ / 2.0f;
    const float bottom = wheel_.top() - 62 - (lift > 0.0f ? lift + 8 : 0.0f) - 8;  // above the brake result

    if (duel->outcome == DuelOutcome::Pending) {
        const float w = 380, h = 94, x = cx - w / 2, y = bottom - h;
        panel(x, y, w, h);
        al_draw_rounded_rectangle(x, y, x + w, y + h, 6, 6, roleColor, 2);
        Text::draw(x + 14, y + 7, roleColor, 18, ALLEGRO_ALIGN_LEFT, attacking ? "ATTACK" : "DEFEND");
        Text::draw(x + 14 + Text::width(attacking ? "ATTACK" : "DEFEND", 18) + 10, y + 9, white(), 15,
                   ALLEGRO_ALIGN_LEFT, (attacking ? "on " : "against ") + rival.driver().code);
        Text::draw(x + w - 14, y + 10, duel->kind == DuelKind::Straight ? cyan() : grey(), 13, ALLEGRO_ALIGN_RIGHT,
                   duel->kind == DuelKind::Straight ? "SLIPSTREAM - pick a side" : "pick a side");
        // Countdown bar
        const float left = static_cast<float>(std::clamp(duel->timeLeft / std::max(0.01, duel->window), 0.0, 1.0));
        al_draw_filled_rectangle(x + 14, y + 32, x + w - 14, y + 35, dim());
        al_draw_filled_rectangle(x + 14, y + 32, x + 14 + (w - 28) * left, y + 35, roleColor);
        // The two sides, read as   IN <-  |  -> OUT   (or OUT <- | -> IN for a left-hander):
        // the arrow is the key to press, the big word is the line it takes.
        const Side chosen = player.duelSide();
        const float ty = y + 44, th = 40;
        al_draw_line(cx, ty + 4, cx, ty + th - 4, dim(), 2.0f);
        for (Side side : {Side::Left, Side::Right}) {
            const bool right = side == Side::Right;
            const bool inside = side == duel->inside;
            const float tw = w / 2 - 24, tx = right ? cx + 10 : cx - 10 - tw;
            const bool picked = chosen == side;
            if (picked) {
                al_draw_filled_rounded_rectangle(tx, ty, tx + tw, ty + th, 6, 6, roleColor);
            } else {
                // The inside is the usual move: its tile is a touch brighter.
                al_draw_filled_rounded_rectangle(tx, ty, tx + tw, ty + th, 6, 6,
                                                 inside ? al_premul_rgba(255, 255, 255, 22) : al_premul_rgba(255, 255, 255, 6));
                al_draw_rounded_rectangle(tx, ty, tx + tw, ty + th, 6, 6, inside ? white() : dim(), 1.5f);
            }
            const ALLEGRO_COLOR ink = picked ? rgb(15, 15, 20) : white();
            // Arrow next to the divider, pointing out to its side.
            const float dir = right ? 1.0f : -1.0f;
            const float ax = right ? tx + 16 : tx + tw - 16, ay = ty + th / 2;
            al_draw_line(ax, ay, ax + dir * 26, ay, ink, 4.0f);
            al_draw_filled_triangle(ax + dir * 36, ay, ax + dir * 24, ay - 9, ax + dir * 24, ay + 9, ink);
            // The word at the outer end of the tile.
            const std::string word = inside ? "IN" : "OUT";
            Text::draw(right ? tx + tw - 14 : tx + 14, ty + 6, ink, 26, right ? ALLEGRO_ALIGN_RIGHT : ALLEGRO_ALIGN_LEFT, word);
        }
        return;
    }

    if (duel->shownFor <= 0.0) return;
    // Result pill, coloured from the player's point of view.
    std::string label;
    ALLEGRO_COLOR c = amber();
    switch (duel->outcome) {
        case DuelOutcome::Pass:
            if (duel->kind == DuelKind::TeamOrder) {
                label = attacking ? "THROUGH" : "LET BY";
                c = attacking ? green() : amber();
            } else {
                label = attacking ? "OVERTAKE!" : "OVERTAKEN";
                c = attacking ? green() : red();
            }
            break;
        case DuelOutcome::Held:
            label = attacking ? (duel->attack == Side::None ? "NO ATTACK" : "HELD UP") : "DEFENDED!";
            c = attacking ? amber() : green();
            break;
        case DuelOutcome::Contact:
            label = "CONTACT!";
            c = red();
            break;
        case DuelOutcome::Pending:
            break;
    }
    const auto sideName = [duel](Side s) { return s == Side::None ? "-" : s == duel->inside ? "IN" : "OUT"; };
    const Side mine = attacking ? duel->attack : duel->cover;
    const Side theirs = attacking ? duel->cover : duel->attack;
    std::string detail = std::string("you ") + sideName(mine) + "  /  " + rival.driver().code + " " + sideName(theirs);
    if (duel->kind == DuelKind::Mistake) {
        const std::string what = duel->spin ? "spun" : "locked up";
        detail = attacking ? rival.driver().code + " " + what : "you " + what;
    } else if (duel->kind == DuelKind::TeamOrder) {
        detail = "team orders: " + rival.driver().code;
    } else if (duel->kind == DuelKind::Straight && duel->outcome == DuelOutcome::Pass) {
        detail += "  (straight)";
    }
    const float alpha = static_cast<float>(std::min(1.0, duel->shownFor / 0.3));
    float r, g, b;
    al_unmap_rgb_f(c, &r, &g, &b);
    const ALLEGRO_COLOR faded = al_map_rgba_f(r * alpha, g * alpha, b * alpha, alpha);
    const float w = std::max(Text::width(label, 26), Text::width(detail, 13)) + 56, h = 58;
    const float x = cx - w / 2, y = bottom - h;
    al_draw_filled_rounded_rectangle(x, y, x + w, y + h, 14, 14, al_map_rgba_f(0.05f * alpha, 0.055f * alpha, 0.08f * alpha, 0.9f * alpha));
    al_draw_rounded_rectangle(x, y, x + w, y + h, 14, 14, faded, 2.5f);
    Text::draw(cx, y + 6, faded, 26, ALLEGRO_ALIGN_CENTRE, label);
    Text::draw(cx, y + 38, al_map_rgba_f(0.75f * alpha, 0.75f * alpha, 0.78f * alpha, alpha), 13, ALLEGRO_ALIGN_CENTRE, detail);
}

void HUD::drawStartLights(const RaceDirector& director) const {
    const bool lightsPhase = director.phase() == RaceDirector::Phase::StartLights;
    const bool justStarted = !lightsPhase && director.raceTime() < 1.5;
    if (!lightsPhase && !justStarted) return;

    const float r = 20, gap = 14, w = RaceDirector::kLights * (2 * r + gap) + gap;
    const float x = width_ / 2.0f - w / 2, y = 14;
    panel(x, y, w, 2 * r + 2 * gap);
    for (int i = 0; i < RaceDirector::kLights; ++i) {
        const float cx = x + gap + r + i * (2 * r + gap), cy = y + gap + r;
        ALLEGRO_COLOR c = rgb(50, 50, 55);
        if (lightsPhase && i < director.lightsOn()) c = rgb(230, 30, 30);
        if (justStarted) c = rgb(60, 220, 100);
        al_draw_filled_circle(cx, cy, r, c);
    }
}
