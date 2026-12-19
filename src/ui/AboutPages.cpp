#include "ui/AboutPages.h"

#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>

#include "ui/HudStyle.h"
#include "ui/Screen.h"
#include "ui/Text.h"

using namespace hud;

namespace {

constexpr float kPanelW = 1040, kPanelH = 600;
constexpr int kTextSize = 17;

}  // namespace

AboutPages::AboutPages() {
    using K = Kind;
    pages_.push_back({"THE GAME", "A race you drive from the steering wheel", {
        {K::Paragraph, "", "Tiny F1 26 is a top-down race in the 2026 Formula 1 season. Your car follows the racing "
                           "line by itself: you race it with the buttons on the steering wheel."},
        {K::Point, "Brake on time.", "Press SPACE as the sliding cue hits the marker. Perfect and Good keep you fast; "
                                     "Late locks the tyres, wears them and runs wide."},
        {K::Point, "Manage the car.", "The battery, the tyres and the power unit all suffer if you push all the time. "
                                      "Choose when to attack and when to save."},
        {K::Point, "Race 21 other cars.", "Each is driven by its driver's and team's stats. They make the same choices "
                                          "you do and pay the same price for mistakes."},
        {K::Point, "Every race:", "pick a circuit (Monza, Las Vegas or the Red Bull Ring) and 2 (demo mode: the other cars retire more often), 3, 5 or 10 laps; the team draw then gives "
                                  "you one of the 11 teams and one of its two drivers."},
        {K::Point, "The goal:", "finish as high as you can, on at least two tyre compounds, with the car in one piece."},
    }});
    pages_.push_back({"2026 RULES", "The 2026 rules in the game", {
        {K::Point, "Half the power is electric.", "In 2026 the electric motor gives about as much power as the "
                                                  "engine. In the game: the battery, the energy modes Harvest / "
                                                  "Balanced / Deploy (E) and Boost (Q, 3 s of full power)."},
        {K::Point, "Active aerodynamics.", "The wings open flat on the straights for less drag and close for the "
                                           "corners. In the game: Straight Mode (W) in the cyan zones; opening it too "
                                           "early at a corner exit can spin the car."},
        {K::Point, "Overtake Mode replaces DRS.", "Within 1.0 s of the car ahead at the detection line, the chasing "
                                                  "car gets extra electric energy. In the game: R gives +20% battery "
                                                  "and +2% top speed until the next braking zone."},
        {K::Point, "Eleven teams.", "Cadillac joins as the 11th team and Audi takes over Sauber: 22 cars on the grid."},
        {K::Point, "Two compounds.", "Soft, Medium and Hard; every car must race on at least two of them. Taking "
                                     "the flag on one compound is a disqualification (DSQ)."},
    }});
    pages_.push_back({"RACING", "Race rules in this game", {
        {K::Point, "Duels.", "Within 1.0 s of the car ahead before a braking zone, pick a side with LEFT / RIGHT "
                             "(the prompt shows IN and OUT). The defender picks one too; the covered side, Attack "
                             "against Defense, energy and tyres decide: a pass, held, or contact."},
        {K::Point, "Slipstream.", "Close behind on a straight you are in the tow; 4% faster than the car ahead, "
                                  "you can pass it on the straight."},
        {K::Point, "Damage.", "Contact leaves Light or Heavy damage that slows the car until a pit stop; a heavy "
                              "hit can end the race."},
        {K::Point, "Power unit stress.", "Boost and Deploy raise it, Balanced and Harvest lower it. The higher it "
                                         "is, the likelier a failure (DNF); the PU lamp turns red at 5% per lap."},
        {K::Point, "Tyres.", "Soft is the fastest (+2% grip in the corners) but wears the quickest: about 120% "
                             "wear over a full race, so it cannot last the whole race. Medium is in between (80%). "
                             "Hard is the slowest (-2%) but lasts the longest (50%). Worn tyres lose up to 15% grip."},
        {K::Point, "Pit stops.", "P boxes this lap, LEFT / RIGHT picks the tyres and ENTER locks the choice in. The "
                                 "pit lane is closed on the final lap."},
        {K::Point, "Team orders.", "The team asks on the radio; answer Y or N. Obeying builds Team trust. Below 50 "
                                   "the team picks your tyres and your stops get slower."},
    }});
    pages_.push_back({"CONTROLS", "Controls", {
        {K::Key, "SPACE", "Brake: as the sliding cue hits the marker"},
        {K::Key, "W", "Straight Mode (only in the cyan zones)"},
        {K::Key, "E", "Energy mode: Harvest / Balanced / Deploy"},
        {K::Key, "Q", "Boost: 3 s of full power"},
        {K::Key, "R", "Overtake Mode (when the ring flashes)"},
        {K::Key, "LEFT / RIGHT", "Pick a side in a duel; after P, choose the tyres (ENTER locks them in)"},
        {K::Key, "P", "Box this lap"},
        {K::Key, "Y / N", "Answer the team on the radio"},
        {K::Key, "M", "Race sound on / off"},
        {K::Key, "ESC", "Pause and settings, on any screen"},
    }});
    pages_.push_back({"CREDITS", "Credits", {
        {K::Paragraph, "", "I2P2 final project, group 03. Written in C++17 with Allegro 5 only: the cars, circuits "
                           "and steering wheel are drawn in code, and the engine sound is synthesized while you race."},
        {K::Point, "Las Vegas and Red Bull Ring:", "circuit outlines from bacinger/f1-circuits (MIT licence)."},
        {K::Point, "Team radio voice:", "the computer's text-to-speech (macOS say)."},
        {K::Point, "Music:", "the Formula 1 theme, podium music and the Dutch national anthem."},
        {K::Paragraph, "", "Team names, drivers and colours of the 2026 season are used for a class project. "
                           "Not affiliated with Formula 1."},
    }});
}

