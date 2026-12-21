#include "core/Game.h"

#include <allegro5/allegro_image.h>
#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <random>

#include "scenes/MainMenuScene.h"
#include "scenes/RaceScene.h"
#include "scenes/TeamDrawScene.h"
#include "scenes/TrackSelectScene.h"
#include "ui/TeamLogo.h"
#include "ui/Text.h"

namespace {

constexpr int kHighDpi = 160;            // a monitor this sharp has 2 pixels per point (Retina)
constexpr double kMaxScreenShare = 0.9;  // the window takes at most this much of the monitor

// --seed N replays a race; otherwise the system's random source, mixed with the clock
// (the clock alone gives the same dice to two launches in the same second).
unsigned pickSeed(unsigned requested) {
    if (requested != 0) return requested;
    std::random_device device;
    std::seed_seq mix{device(), device(), static_cast<unsigned>(std::time(nullptr))};
    unsigned seed = 0;
    mix.generate(&seed, &seed + 1);
    return seed != 0 ? seed : 1;
}

// Run from anywhere: if data/ is not in the working directory, look next to the executable.
bool findDataDirectory(const std::string& probe) {
    if (al_filename_exists(probe.c_str())) return true;
    ALLEGRO_PATH* exe = al_get_standard_path(ALLEGRO_RESOURCES_PATH);
    if (exe == nullptr) return false;
    for (int up = 0; up < 3; ++up) {
        al_change_directory(al_path_cstr(exe, ALLEGRO_NATIVE_PATH_SEP));
        if (al_filename_exists(probe.c_str())) {
            al_destroy_path(exe);
            return true;
        }
        al_drop_path_tail(exe);
    }
    al_destroy_path(exe);
    return false;
}

}  // namespace

Game::Game(const GameOptions& options) : options_(options), rng_(pickSeed(options.seed)) {}

void Game::rememberDrawnTeam(const std::string& teamId) {
    settings_.rememberTeam(teamId);
    settings_.save();
}

Game::~Game() {
    scene_.reset();
    nextScene_.reset();
    if (!options_.shotPrefix.empty()) {
        std::fprintf(stderr, "radio sound: %d beeps, %d voice lines\n", radioAudio_.beepsPlayed(), radioAudio_.linesPlayed());
        std::fprintf(stderr, "music: %s\n", music_.current().empty() ? "(none)" : music_.current().c_str());
    }
    if (settingsChanged_) settings_.save();
    music_.shutdown();  // before the audio system goes
    radioAudio_.shutdown();
    TeamLogo::shutdown();
    Text::shutdown();
    if (queue_ != nullptr) al_destroy_event_queue(queue_);
    if (timer_ != nullptr) al_destroy_timer(timer_);
    if (display_ != nullptr) al_destroy_display(display_);
}

