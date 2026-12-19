#include "scenes/MainMenuScene.h"

#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>

#include "car/Car.h"
#include "core/Game.h"
#include "race/RaceDirector.h"
#include "race/RaceSetup.h"
#include "ui/HudStyle.h"
#include "ui/Screen.h"
#include "ui/Text.h"

using namespace hud;

namespace {

constexpr const char* kTrackFolder = "data/tracks";
constexpr double kZoom = 1.7;            // pixels per metre: wider than in the race
constexpr int kBackdropLaps = 99;        // the background race never really ends
constexpr double kPreRoll = 30.0;        // seconds raced before the menu appears (the field spreads out)
constexpr double kFollowTime = 11.0;     // seconds on one car before the camera moves on
constexpr float kMenuX = 96;             // left edge of the title and the items
constexpr float kItemsY = 352, kItemStep = 58;

const char* itemLabel(int item) {
    static const char* const kLabels[] = {"START RACE", "ABOUT", "SETTINGS", "QUIT"};
    return kLabels[item];
}

const char* itemHint(int item) {
    static const char* const kHints[] = {"Choose a circuit, draw a team, race", "How to play, and the 2026 rules",
                                         "Music and sound volume", "See you at the next race"};
    return kHints[item];
}

}  // namespace

MainMenuScene::MainMenuScene(Game& game, const GameOptions& options)
    : Scene(game),
      rng_(static_cast<unsigned>(std::time(nullptr))),  // its own dice: the menu never changes a --seed race
      camera_(Game::kWidth, Game::kHeight, kZoom, 0.5) {
    items_ = {Item::Start, Item::About, Item::Settings, Item::Quit};
    game_.music().play("f1_theme", true);

    // A random circuit for the background race (the last one raced if the folder cannot be read).
    std::vector<std::string> paths;
    std::error_code ec;
    for (const auto& file : std::filesystem::directory_iterator(kTrackFolder, ec)) {
        if (file.path().extension() == ".txt") paths.push_back(file.path().generic_string());
    }
    std::sort(paths.begin(), paths.end());
    if (paths.empty()) paths.push_back(options.trackPath);
    std::string error;
    hasTrack_ = track_.load(paths[rng_.range(0, static_cast<int>(paths.size()) - 1)], error);
    if (!hasTrack_) return;  // the menu still works, on a plain background

    RaceGrid grid = RaceSetup::build(game_.roster(), track_, rng_, "", false);
    cars_ = std::move(grid.cars);
    director_ = std::make_unique<RaceDirector>(track_, cars_, kBackdropLaps, rng_);
    constexpr double kStep = 1.0 / 60.0;
    for (double t = 0.0; t < kPreRoll; t += kStep) director_->update(kStep, rng_);
    pickCarToFollow(true);
    if (followed_ != nullptr) camera_.snapTo(followed_->worldPosition());
}

MainMenuScene::~MainMenuScene() = default;

void MainMenuScene::handleInput(const ALLEGRO_EVENT& event) {
    if (event.type != ALLEGRO_EVENT_KEY_DOWN) return;
    const int key = event.keyboard.keycode;
    if (aboutOpen_) {
        if (key == ALLEGRO_KEY_LEFT) about_.previous();
        else if (key == ALLEGRO_KEY_RIGHT || key == ALLEGRO_KEY_ENTER || key == ALLEGRO_KEY_SPACE) about_.next();
        else if (key == ALLEGRO_KEY_BACKSPACE) aboutOpen_ = false;
        return;
    }
    const int n = static_cast<int>(items_.size());
    switch (key) {
        case ALLEGRO_KEY_UP:
            selected_ = (selected_ + n - 1) % n;
            sinceMove_ = 0.0;
            break;
        case ALLEGRO_KEY_DOWN:
            selected_ = (selected_ + 1) % n;
            sinceMove_ = 0.0;
            break;
        case ALLEGRO_KEY_ENTER:
        case ALLEGRO_KEY_SPACE:
            select();
            break;
        default:
            break;
    }
}

void MainMenuScene::select() {
    switch (items_[selected_]) {
        case Item::Start:
            game_.startNewRace();
            break;
        case Item::About:
            about_.reset();
            aboutOpen_ = true;
            break;
        case Item::Settings:
            game_.openMenu();
            break;
        case Item::Quit:
            game_.quit();
            break;
    }
}

// ESC on an About page goes back to the menu; on the menu itself it opens the settings.
bool MainMenuScene::handleEscape() {
    if (!aboutOpen_) return false;
    aboutOpen_ = false;
    return true;
}

void MainMenuScene::update(double dt) {
    clock_ += dt;
    sinceMove_ += dt;
    updateBackdrop(dt);
}

void MainMenuScene::updateBackdrop(double dt) {
    if (!director_) return;
    director_->update(dt, rng_);
    followTime_ += dt;
    if (followTime_ >= kFollowTime || followed_ == nullptr || followed_->stopped()) pickCarToFollow(false);
    if (followed_ != nullptr) {
        camera_.follow(followed_->worldPosition(), track_.headingAt(followed_->lapDistance()), followed_->speed(), dt);
    }
}

// The leader first, then a car from the top ten that is still running.
void MainMenuScene::pickCarToFollow(bool leader) {
    followTime_ = 0.0;
    const std::vector<Car*>& order = director_->order();
    std::vector<const Car*> running;
    for (const Car* car : order) {
        if (!car->retired() && running.size() < 10) running.push_back(car);
    }
    if (running.empty()) {
        followed_ = nullptr;
        return;
    }
    if (leader) {
        followed_ = running.front();
        return;
    }
    const Car* next = followed_;
    for (int tries = 0; tries < 5 && (next == followed_ || next == nullptr); ++tries) {
        next = running[rng_.range(0, static_cast<int>(running.size()) - 1)];
    }
    followed_ = next;
}

