#include "scenes/TeamDrawScene.h"

#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>

#include "core/Game.h"
#include "core/Random.h"
#include "data/Roster.h"
#include "race/RaceResults.h"
#include "track/Track.h"
#include "ui/HudStyle.h"
#include "ui/TeamLogo.h"
#include "ui/Text.h"

using namespace hud;

namespace {

constexpr double kStripTime = 3.2;    // seconds the team cards slide
constexpr int kStripLoops = 2;        // full turns of the strip before it stops
constexpr double kDriverTime = 1.9;   // seconds of the driver draw
constexpr float kCardW = 170, kCardH = 230, kCardGap = 20;
constexpr float kStripTop = 96;
constexpr float kDriverW = 220, kDriverH = 150, kLowerTop = 372;

ALLEGRO_COLOR color(const Rgb& c, float alpha = 1.0f) {
    return al_map_rgba_f(c.r / 255.0f * alpha, c.g / 255.0f * alpha, c.b / 255.0f * alpha, alpha);
}

ALLEGRO_COLOR faded(ALLEGRO_COLOR c, float alpha) {
    float r, g, b, a;
    al_unmap_rgba_f(c, &r, &g, &b, &a);
    return al_map_rgba_f(r * alpha, g * alpha, b * alpha, a * alpha);
}

double easeOut(double k) {
    k = std::clamp(k, 0.0, 1.0);
    return 1.0 - std::pow(1.0 - k, 3.0);
}

// Ten small blocks, `value` of them lit.
void statBlocks(float x, float y, int value, ALLEGRO_COLOR lit) {
    for (int i = 0; i < 10; ++i) {
        const float bx = x + i * 15.0f;
        al_draw_filled_rounded_rectangle(bx, y, bx + 12, y + 12, 2, 2, i < value ? lit : rgb(45, 48, 56));
    }
}

}  // namespace

TeamDrawScene::TeamDrawScene(Game& game, const GameOptions& options) : Scene(game) {
    game_.music().play("f1_theme", true);  // already playing when coming from the circuit selection
    const Roster& roster = game_.roster();
    for (const Team& t : roster.teams()) teams_.push_back(&t);

    // The draw itself: a random team, then one of its drivers. The teams of the last few draws
    // sit this one out, so the same team never comes up twice in a row (except with --seed,
    // which must replay the same draw).
    Random& rng = game_.rng();
    std::vector<int> candidates;
    for (int i = 0; i < static_cast<int>(teams_.size()); ++i) {
        const auto& recent = game_.settings().recentTeams;
        const bool skip = options.seed == 0 && std::find(recent.begin(), recent.end(), teams_[i]->id) != recent.end();
        if (!skip) candidates.push_back(i);
    }
    if (candidates.empty()) {
        for (int i = 0; i < static_cast<int>(teams_.size()); ++i) candidates.push_back(i);
    }
    teamPick_ = candidates[rng.range(0, static_cast<int>(candidates.size()) - 1)];
    if (options.seed == 0) game_.rememberDrawnTeam(teams_[teamPick_]->id);
    for (const Driver& d : roster.drivers()) {
        if (d.teamId == teams_[teamPick_]->id) drivers_.push_back(&d);
    }
    driverPick_ = drivers_.size() > 1 ? rng.range(0, static_cast<int>(drivers_.size()) - 1) : 0;
    startCard_ = rng.range(0, static_cast<int>(teams_.size()) - 1);

    // The light jumps between the two driver cards, slower and slower, and ends on the pick.
    double t = 0.0, gap = 0.07;
    while (t + gap < kDriverTime - 0.2) {
        t += gap;
        flips_.push_back(t);
        gap *= 1.28;
    }
    firstLit_ = (driverPick_ + static_cast<int>(flips_.size())) % 2;

    // Where the drawn driver starts on this circuit.
    Track track;
    std::string error;
    if (track.load(options.trackPath, error)) {
        trackName_ = track.name();
        const auto& grid = track.grid();
        if (!drivers_.empty()) {
            const auto it = std::find(grid.begin(), grid.end(), drivers_[driverPick_]->code);
            if (it != grid.end()) gridSlot_ = static_cast<int>(it - grid.begin());
        }
    }
}

void TeamDrawScene::handleInput(const ALLEGRO_EVENT& event) {
    if (event.type != ALLEGRO_EVENT_KEY_DOWN) return;
    const int key = event.keyboard.keycode;
    if (stage_ != Stage::Done) {
        if (key == ALLEGRO_KEY_SPACE || key == ALLEGRO_KEY_ENTER) {
            stage_ = Stage::Done;  // skip the animation
            time_ = 0.0;
        }
        return;
    }
    if (key == ALLEGRO_KEY_ENTER && !drivers_.empty()) game_.startRace(drivers_[driverPick_]->code);
}

void TeamDrawScene::update(double dt) {
    clock_ += dt;
    time_ += dt;
    if (stage_ == Stage::Teams && time_ >= kStripTime + 0.5) {
        stage_ = Stage::Drivers;
        time_ = 0.0;
    } else if (stage_ == Stage::Drivers && time_ >= kDriverTime + 0.3) {
        stage_ = Stage::Done;
        time_ = 0.0;
    }
}