bool Game::init() {
    if (!al_init() || !al_install_keyboard() || !al_init_primitives_addon() || !al_init_image_addon()) {
        std::fprintf(stderr, "Allegro failed to start\n");
        return false;
    }

    // Smooth (anti-aliased) primitives when the graphics card allows it.
    al_set_new_display_option(ALLEGRO_SAMPLE_BUFFERS, 1, ALLEGRO_SUGGEST);
    al_set_new_display_option(ALLEGRO_SAMPLES, 4, ALLEGRO_SUGGEST);
    // The window can be resized; screenshot runs keep exactly 1280 x 720 pixels.
    const bool shots = !options_.shotPrefix.empty();
    if (!shots) al_set_new_display_flags(ALLEGRO_RESIZABLE);
    display_ = al_create_display(kWidth, kHeight);
    if (display_ == nullptr) {
        std::fprintf(stderr, "cannot create a %dx%d window\n", kWidth, kHeight);
        return false;
    }
    al_set_window_title(display_, "Tiny F1 26");
    if (options_.windowWidth > 0) al_resize_display(display_, options_.windowWidth, options_.windowHeight);
    else if (!shots) fitWindowToMonitor();
    Screen::resize(al_get_display_width(display_), al_get_display_height(display_));

    if (!Text::init(options_.fallback)) {
        std::fprintf(stderr, "font addon failed\n");
        return false;
    }

    if (!findDataDirectory(options_.rosterPath)) {
        std::fprintf(stderr, "cannot find %s (run the game from the project folder)\n", options_.rosterPath.c_str());
        return false;
    }
    std::string error;
    if (!roster_.load(options_.rosterPath, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return false;
    }

    // Sound is optional: without an audio device the game runs silently.
    // Screenshot runs (--shots) play everything at zero volume.
    radioAudio_.init(options_.mute, !options_.shotPrefix.empty(), !options_.fallback);
    music_.init(options_.mute);
    settings_.load();
    applyVolumes();

    timer_ = al_create_timer(1.0 / kFps);
    queue_ = al_create_event_queue();
    al_register_event_source(queue_, al_get_display_event_source(display_));
    al_register_event_source(queue_, al_get_keyboard_event_source());
    al_register_event_source(queue_, al_get_timer_event_source(timer_));
    return true;
}

// Allegro sizes a window in pixels, so on a Retina screen (twice the pixels) 1280 x 720
// would look half as big as on a normal monitor. Scale it up to match, but keep it on screen.
void Game::fitWindowToMonitor() {
    int wx = 0, wy = 0;
    al_get_window_position(display_, &wx, &wy);
    const int cx = wx + kWidth / 2, cy = wy + kHeight / 2;
    for (int i = 0; i < al_get_num_video_adapters(); ++i) {
        ALLEGRO_MONITOR_INFO m;
        if (!al_get_monitor_info(i, &m) || cx < m.x1 || cx >= m.x2 || cy < m.y1 || cy >= m.y2) continue;
        const int monitorW = m.x2 - m.x1, monitorH = m.y2 - m.y1;
        const double density = al_get_monitor_dpi(i) >= kHighDpi ? 2.0 : 1.0;
        const double fit = std::min(kMaxScreenShare * monitorW / kWidth, kMaxScreenShare * monitorH / kHeight);
        const double scale = std::max(1.0, std::min(density, fit));
        if (scale <= 1.0) return;
        const int w = static_cast<int>(kWidth * scale), h = static_cast<int>(kHeight * scale);
        if (!al_resize_display(display_, w, h)) return;
        al_set_window_position(display_, m.x1 + (monitorW - w) / 2, m.y1 + (monitorH - h) / 2);
        return;
    }
}

void Game::changeScene(std::unique_ptr<Scene> next) {
    nextScene_ = std::move(next);
}

void Game::showMainMenu() {
    changeScene(std::make_unique<MainMenuScene>(*this, options_));
}

void Game::openMenu() {
    if (scene_ && !menu_.isOpen()) menu_.open(scene_->isRace(), scene_->isMainMenu());
}

void Game::applyVolumes() {
    music_.setVolume(Settings::gain(settings_.music));
    radioAudio_.setVolume(Settings::gain(settings_.sound));
}

void Game::handleMenuKey(int key) {
    switch (menu_.handleKey(key, settings_)) {
        case EscMenu::Action::None:
            break;
        case EscMenu::Action::Close:
            menu_.close();
            if (settingsChanged_ && settings_.save()) settingsChanged_ = false;
            break;
        case EscMenu::Action::Restart:
            menu_.close();
            scene_->restart();
            break;
        case EscMenu::Action::MainMenu:
            menu_.close();
            radioAudio_.clear();
            showMainMenu();
            break;
        case EscMenu::Action::Quit:
            quit();
            break;
        case EscMenu::Action::MusicChanged:
            settingsChanged_ = true;
            applyVolumes();
            break;
        case EscMenu::Action::SoundChanged:
            settingsChanged_ = true;
            applyVolumes();
            radioAudio_.testBeep();  // hear the new level
            break;
    }
}

void Game::startNewRace() {
    if (options_.chooseTrack) changeScene(std::make_unique<TrackSelectScene>(*this, options_));
    else startTeamDraw();
}

void Game::setRace(const std::string& trackPath, int laps) {
    options_.trackPath = trackPath;
    options_.laps = laps;
}

void Game::startTeamDraw() {
    if (!options_.playerCode.empty()) {  // developer option --driver: skip the draw
        startRace(options_.playerCode);
        return;
    }
    changeScene(std::make_unique<TeamDrawScene>(*this, options_));
}

void Game::startRace(const std::string& driverCode) {
    GameOptions options = options_;
    options.playerCode = driverCode;
    auto race = std::make_unique<RaceScene>(*this, options);
    if (!race->ok()) {
        std::fprintf(stderr, "%s\n", race->error().c_str());
        quit();
        return;
    }
    changeScene(std::move(race));
}

void Game::applySceneChange() {
    if (!nextScene_) return;
    scene_ = std::move(nextScene_);
    menu_.close();  // a new screen starts without the menu over it
}

void Game::run() {
    // --track (a developer shortcut) goes straight to the team draw or the race.
    if (options_.chooseTrack) showMainMenu();
    else startNewRace();
    applySceneChange();
    if (!scene_) return;

    al_start_timer(timer_);
    bool redraw = true;
    while (running_) {
        ALLEGRO_EVENT event;
        al_wait_for_event(queue_, &event);

        switch (event.type) {
            case ALLEGRO_EVENT_TIMER:
                if (menu_.isOpen()) {
                    menu_.update(1.0 / kFps);
                    scene_->updatePaused(1.0 / kFps);
                } else {
                    scene_->update(1.0 / kFps);
                }
                music_.update(1.0 / kFps, radioAudio_.talking());
                elapsed_ += 1.0 / kFps;
                pressScheduledKeys();
                redraw = true;
                break;
            case ALLEGRO_EVENT_DISPLAY_CLOSE:
                running_ = false;
                break;
            case ALLEGRO_EVENT_DISPLAY_RESIZE:
                // The player resized the window (or moved it to another screen).
                al_acknowledge_resize(display_);
                Screen::resize(al_get_display_width(display_), al_get_display_height(display_));
                redraw = true;
                break;
            case ALLEGRO_EVENT_KEY_DOWN:
                handleKey(event);
                break;
            default:
                break;
        }
        applySceneChange();

        if (redraw && al_is_event_queue_empty(queue_)) {
            redraw = false;
            Screen::beginFrame();
            scene_->draw();
            menu_.draw(settings_);
            takeScheduledShots();
            al_flip_display();
        }
    }
}

void Game::handleKey(const ALLEGRO_EVENT& event) {
    if (menu_.isOpen()) handleMenuKey(event.keyboard.keycode);
    else if (event.keyboard.keycode == ALLEGRO_KEY_ESCAPE && !scene_->handleEscape()) openMenu();
    else scene_->handleInput(event);
}

void Game::pressScheduledKeys() {
    while (keysPressed_ < options_.presses.size() && elapsed_ >= options_.presses[keysPressed_].first) {
        ALLEGRO_EVENT event{};
        event.type = ALLEGRO_EVENT_KEY_DOWN;
        event.keyboard.type = ALLEGRO_EVENT_KEY_DOWN;
        event.keyboard.keycode = options_.presses[keysPressed_].second;
        event.keyboard.display = display_;
        handleKey(event);
        ++keysPressed_;
    }
}

void Game::takeScheduledShots() {
    if (options_.shotTimes.empty()) return;
    if (shotsTaken_ < options_.shotTimes.size() && elapsed_ >= options_.shotTimes[shotsTaken_]) {
        const std::string file = options_.shotPrefix + "_" + std::to_string(shotsTaken_ + 1) + ".png";
        if (!al_save_bitmap(file.c_str(), al_get_backbuffer(display_))) {
            std::fprintf(stderr, "could not save %s\n", file.c_str());
        }
        ++shotsTaken_;
    }
    if (shotsTaken_ >= options_.shotTimes.size()) quit();
}
