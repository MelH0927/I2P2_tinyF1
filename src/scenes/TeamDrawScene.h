#pragma once

#include <string>
#include <vector>

#include "core/Scene.h"

struct Driver;
struct GameOptions;
struct Team;

// Before every race: a card-draw animation gives the player a random team, then one of its
// two drivers, and shows their stats.
//   1. the 11 team cards slide past and slow down on the drawn team
//   2. the team's two driver cards flash back and forth and stop on the drawn driver
//   3. the team and driver stats; ENTER starts the race
// SPACE / ENTER during the animation skips to the end.
class TeamDrawScene : public Scene {
public:
    TeamDrawScene(Game& game, const GameOptions& options);

    void handleInput(const ALLEGRO_EVENT& event) override;
    void update(double dt) override;
    void draw() override;

private:
    enum class Stage { Teams, Drivers, Done };

    void drawTeamCard(float cx, float top, const Team& team, float alpha, bool chosen) const;
    void drawDriverCard(float x, float y, const Driver& driver, const Team& team, bool lit, float alpha) const;
    void drawStats(float x, float y, const Team& team, const Driver& driver) const;
    double stripOffset() const;  // how far the team strip has slid (in cards)
    int litDriver() const;       // which driver card is lit during the driver draw

    std::vector<const Team*> teams_;
    int teamPick_ = 0;            // index into teams_
    std::vector<const Driver*> drivers_;  // the drawn team's two drivers
    int driverPick_ = 0;
    int gridSlot_ = -1;           // starting position on this circuit (0 = pole), -1 unknown
    std::string trackName_;

    Stage stage_ = Stage::Teams;
    double time_ = 0.0;           // seconds in the current stage
    double clock_ = 0.0;
    int startCard_ = 0;           // the card in the middle when the strip starts moving
    std::vector<double> flips_;   // driver draw: times at which the light moves to the other card
    int firstLit_ = 0;
};
