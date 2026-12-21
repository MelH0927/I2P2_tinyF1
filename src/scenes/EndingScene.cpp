#include "scenes/EndingScene.h"

#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/Game.h"
#include "ui/Format.h"
#include "ui/HudStyle.h"
#include "ui/TeamLogo.h"
#include "ui/Text.h"

using namespace hud;

namespace {

constexpr float kRowH = 24;
constexpr float kTableTop = 96;
constexpr double kRowStagger = 0.035;  // the table rows appear one after another
constexpr float kCardW = 740;           // the stat tiles and the radio card on the headline page

ALLEGRO_COLOR color(const Rgb& c, float alpha = 1.0f) {
    return al_map_rgba_f(c.r / 255.0f * alpha, c.g / 255.0f * alpha, c.b / 255.0f * alpha, alpha);
}

ALLEGRO_COLOR faded(ALLEGRO_COLOR c, float alpha) {
    float r, g, b, a;
    al_unmap_rgba_f(c, &r, &g, &b, &a);
    return al_map_rgba_f(r * alpha, g * alpha, b * alpha, a * alpha);
}

ALLEGRO_COLOR gold() { return rgb(255, 205, 60); }

std::string lapsText(int laps) { return std::to_string(laps) + (laps == 1 ? " lap" : " laps"); }

std::string ordinal(int n) {
    const int tens = n % 100;
    const char* suffix = (tens >= 11 && tens <= 13) ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
    return std::to_string(n) + suffix;
}

std::string pointsText(int points) { return std::to_string(points) + (points == 1 ? " point" : " points"); }

std::string surname(const std::string& name) { return name.substr(name.find_last_of(' ') + 1); }

// A small triangle with the number of places gained (green) or lost (red).
void drawPlaces(float x, float y, int gained, int size) {
    if (gained == 0) {
        Text::draw(x, y, grey(), size, ALLEGRO_ALIGN_LEFT, "-");
        return;
    }
    const float s = size * 0.4f, my = y + size * 0.55f;
    if (gained > 0) al_draw_filled_triangle(x, my + s * 0.6f, x + 2 * s, my + s * 0.6f, x + s, my - s * 0.8f, green());
    else al_draw_filled_triangle(x, my - s * 0.6f, x + 2 * s, my - s * 0.6f, x + s, my + s * 0.8f, red());
    Text::draw(x + 2 * s + 4, y, gained > 0 ? green() : red(), size, ALLEGRO_ALIGN_LEFT, std::to_string(std::abs(gained)));
}

}  // namespace

EndingScene::EndingScene(Game& game, RaceResults results) : Scene(game), results_(std::move(results)) {
    playMusic();
    sayResult();
}

// A podium gets the podium music (the Dutch anthem when Verstappen wins); otherwise the F1 theme.
void EndingScene::playMusic() {
    if (results_.outcome != RaceResults::Outcome::Podium) {
        game_.music().play("f1_theme", true);
        return;
    }
    const bool maxWins = !results_.rows.empty() && results_.rows.front().code == "VER";
    game_.music().play(maxWins ? "dutch_anthem" : "podium", false);
}

// The team's last words, read out like the radio in the race.
void EndingScene::sayResult() {
    const ResultRow& me = results_.player();
    const std::string p = "P" + std::to_string(me.position);
    const std::string pts = pointsText(me.points);
    switch (results_.outcome) {
        case RaceResults::Outcome::Podium:
            if (me.position == 1) {
                radio_.push_back({p + " confirmed! You've won at " + results_.trackName + "! That's " + pts + "!", false});
                radio_.push_back({"Yes! Get in there! Thank you guys, what a car!", true});
            } else {
                radio_.push_back({p + " confirmed. That's a podium and " + pts + ", great drive today.", false});
                radio_.push_back({"Podium! Thank you guys, amazing job.", true});
            }
            break;
        case RaceResults::Outcome::Finish:
            radio_.push_back({me.points > 0 ? p + " confirmed. " + pts + " for the team today."
                                                : p + " confirmed. No points today, but we learned a lot.",
                              false});
            break;
        case RaceResults::Outcome::Dnf:
            radio_.push_back({"Sorry about today. We'll go again at the next one.", false});
            break;
        case RaceResults::Outcome::Dsq:
            radio_.push_back({"We're disqualified. Two compounds are mandatory, remember that next time.", false});
            break;
    }
    if (results_.playerLapRank == 1 && results_.outcome != RaceResults::Outcome::Dsq) {
        radio_.push_back({"And that's the fastest lap of the race. Well done.", false});
    }
    for (const RadioLine& line : radio_) game_.radioAudio().message(line.text, line.driver);
}