void AboutPages::draw(double clock) const {
    Screen::useScreenTransform();
    al_draw_filled_rectangle(0, 0, Screen::kWidth, Screen::kHeight, al_premul_rgba(0, 0, 0, 150));
    const float x = (Screen::kWidth - kPanelW) / 2, y = (Screen::kHeight - kPanelH) / 2 - 6;
    al_draw_filled_rounded_rectangle(x, y, x + kPanelW, y + kPanelH, 14, 14, al_premul_rgba(14, 16, 22, 240));
    al_draw_rounded_rectangle(x, y, x + kPanelW, y + kPanelH, 14, 14, rgb(60, 64, 74), 1.5f);

    drawTabs(x + 36, y + 26, kPanelW - 72);
    drawPage(pages_[page_], x + 48, y + 96, kPanelW - 96);

    const float pulse = 0.65f + 0.35f * static_cast<float>(std::sin(clock * 4.0));
    const unsigned char g = static_cast<unsigned char>(150 * pulse);
    Text::draw(Screen::kWidth / 2.0f, y + kPanelH + 14, rgb(g, g, g + 10), 15, ALLEGRO_ALIGN_CENTRE,
               "LEFT / RIGHT  page        ESC / BACKSPACE  back to the menu");
}

void AboutPages::drawTabs(float x, float y, float w) const {
    const int n = count();
    const float tabW = w / n;
    for (int i = 0; i < n; ++i) {
        const bool on = i == page_;
        const float tx = x + i * tabW;
        Text::draw(tx + tabW / 2, y + 6, on ? white() : grey(), 16, ALLEGRO_ALIGN_CENTRE, pages_[i].tab);
        al_draw_filled_rectangle(tx + 6, y + 34, tx + tabW - 6, y + (on ? 38 : 35), on ? red() : dim());
    }
}

void AboutPages::drawPage(const Page& page, float x, float y, float w) const {
    Text::draw(x, y, white(), 28, ALLEGRO_ALIGN_LEFT, page.title);
    float cy = y + 54;
    const int lh = Text::lineHeight(kTextSize) + 4;
    for (const Block& b : page.blocks) {
        switch (b.kind) {
            case Kind::Paragraph:
                for (const std::string& line : Text::wrap(b.text, kTextSize, w)) {
                    Text::draw(x, cy, rgb(215, 218, 225), kTextSize, ALLEGRO_ALIGN_LEFT, line);
                    cy += lh;
                }
                cy += 12;
                break;
            case Kind::Point: {
                // A red bullet; the lead-in in white starts the first line, the rest is grey
                al_draw_filled_rectangle(x, cy + 7, x + 8, cy + 15, red());
                const std::vector<std::string> lines = Text::wrap(b.head + " " + b.text, kTextSize, w - 20);
                for (size_t i = 0; i < lines.size(); ++i) {
                    std::string rest = lines[i];
                    float lx = x + 20;
                    if (i == 0 && rest.compare(0, b.head.size(), b.head) == 0) {
                        Text::draw(lx, cy, white(), kTextSize, ALLEGRO_ALIGN_LEFT, b.head);
                        lx += Text::width(b.head + " ", kTextSize);
                        rest = rest.substr(std::min(rest.size(), b.head.size() + 1));
                    }
                    Text::draw(lx, cy, rgb(185, 190, 200), kTextSize, ALLEGRO_ALIGN_LEFT, rest);
                    cy += lh;
                }
                cy += 10;
                break;
            }
            case Kind::Key: {
                // Two columns of key caps and what they do
                const float keyW = std::max(30.0f, Text::width(b.head, 16) + 16);
                al_draw_filled_rounded_rectangle(x, cy, x + keyW, cy + 28, 5, 5, rgb(230, 230, 230));
                Text::draw(x + keyW / 2, cy + 5, rgb(20, 20, 20), 16, ALLEGRO_ALIGN_CENTRE, b.head);
                Text::draw(x + 170, cy + 4, rgb(215, 218, 225), kTextSize, ALLEGRO_ALIGN_LEFT, b.text);
                cy += 42;
                break;
            }
        }
    }
}
