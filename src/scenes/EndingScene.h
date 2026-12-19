#pragma once

#include <string>
#include <vector>

#include "core/Scene.h"
#include "race/RaceResults.h"

// After the race, two pages:
//   1. the headline: a podium (P1-P3), a finish (P4 and lower) or a DNF / DSQ,
//      with the team's last radio message (read out)
//   2. the full classification, with the fastest lap
// ENTER goes to the next page, then to a new race (circuit selection); ESC opens the menu.
class EndingScene : public Scene {
public:
    EndingScene(Game& game, RaceResults results);

    void handleInput(const ALLEGRO_EVENT& event) override;
    void update(double dt) override;
    void draw() override;

private:
    enum class Page { Headline, Table };

    void playMusic();
    void sayResult();
    void drawBackground() const;
    void drawPodium() const;
    void drawBigResult() const;
    void drawStatTiles(float y) const;
    void drawRadioCard(float y) const;
    void drawTable() const;

    RaceResults results_;
    Page page_ = Page::Headline;
    double time_ = 0.0;   // seconds on the current page
    double clock_ = 0.0;

    struct RadioLine {
        std::string text;
        bool driver;
    };
    std::vector<RadioLine> radio_;  // the last words on the radio, shown on the headline page
};