void EndingScene::handleInput(const ALLEGRO_EVENT& event) {
    if (event.type != ALLEGRO_EVENT_KEY_DOWN) return;
    const int key = event.keyboard.keycode;
    if (key == ALLEGRO_KEY_ENTER) {
        if (page_ == Page::Headline) {
            page_ = Page::Table;
            time_ = 0.0;
        } else {
            game_.radioAudio().clear();
            game_.startNewRace();
        }
    }
}

void EndingScene::update(double dt) {
    time_ += dt;
    clock_ += dt;
    game_.radioAudio().update(dt);
}

void EndingScene::draw() {
    drawBackground();
    if (page_ == Page::Table) {
        drawTable();
        return;
    }
    const float cx = Game::kWidth / 2.0f;
    Text::draw(cx, 26, grey(), 16, ALLEGRO_ALIGN_CENTRE,
               fmt::upper(results_.trackName + "  -  " + lapsText(results_.laps)));
    if (results_.outcome == RaceResults::Outcome::Podium) drawPodium();
    else drawBigResult();
    drawStatTiles(458);
    drawRadioCard(560);
    const float pulse = 0.65f + 0.35f * static_cast<float>(std::sin(clock_ * 4.0));
    Text::draw(cx, 684, faded(white(), pulse), 18, ALLEGRO_ALIGN_CENTRE, "ENTER   full results");
}

void EndingScene::drawBackground() const {
    al_clear_to_color(rgb(14, 15, 20));
    const Rgb& c = results_.player().color;
    const bool out = results_.outcome == RaceResults::Outcome::Dnf || results_.outcome == RaceResults::Outcome::Dsq;
    const ALLEGRO_COLOR solid = out ? al_map_rgba_f(0.12f, 0.02f, 0.02f, 0.5f) : color(c, 0.2f);
    const ALLEGRO_COLOR clear = al_map_rgba_f(0, 0, 0, 0);
    ALLEGRO_VERTEX v[4];
    v[0] = {0, 0, 0, 0, 0, solid};
    v[1] = {static_cast<float>(Game::kWidth), 0, 0, 0, 0, clear};
    v[2] = {0, static_cast<float>(Game::kHeight), 0, 0, 0, solid};
    v[3] = {static_cast<float>(Game::kWidth), static_cast<float>(Game::kHeight), 0, 0, 0, clear};
    al_draw_prim(v, nullptr, nullptr, 0, 4, ALLEGRO_PRIM_TRIANGLE_STRIP);
}