void MainMenuScene::draw() {
    drawBackdrop();
    Screen::useScreenTransform();

    // Darken the left side for the title and the menu: a fade from left to right.
    const float solid = 430, fadeEnd = 820;
    al_draw_filled_rectangle(0, 0, solid, Game::kHeight, al_premul_rgba(6, 7, 10, 205));
    ALLEGRO_VERTEX v[4];
    const ALLEGRO_COLOR from = al_premul_rgba(6, 7, 10, 205), to = al_premul_rgba(6, 7, 10, 40);
    v[0] = {solid, 0, 0, 0, 0, from};
    v[1] = {fadeEnd, 0, 0, 0, 0, to};
    v[2] = {solid, static_cast<float>(Game::kHeight), 0, 0, 0, from};
    v[3] = {fadeEnd, static_cast<float>(Game::kHeight), 0, 0, 0, to};
    al_draw_prim(v, nullptr, nullptr, 0, 4, ALLEGRO_PRIM_TRIANGLE_STRIP);
    al_draw_filled_rectangle(fadeEnd, 0, Game::kWidth, Game::kHeight, to);

    if (aboutOpen_) {
        about_.draw(clock_);
        return;
    }
    drawTitle();
    drawItems();
    drawCaption();

    const float pulse = 0.65f + 0.35f * static_cast<float>(std::sin(clock_ * 4.0));
    const unsigned char g = static_cast<unsigned char>(150 * pulse);
    Text::draw(kMenuX, 676, rgb(g, g, g + 10), 15, ALLEGRO_ALIGN_LEFT,
               "UP / DOWN  choose      ENTER  select      ESC  settings");
}

void MainMenuScene::drawBackdrop() {
    if (!hasTrack_) {
        al_clear_to_color(rgb(14, 15, 20));
        return;
    }
    camera_.apply();
    Vec2 topLeft, bottomRight;
    camera_.visibleArea(topLeft, bottomRight);
    track_.drawGround(topLeft, bottomRight);
    track_.draw(game_.roster().teams());
    for (const auto& car : cars_) car->draw();
}

void MainMenuScene::drawTitle() const {
    // TINY F1 26, with a red speed stripe above it
    const float y = 132;
    al_draw_filled_rectangle(kMenuX, y - 22, kMenuX + 120, y - 14, red());
    al_draw_filled_rectangle(kMenuX + 128, y - 22, kMenuX + 150, y - 14, red());
    al_draw_filled_rectangle(kMenuX + 158, y - 22, kMenuX + 168, y - 14, red());
    Text::draw(kMenuX - 4, y, white(), 92, ALLEGRO_ALIGN_LEFT, "TINY F1");
    const float w = Text::width("TINY F1 ", 92);
    Text::draw(kMenuX - 4 + w, y, red(), 92, ALLEGRO_ALIGN_LEFT, "26");
    Text::draw(kMenuX, y + 108, grey(), 19, ALLEGRO_ALIGN_LEFT, "The 2026 Formula 1 season, raced from the steering wheel");
}

void MainMenuScene::drawItems() const {
    for (size_t i = 0; i < items_.size(); ++i) {
        const bool on = static_cast<int>(i) == selected_;
        const float y = kItemsY + kItemStep * i;
        float x = kMenuX;
        if (on) {
            // The chosen item slides right a little, behind a red bar
            const float slide = static_cast<float>(std::min(1.0, sinceMove_ / 0.15));
            x += 22 * slide;
            al_draw_filled_rectangle(kMenuX, y + 4, kMenuX + 6, y + 36, red());
        }
        Text::draw(x, y, on ? white() : rgb(120, 125, 135), on ? 34 : 30, ALLEGRO_ALIGN_LEFT,
                   itemLabel(static_cast<int>(items_[i])));
        if (on) {
            Text::draw(x + Text::width(itemLabel(static_cast<int>(items_[i])), 34) + 18, y + 12, grey(), 15,
                       ALLEGRO_ALIGN_LEFT, itemHint(static_cast<int>(items_[i])));
        }
    }
}

// Bottom right: which car the camera is following.
void MainMenuScene::drawCaption() const {
    if (followed_ == nullptr || !director_) return;
    const Car& car = *followed_;
    const float right = Game::kWidth - 28, y = 650;
    const std::string pos = "P" + std::to_string(director_->positionOf(car));
    const std::string who = car.driver().name;
    const std::string where = track_.name() + "  -  lap " + std::to_string(car.lapsCompleted() + 1);
    const float w = std::max(Text::width(pos + "   " + who, 18), Text::width(where, 14)) + 52;  // + the LIVE dot
    const float x = right - w;
    al_draw_filled_rounded_rectangle(x, y, right, y + 50, 6, 6, al_premul_rgba(10, 11, 15, 200));
    const Rgb& c = car.team().primary;
    al_draw_filled_rectangle(x, y + 6, x + 5, y + 44, al_map_rgb(c.r, c.g, c.b));
    Text::draw(x + 16, y + 6, white(), 18, ALLEGRO_ALIGN_LEFT, pos);
    Text::draw(x + 16 + Text::width(pos + "   ", 18), y + 6, rgb(215, 218, 225), 18, ALLEGRO_ALIGN_LEFT, who);
    Text::draw(x + 16, y + 30, grey(), 14, ALLEGRO_ALIGN_LEFT, where);
    // A blinking red LIVE dot
    if (std::fmod(clock_, 1.2) < 0.8) al_draw_filled_circle(right - 14, y + 14, 4, red());
}