double TeamDrawScene::stripOffset() const {
    const int n = static_cast<int>(teams_.size());
    const int travel = kStripLoops * n + ((teamPick_ - startCard_) % n + n) % n;
    const double k = stage_ == Stage::Teams ? easeOut(time_ / kStripTime) : 1.0;
    return startCard_ + travel * k;
}

int TeamDrawScene::litDriver() const {
    if (stage_ == Stage::Done) return driverPick_;
    if (stage_ == Stage::Teams) return -1;
    const int flips = static_cast<int>(std::count_if(flips_.begin(), flips_.end(), [this](double f) { return f <= time_; }));
    return (firstLit_ + flips) % 2;
}

void TeamDrawScene::draw() {
    al_clear_to_color(rgb(14, 15, 20));
    const float cx = Game::kWidth / 2.0f;
    const Team& team = *teams_[teamPick_];
    const bool teamKnown = stage_ != Stage::Teams;

    // Once the team is known, its colour sweeps across the background.
    if (teamKnown) {
        const float a = std::min(1.0f, static_cast<float>(stage_ == Stage::Drivers ? time_ / 0.5 : 1.0));
        ALLEGRO_VERTEX v[4];
        const ALLEGRO_COLOR solid = color(accentColor(team), 0.22f * a), clear = al_map_rgba_f(0, 0, 0, 0);
        v[0] = {0, 0, 0, 0, 0, solid};
        v[1] = {static_cast<float>(Game::kWidth), 0, 0, 0, 0, clear};
        v[2] = {0, static_cast<float>(Game::kHeight), 0, 0, 0, solid};
        v[3] = {static_cast<float>(Game::kWidth), static_cast<float>(Game::kHeight), 0, 0, 0, clear};
        al_draw_prim(v, nullptr, nullptr, 0, 4, ALLEGRO_PRIM_TRIANGLE_STRIP);
    }

    Text::draw(cx, 22, white(), 32, ALLEGRO_ALIGN_CENTRE, "TEAM DRAW");
    Text::draw(cx, 62, grey(), 15, ALLEGRO_ALIGN_CENTRE,
               trackName_.empty() ? "Your team for this race" : "Your team for this race at " + trackName_);

    // The strip of team cards, sliding left; the middle one is the pick.
    const int n = static_cast<int>(teams_.size());
    const double offset = stripOffset();
    const float spacing = kCardW + kCardGap;
    for (int i = 0; i < n; ++i) {
        double r = std::fmod(i - offset, static_cast<double>(n));
        if (r < -n / 2.0) r += n;
        if (r >= n / 2.0) r -= n;
        const float x = cx + static_cast<float>(r) * spacing;
        if (x < -kCardW || x > Game::kWidth + kCardW) continue;
        const bool middle = std::fabs(r) < 0.5;
        float alpha = 1.0f;
        if (teamKnown && i != teamPick_) alpha = 0.3f;
        else if (!teamKnown) alpha = std::max(0.45f, 1.0f - static_cast<float>(std::fabs(r)) * 0.18f);
        drawTeamCard(x, kStripTop, *teams_[i], alpha, teamKnown && middle);
    }
    // The pointer above the middle card
    al_draw_filled_triangle(cx - 10, kStripTop - 16, cx + 10, kStripTop - 16, cx, kStripTop - 4, white());

    // The two drivers, then the stats.
    if (teamKnown && drivers_.size() >= 1) {
        const float appear = std::min(1.0f, static_cast<float>(stage_ == Stage::Drivers ? time_ / 0.3 : 1.0));
        const int lit = litDriver();
        for (size_t i = 0; i < drivers_.size() && i < 2; ++i) {
            const float x = 90 + i * (kDriverW + 20);
            const bool on = static_cast<int>(i) == lit;
            const float a = appear * (stage_ == Stage::Done && !on ? 0.35f : 1.0f);
            drawDriverCard(x, kLowerTop, *drivers_[i], team, on, a);
        }
    }
    if (stage_ == Stage::Done && !drivers_.empty()) {
        drawStats(610, kLowerTop - 4, team, *drivers_[driverPick_]);
        const float pulse = 0.65f + 0.35f * static_cast<float>(std::sin(clock_ * 4.0));
        Text::draw(cx, 664, faded(white(), pulse), 20, ALLEGRO_ALIGN_CENTRE, "ENTER   start the race");
    } else {
        Text::draw(cx, 670, grey(), 14, ALLEGRO_ALIGN_CENTRE, "SPACE   skip");
    }
}

