#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Scene.h"

class Track;
struct GameOptions;

// Before the team draw: choose the circuit and the number of laps.
// Every circuit file in data/tracks/ is offered, so a new circuit only needs a new file.
//   Left / Right   circuit
//   Up / Down      laps (2, 3, 5, 10)
//   Enter          on to the team draw
//   Backspace      back to the main menu
class TrackSelectScene : public Scene {
public:
    TrackSelectScene(Game& game, const GameOptions& options);
    ~TrackSelectScene() override;

    void handleInput(const ALLEGRO_EVENT& event) override;
    void update(double dt) override;
    void draw() override;

private:
    struct Entry {
        std::string path;
        std::unique_ptr<Track> track;
    };

    void drawCard(float cx, float top, float w, float h, const Entry& entry, bool selected) const;
    void drawOutline(const Track& track, float x, float y, float w, float h, bool selected) const;
    void drawLaps(float cx, float y) const;

    std::vector<Entry> tracks_;
    int selected_ = 0;
    int lapChoice_ = 0;  // index into kLapChoices
    double clock_ = 0.0;
    std::string error_;
};