// P2 - P1 - P3 on blocks; the blocks rise into place.
void EndingScene::drawPodium() const {
    const float cx = Game::kWidth / 2.0f, base = 420, blockW = 210;
    Text::draw(cx, 52, gold(), 40, ALLEGRO_ALIGN_CENTRE, "PODIUM");
    const int order[3] = {1, 0, 2};  // rows, left to right
    const float heights[3] = {120, 160, 92};
    for (int slot = 0; slot < 3; ++slot) {
        const int i = order[slot];
        if (i >= static_cast<int>(results_.rows.size())) continue;
        const ResultRow& row = results_.rows[i];
        const double delay = 0.15 * slot;
        const float k = static_cast<float>(1.0 - std::pow(1.0 - std::clamp((time_ - delay) / 0.7, 0.0, 1.0), 3.0));
        const float x = cx + (slot - 1) * (blockW + 14) - blockW / 2, h = heights[slot] * k, top = base - h;

        al_draw_filled_rectangle(x, top, x + blockW, base, color(row.color, 0.85f));
        al_draw_filled_rectangle(x, top, x + blockW, top + 5, al_premul_rgba(255, 255, 255, 60));
        if (k > 0.6f) Text::draw(x + blockW / 2, top + 14, white(), 54, ALLEGRO_ALIGN_CENTRE, std::to_string(i + 1));

        // The driver stands on the block.
        const float a = std::clamp((k - 0.5f) * 2.0f, 0.0f, 1.0f);
        TeamLogo::draw(row.teamId, x + blockW / 2, top - 112, 54, a);
        Text::draw(x + blockW / 2, top - 76, faded(white(), a), 30, ALLEGRO_ALIGN_CENTRE, row.code);
        Text::draw(x + blockW / 2, top - 40, faded(grey(), a), 15, ALLEGRO_ALIGN_CENTRE, row.name);
        if (row.player) {
            al_draw_rectangle(x - 3, top - 3, x + blockW + 3, base + 3, gold(), 3.0f);
            al_draw_filled_rounded_rectangle(x + blockW / 2 - 26, base + 10, x + blockW / 2 + 26, base + 30, 4, 4, gold());
            Text::draw(x + blockW / 2, base + 12, rgb(20, 20, 20), 14, ALLEGRO_ALIGN_CENTRE, "YOU");
        }
    }
}

// A finish outside the top 3 ("P7"), or "DNF" / "DSQ".
void EndingScene::drawBigResult() const {
    const float cx = Game::kWidth / 2.0f;
    const ResultRow& me = results_.player();
    const float k = static_cast<float>(1.0 - std::pow(1.0 - std::clamp(time_ / 0.5, 0.0, 1.0), 3.0));

    std::string title, sub;
    ALLEGRO_COLOR c = color(me.color);
    if (results_.outcome == RaceResults::Outcome::Dnf) {
        title = "DNF";
        sub = results_.outReason;
        c = red();
    } else if (results_.outcome == RaceResults::Outcome::Dsq) {
        title = "DSQ";
        sub = results_.outReason;
        c = red();
    } else {
        title = "P" + std::to_string(me.position);
        sub = "Finished " + ordinal(me.position) + " of " + std::to_string(results_.rows.size()) + "   " + me.status +
              (me.status[0] == '+' && me.status.back() != 'p' && me.status.back() != 's' ? " s" : "");
    }
    const int size = 150;
    Text::draw(cx, 70 + (1.0f - k) * 30, faded(c, k), size, ALLEGRO_ALIGN_CENTRE, title);
    Text::draw(cx, 250, faded(white(), k), 22, ALLEGRO_ALIGN_CENTRE, sub);

    // Who drove: logo, name, team
    const float y = 300;
    TeamLogo::draw(me.teamId, cx - 150, y + 26, 48, k);
    Text::draw(cx - 112, y + 4, faded(white(), k), 24, ALLEGRO_ALIGN_LEFT, me.name + "  #" + std::to_string(me.number));
    Text::draw(cx - 112, y + 34, faded(color(me.color), k), 16, ALLEGRO_ALIGN_LEFT, me.teamName);
}

// GRID -> FINISH, BEST LAP, PIT STOPS, POINTS (as wide as the radio card below)
void EndingScene::drawStatTiles(float y) const {
    const ResultRow& me = results_.player();
    const float widths[4] = {224, 200, 140, 140}, h = 78, gap = 12, cx = Game::kWidth / 2.0f;
    const float x0 = cx - kCardW / 2;
    float w = 0;
    const auto tile = [&](int i, const std::string& label) {
        float x = x0;
        for (int j = 0; j < i; ++j) x += widths[j] + gap;
        w = widths[i];
        panel(x, y, w, h);
        Text::draw(x + 14, y + 10, grey(), 13, ALLEGRO_ALIGN_LEFT, label);
        return x;
    };

    float x = tile(0, "GRID  >  FINISH");
    const std::string finish = me.out ? me.status : "P" + std::to_string(me.position);
    Text::draw(x + 14, y + 34, white(), 26, ALLEGRO_ALIGN_LEFT, "P" + std::to_string(me.grid) + "  >  " + finish);
    if (!me.out) drawPlaces(x + w - 50, y + 40, me.grid - me.position, 18);

    x = tile(1, "BEST LAP");
    const bool fastest = results_.playerLapRank == 1;
    Text::draw(x + 14, y + 34, fastest ? purple() : white(), 26, ALLEGRO_ALIGN_LEFT, fmt::lapTime(me.bestLap));
    if (results_.playerLapRank > 0) {
        Text::draw(x + w - 14, y + 12, fastest ? purple() : grey(), 13, ALLEGRO_ALIGN_RIGHT,
                   fastest ? "FASTEST LAP" : ordinal(results_.playerLapRank) + " fastest");
    }

    x = tile(2, "PIT STOPS");
    Text::draw(x + 14, y + 34, white(), 26, ALLEGRO_ALIGN_LEFT, std::to_string(me.stops));

    x = tile(3, "POINTS");
    Text::draw(x + 14, y + 34, me.points > 0 ? gold() : grey(), 26, ALLEGRO_ALIGN_LEFT,
               me.points > 0 ? "+" + std::to_string(me.points) : "0");
}