void TeamDrawScene::drawTeamCard(float cx, float top, const Team& team, float alpha, bool chosen) const {
    const float x = cx - kCardW / 2, y = top;
    if (chosen) {  // glow
        for (int i = 3; i >= 1; --i) {
            const float g = i * 5.0f;
            al_draw_filled_rounded_rectangle(x - g, y - g, x + kCardW + g, y + kCardH + g, 14 + g, 14 + g,
                                             color(accentColor(team), 0.10f));
        }
    }
    al_draw_filled_rounded_rectangle(x, y, x + kCardW, y + kCardH, 12, 12, faded(rgb(26, 28, 35), alpha));
    // Team colour band at the top, a thin secondary line under it
    al_draw_filled_rounded_rectangle(x, y, x + kCardW, y + 16, 12, 12, color(team.primary, alpha));
    al_draw_filled_rectangle(x, y + 8, x + kCardW, y + 16, color(team.primary, alpha));
    al_draw_filled_rectangle(x, y + 16, x + kCardW, y + 19, color(team.secondary, alpha));
    TeamLogo::draw(team.id, cx, y + 92, 92, alpha);
    Text::draw(cx, y + 156, faded(white(), alpha), 20, ALLEGRO_ALIGN_CENTRE, team.name);
    Text::draw(cx, y + 186, faded(grey(), alpha), 14, ALLEGRO_ALIGN_CENTRE, team.id);
    al_draw_rounded_rectangle(x, y, x + kCardW, y + kCardH, 12, 12,
                              chosen ? color(accentColor(team)) : faded(rgb(70, 74, 84), alpha), chosen ? 3.0f : 1.5f);
}

void TeamDrawScene::drawDriverCard(float x, float y, const Driver& driver, const Team& team, bool lit,
                                   float alpha) const {
    al_draw_filled_rounded_rectangle(x, y, x + kDriverW, y + kDriverH, 12, 12,
                                     lit ? color(accentColor(team), 0.25f * alpha) : faded(rgb(26, 28, 35), alpha));
    al_draw_rounded_rectangle(x, y, x + kDriverW, y + kDriverH, 12, 12,
                              lit ? color(accentColor(team), alpha) : faded(rgb(70, 74, 84), alpha), lit ? 3.0f : 1.5f);
    Text::draw(x + 16, y + 10, color(accentColor(team), alpha), 54, ALLEGRO_ALIGN_LEFT, std::to_string(driver.number));
    Text::draw(x + kDriverW - 16, y + 18, faded(white(), alpha), 28, ALLEGRO_ALIGN_RIGHT, driver.code);
    const std::string& name = driver.name;
    const size_t space = name.find_last_of(' ');
    Text::draw(x + 16, y + 84, faded(grey(), alpha), 15, ALLEGRO_ALIGN_LEFT, name.substr(0, space));
    Text::draw(x + 16, y + 104, faded(white(), alpha), 22, ALLEGRO_ALIGN_LEFT,
               space == std::string::npos ? name : name.substr(space + 1));
}

void TeamDrawScene::drawStats(float x, float y, const Team& team, const Driver& driver) const {
    const float w = 580, h = 268;
    panel(x, y, w, h);
    al_draw_filled_rectangle(x, y, x + 5, y + h, color(accentColor(team)));
    Text::draw(x + 22, y + 14, color(accentColor(team)), 26, ALLEGRO_ALIGN_LEFT, team.name);
    Text::draw(x + w - 18, y + 20, white(), 18, ALLEGRO_ALIGN_RIGHT, driver.name + "  #" + std::to_string(driver.number));

    const ALLEGRO_COLOR lit = color(accentColor(team));
    const auto row = [&](float rx, float ry, const std::string& label, int value) {
        Text::draw(rx, ry, grey(), 14, ALLEGRO_ALIGN_LEFT, label);
        statBlocks(rx + 112, ry + 3, value, lit);
        Text::draw(rx + 270, ry, white(), 14, ALLEGRO_ALIGN_RIGHT, std::to_string(value));
    };
    float ry = y + 64;
    Text::draw(x + 22, ry, white(), 15, ALLEGRO_ALIGN_LEFT, "CAR");
    Text::draw(x + 304, ry, white(), 15, ALLEGRO_ALIGN_LEFT, "DRIVER");
    ry += 28;
    row(x + 22, ry, "Straight speed", team.straightSpeed);
    row(x + 304, ry, "Consistency", driver.consistency);
    ry += 26;
    row(x + 22, ry, "Cornering", team.cornering);
    row(x + 304, ry, "Attack", driver.attack);
    ry += 26;
    row(x + 22, ry, "Reliability", team.reliability);
    row(x + 304, ry, "Defense", driver.defense);
    ry += 26;
    row(x + 22, ry, "Pit crew", team.pitCrew);

    ry += 42;
    al_draw_line(x + 22, ry - 12, x + w - 22, ry - 12, dim(), 1.0f);
    const std::string grid = gridSlot_ >= 0 ? "Starts P" + std::to_string(gridSlot_ + 1) + " on the grid" : "";
    Text::draw(x + 22, ry, white(), 16, ALLEGRO_ALIGN_LEFT, grid);
    Text::draw(x + w - 22, ry, grey(), 14, ALLEGRO_ALIGN_RIGHT, "Team trust starts at 50");
}
