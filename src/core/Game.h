#pragma once

#include <allegro5/allegro.h>

#include <memory>
#include <string>
#include <vector>

#include "audio/MusicPlayer.h"
#include "audio/RadioAudio.h"
#include "core/Random.h"
#include "core/Scene.h"
#include "core/Settings.h"
#include "data/Roster.h"
#include "ui/EscMenu.h"
#include "ui/Screen.h"

struct GameOptions {
    int laps = 3;                // 2, 3, 5 or 10
    unsigned seed = 0;           // 0 = random
    std::string playerCode;      // empty = random team and driver
    std::string trackPath = "data/tracks/monza.txt";
    bool chooseTrack = true;     // main menu and circuit selection (--track skips both)
    std::string rosterPath = "data/teams.txt";

    // Developer option: save the screen as <shotPrefix>_<n>.png at these times (seconds),
    // then quit. Used for testing and for stills of the progress video.
    std::string shotPrefix;
    std::vector<double> shotTimes;
    // Developer option (--press 1.5:ESCAPE,2:DOWN): press these keys at these times (seconds),
    // as if the player did; with --shots it gives screenshots of the menus.
    std::vector<std::pair<double, int>> presses;
    bool autopilot = false;  // developer option: NPC rules drive the player's car
    bool skipRace = false;   // developer option: simulate the race at once and show the ending screens
    // Demo options --podium [1-3] / --no-podium: like skipRace, and the player finishes between
    // these places (P1-P3, one podium place, or P4 and lower). 0 = off.
    int finishFrom = 0;
    int finishTo = 0;
    bool mute = false;       // no music, and the race sound (radio, engines) starts off (M toggles it)
    bool fallback = false;   // developer option: no `say` voice and no design font (what another computer shows)
    std::string engineWav;   // developer option: also write the engine sound of the race to this WAV file
    int windowWidth = 0;     // developer option: window size in pixels (0 = fit the monitor)
    int windowHeight = 0;
};

// Owns the window, the main loop and the current Scene.
class Game {
public:
    static constexpr int kWidth = Screen::kWidth;    // the canvas, in screen units
    static constexpr int kHeight = Screen::kHeight;
    static constexpr double kFps = 60.0;

    explicit Game(const GameOptions& options);
    ~Game();

    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    bool init();
    void run();

    // The new scene replaces the current one after this frame.
    void changeScene(std::unique_ptr<Scene> next);
    void showMainMenu();
    // A new race: circuit selection -> team draw -> race.
    // --track skips the selection, --driver skips the draw.
    void startNewRace();
    void setRace(const std::string& trackPath, int laps);  // the circuit selection's choice
    void startTeamDraw();
    void startRace(const std::string& driverCode);  // straight into a race as this driver
    void quit() { running_ = false; }

    const Roster& roster() const { return roster_; }
    Random& rng() { return rng_; }
    RadioAudio& radioAudio() { return radioAudio_; }
    MusicPlayer& music() { return music_; }
    const Settings& settings() const { return settings_; }
    void rememberDrawnTeam(const std::string& teamId);  // saved at once, for the next launch too
    // The ESC menu (settings, or pause in a race); the main menu's SETTINGS opens it too.
    void openMenu();

private:
    void applySceneChange();
    void handleMenuKey(int key);
    void handleKey(const ALLEGRO_EVENT& event);
    void pressScheduledKeys();
    void applyVolumes();
    void fitWindowToMonitor();
    void takeScheduledShots();

    GameOptions options_;
    Roster roster_;
    Random rng_;
    RadioAudio radioAudio_;
    MusicPlayer music_;
    Settings settings_;
    EscMenu menu_;
    bool settingsChanged_ = false;  // saved when the menu closes

    ALLEGRO_DISPLAY* display_ = nullptr;
    ALLEGRO_TIMER* timer_ = nullptr;
    ALLEGRO_EVENT_QUEUE* queue_ = nullptr;

    std::unique_ptr<Scene> scene_;
    std::unique_ptr<Scene> nextScene_;
    bool running_ = true;
    double elapsed_ = 0.0;
    size_t shotsTaken_ = 0;
    size_t keysPressed_ = 0;
};