// The team's last words, like the radio card in the race.
void EndingScene::drawRadioCard(float y) const {
    const ResultRow& me = results_.player();
    const float w = kCardW, x = Game::kWidth / 2.0f - w / 2, pad = 14;
    const std::string who = fmt::upper(surname(me.name));
    const float textX = x + pad + 60 + std::max(Text::width(who, 14), Text::width("RADIO", 14)) + 20;
    constexpr int kSize = 15;
    std::vector<std::pair<std::string, bool>> lines;
    for (const RadioLine& line : radio_) {
        for (const std::string& l : Text::wrap("\"" + fmt::upper(line.text) + "\"", kSize, x + w - pad - textX)) {
            lines.push_back({l, line.driver});
        }
    }
    const float h = std::max(70.0f, 2 * pad + lines.size() * 20.0f);
    al_draw_filled_rounded_rectangle(x, y, x + w, y + h, 12, 12, rgb(20, 22, 28));
    al_draw_rounded_rectangle(x, y, x + w, y + h, 12, 12, rgb(70, 74, 84), 1.5f);
    Text::draw(x + pad, y + 8, color(me.color), 36, ALLEGRO_ALIGN_LEFT, std::to_string(me.number));
    Text::draw(x + pad + 60, y + 12, color(me.color), 14, ALLEGRO_ALIGN_LEFT, who);
    Text::draw(x + pad + 60, y + 30, white(), 14, ALLEGRO_ALIGN_LEFT, "RADIO");
    for (size_t i = 0; i < lines.size(); ++i) {
        Text::draw(textX, y + pad + i * 20.0f, lines[i].second ? color(me.color) : white(), kSize, ALLEGRO_ALIGN_LEFT,
                   lines[i].first);
    }
}

void EndingScene::drawTable() const {
    const float cx = Game::kWidth / 2.0f, x0 = 140, x1 = Game::kWidth - 140.0f;
    Text::draw(cx, 20, white(), 28, ALLEGRO_ALIGN_CENTRE, "RACE RESULTS");
    Text::draw(cx, 56, grey(), 14, ALLEGRO_ALIGN_CENTRE,
               results_.trackName + "  -  " + lapsText(results_.laps));

    // Column positions
    const float cPos = x0 + 36, cBar = x0 + 46, cCode = x0 + 58, cName = x0 + 112, cTeam = x0 + 300,
                cTime = x0 + 650, cBest = x0 + 770, cStops = x0 + 840, cGrid = x0 + 870,
                cPts = x1 - 8;
    const float hy = kTableTop - 22;
    const ALLEGRO_COLOR head = grey();
    Text::draw(cPos, hy, head, 12, ALLEGRO_ALIGN_RIGHT, "POS");
    Text::draw(cCode, hy, head, 12, ALLEGRO_ALIGN_LEFT, "DRIVER");
    Text::draw(cTeam, hy, head, 12, ALLEGRO_ALIGN_LEFT, "TEAM");
    Text::draw(cTime, hy, head, 12, ALLEGRO_ALIGN_RIGHT, "TIME / GAP");
    Text::draw(cBest, hy, head, 12, ALLEGRO_ALIGN_RIGHT, "BEST LAP");
    Text::draw(cStops, hy, head, 12, ALLEGRO_ALIGN_RIGHT, "STOPS");
    Text::draw(cGrid, hy, head, 12, ALLEGRO_ALIGN_LEFT, "GRID");
    Text::draw(cPts, hy, head, 12, ALLEGRO_ALIGN_RIGHT, "PTS");

    for (size_t i = 0; i < results_.rows.size(); ++i) {
        const ResultRow& row = results_.rows[i];
        const float a = static_cast<float>(std::clamp((time_ - i * kRowStagger) / 0.25, 0.0, 1.0));
        if (a <= 0.0f) continue;
        const float y = kTableTop + i * kRowH + (1.0f - a) * 8;

        if (row.player) {
            al_draw_filled_rectangle(x0, y, x1, y + kRowH - 2, color(row.color, 0.3f * a));
            al_draw_rectangle(x0, y, x1, y + kRowH - 2, faded(gold(), a), 1.5f);
        } else if (i % 2 == 0) {
            al_draw_filled_rectangle(x0, y, x1, y + kRowH - 2, al_premul_rgba(255, 255, 255, static_cast<int>(10 * a)));
        }
        const float ty = y + 3;
        const ALLEGRO_COLOR body = faded(row.out ? grey() : white(), a);
        Text::draw(cPos, ty, body, 15, ALLEGRO_ALIGN_RIGHT, row.out ? "-" : std::to_string(row.position));
        al_draw_filled_rectangle(cBar, y + 4, cBar + 4, y + kRowH - 6, color(row.color, a));
        Text::draw(cCode, ty, body, 15, ALLEGRO_ALIGN_LEFT, row.code);
        Text::draw(cName, ty + 1, faded(grey(), a), 14, ALLEGRO_ALIGN_LEFT, row.name);
        Text::draw(cTeam, ty + 1, faded(color(row.color), a), 14, ALLEGRO_ALIGN_LEFT, row.teamName);
        if (row.out) {
            Text::draw(cTime, ty, faded(red(), a), 15, ALLEGRO_ALIGN_RIGHT, row.status);
            Text::draw(cTime - Text::width(row.status, 15) - 10, ty + 1, faded(grey(), a), 13, ALLEGRO_ALIGN_RIGHT,
                       row.detail);
        } else {
            Text::draw(cTime, ty, body, 15, ALLEGRO_ALIGN_RIGHT, row.status);
        }
        const bool fastest = static_cast<int>(i) == results_.fastestRow;
        Text::draw(cBest, ty, faded(fastest ? purple() : white(), a), 15, ALLEGRO_ALIGN_RIGHT, fmt::lapTime(row.bestLap));
        Text::draw(cStops, ty, body, 15, ALLEGRO_ALIGN_RIGHT, std::to_string(row.stops));
        Text::draw(cGrid, ty + 1, faded(grey(), a), 14, ALLEGRO_ALIGN_LEFT, std::to_string(row.grid));
        if (!row.out) drawPlaces(cGrid + 30, ty + 1, row.grid - row.position, 13);
        if (row.points > 0) Text::draw(cPts, ty, faded(white(), a), 15, ALLEGRO_ALIGN_RIGHT, std::to_string(row.points));
    }

    // Footer: the fastest lap, and the player's best.
    const float fy = kTableTop + results_.rows.size() * kRowH + 12;
    if (results_.fastestRow >= 0) {
        const ResultRow& f = results_.rows[results_.fastestRow];
        Text::draw(x0, fy, purple(), 15, ALLEGRO_ALIGN_LEFT, "FASTEST LAP   " + f.code + "  " + fmt::lapTime(f.bestLap));
    }
    if (results_.playerLapRank > 0) {
        Text::draw(x1, fy, white(), 15, ALLEGRO_ALIGN_RIGHT,
                   "Your best lap   " + fmt::lapTime(results_.player().bestLap) + "  (" +
                       ordinal(results_.playerLapRank) + " fastest)");
    }
    Text::draw(cx, 690, grey(), 15, ALLEGRO_ALIGN_CENTRE, "ENTER   new race          ESC   menu");
}
