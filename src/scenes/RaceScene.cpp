#include "scenes/RaceScene.h"

#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>

#include "car/Car.h"
#include "car/PlayerController.h"
#include "core/Game.h"
#include "race/RaceResults.h"
#include "race/RaceSetup.h"
#include "scenes/EndingScene.h"
#include "ui/Screen.h"
#include "ui/Text.h"

namespace {

constexpr double kZoom = 2.3;           // pixels per metre
constexpr double kCameraAnchorY = 0.36; // the car sits above the steering wheel
constexpr double kResultsDelay = 5.0;   // seconds after the flag (or a DNF) before the results
constexpr double kFastForwardLimit = 3600.0;  // race seconds; the rest of the race never takes longer
constexpr int kDemoTries = 6;                 // --podium / --no-podium: real races tried (~0.2 s each)

// Runs the rest of the race at once.
void fastForward(RaceDirector& director, Random& rng) {
    constexpr double kStep = 1.0 / 60.0;
    for (double t = 0.0; !director.allFinished() && t < kFastForwardLimit; t += kStep) director.update(kStep, rng);
}

// --podium / --no-podium: how many places the player finished from where the demo wants them
// (0 = there; a DNF or DSQ is never there).
int placesOff(const RaceResults& results, int from, int to) {
    const ResultRow& me = results.player();
    if (me.out) return 1000;
    return me.position < from ? from - me.position : me.position > to ? me.position - to : 0;
}

// --podium / --no-podium, when the simulated races did not get there (a slow car rarely makes
// the podium, a fast one rarely misses it): the player takes the place of the driver in
// `place`, who gets the player's result instead.
// Each keeps their own grid slot, best lap and pit stops; time, gap and points stay with the place.
void movePlayerTo(RaceResults& r, int place) {
    const int from = r.playerRow, to = place - 1;
    if (from == to || to >= static_cast<int>(r.rows.size())) return;
    ResultRow& a = r.rows[from];
    ResultRow& b = r.rows[to];
    std::swap(a.code, b.code);
    std::swap(a.name, b.name);
    std::swap(a.teamId, b.teamId);
    std::swap(a.teamName, b.teamName);
    std::swap(a.number, b.number);
    std::swap(a.color, b.color);
    std::swap(a.grid, b.grid);
    std::swap(a.bestLap, b.bestLap);
    std::swap(a.stops, b.stops);
    std::swap(a.player, b.player);
    if (r.fastestRow == from) r.fastestRow = to;
    else if (r.fastestRow == to) r.fastestRow = from;
    r.playerRow = to;
    r.outcome = place <= 3 ? RaceResults::Outcome::Podium : RaceResults::Outcome::Finish;
    r.outReason.clear();
}

// Engine sound of the other cars
constexpr double kHearingRange = 160.0;  // metres: cars further away are not heard
constexpr double kNearDistance = 18.0;   // metres: at this distance a car is half as loud as up close
constexpr double kOtherGain = 0.55;      // a car right next to you, compared with your own engine
constexpr double kPanWidth = 45.0;       // metres to one side: fully in that ear
constexpr double kSpeedOfSound = 343.0;  // m/s
constexpr double kBrakingDecel = -4.0;   // m/s per second: slowing faster than this is braking

}  // namespace

RaceScene::RaceScene(Game& game, const GameOptions& options)
    : Scene(game), camera_(Game::kWidth, Game::kHeight, kZoom, kCameraAnchorY) {
    skipRace_ = options.skipRace;
    finishFrom_ = options.finishFrom;
    finishTo_ = options.finishTo;
    if (!track_.load(options.trackPath, error_)) return;
    const int laps = options.laps;
    laps_ = laps;

    RaceGrid grid =
        RaceSetup::build(game_.roster(), track_, game_.rng(), options.playerCode, true, options.autopilot);
    cars_ = std::move(grid.cars);
    player_ = grid.player;
    playerController_ = grid.playerController;
    if (player_ == nullptr) {
        error_ = "no player car";
        return;
    }
    playerCode_ = player_->driver().code;

    director_ = std::make_unique<RaceDirector>(track_, cars_, laps, game_.rng());
    hud_ = std::make_unique<HUD>(track_, Game::kWidth, Game::kHeight);
    camera_.snapTo(player_->worldPosition());

    int maxId = 0;
    for (const auto& car : cars_) maxId = std::max(maxId, car->id());
    lastSpeed_.assign(maxId + 1, 0.0);
    accel_.assign(maxId + 1, 0.0);
    lastDist_.assign(maxId + 1, -1.0);
    closing_.assign(maxId + 1, 0.0);
    engine_.init(!options.shotPrefix.empty(), options.engineWav);

    // The radio voice reads driver codes as surnames ("LEC" -> "Leclerc").
    std::map<std::string, std::string> names;
    for (const auto& car : cars_) {
        const std::string& full = car->driver().name;
        names[car->driver().code] = full.substr(full.find_last_of(' ') + 1);
    }
    game_.music().stop();  // the race has engine noise in your head instead
    game_.radioAudio().clear();
    game_.radioAudio().setNames(names);

    radio_.say("You drive for " + player_->team().name + " as " + player_->driver().name + ".");
    radio_.say("Starting P" + std::to_string(director_->positionOf(*player_)) + " at " + track_.name() + ". " +
               std::to_string(laps) + " laps.");
    ok_ = true;
}

RaceScene::~RaceScene() = default;

void RaceScene::handleInput(const ALLEGRO_EVENT& event) {
    if (event.type != ALLEGRO_EVENT_KEY_DOWN) return;
    const int key = event.keyboard.keycode;

    if (player_->finished() || player_->retired()) {
        if (key == ALLEGRO_KEY_ENTER) showResults();
        return;
    }
    // Y / N: answer the team's question on the radio.
    if ((key == ALLEGRO_KEY_Y || key == ALLEGRO_KEY_N) && orders_.question() != nullptr) {
        orders_.answer(key == ALLEGRO_KEY_Y, *player_, *director_, radio_);
        return;
    }
    if (key == ALLEGRO_KEY_M) {
        RadioAudio& audio = game_.radioAudio();
        audio.setMuted(!audio.muted());
        radio_.say(audio.muted() ? "Sound off. M to turn it back on." : "Radio check. Sound is back on.");
        return;
    }
    if (playerController_ != nullptr && director_->phase() == RaceDirector::Phase::Racing) {
        playerController_->onKeyDown(key);
    }
}

// New radio messages beep and are read out (RadioAudio).
void RaceScene::sendRadioSound(double dt) {
    RadioAudio& audio = game_.radioAudio();
    for (const RadioMessage& m : radio_.takeNew()) audio.message(m.text, m.speaker == Speaker::Driver);
    audio.update(dt);
}

// What a car's engine is doing, worked out from what the car does (the sound never changes the race).
EngineState RaceScene::engineState(const Car& car, double accel) const {
    EngineState s;
    s.speedKmh = car.speedKmh();
    s.running = !car.retired();
    if (director_->phase() == RaceDirector::Phase::StartLights) {
        if (director_->lightsOn() > 0) s.launchRpm = 9000.0 + 150.0 * (car.id() % 7);  // revving for the start
        s.throttle = director_->lightsOn() > 0 ? 0.7 : 0.0;
        return s;
    }
    // (isBraking() is also on while a car eases off in a corner: only real braking counts here)
    if (car.cornerPhase() == CornerPhase::Braking || accel < kBrakingDecel) {
        s.braking = true;
        s.throttle = 0.0;
    } else if (car.inPitLane()) {
        s.throttle = car.pitPhase() == PitPhase::Stopped || car.waitingForBox() ? 0.0 : 0.45;  // speed limiter
    } else if (car.spinning() || car.finished()) {
        s.throttle = car.spinning() ? 0.05 : 0.35;  // the cool-down lap
    } else if (car.cornerPhase() == CornerPhase::Cornering) {
        s.throttle = accel > 1.0 ? 1.0 : 0.55;      // turning in, then back on the power
    } else {
        s.throttle = accel < -2.0 ? 0.15 : 1.0;     // on a straight: flat out, unless held up
    }
    return s;
}

void RaceScene::updateEngineSound(double dt) {
    const bool running = !paused_ && !resultsShown_;
    const Vec2 you = player_->worldPosition();
    std::vector<std::pair<double, const Car*>> near;
    for (const auto& car : cars_) {
        const int id = car->id();
        if (running && dt > 0.0) {
            const double a = (car->speed() - lastSpeed_[id]) / dt;
            accel_[id] += (a - accel_[id]) * std::min(1.0, dt / 0.15);
        }
        lastSpeed_[id] = car->speed();
        if (car.get() == player_) continue;
        const Vec2 pos = car->worldPosition();
        const double d = std::hypot(pos.x - you.x, pos.y - you.y);
        if (running && lastDist_[id] >= 0.0 && dt > 0.0) {
            closing_[id] += ((d - lastDist_[id]) / dt - closing_[id]) * std::min(1.0, dt / 0.2);
        }
        lastDist_[id] = d;
        if (d < kHearingRange && !car->stopped()) near.push_back({d, car.get()});
    }
    std::sort(near.begin(), near.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    std::vector<EngineState> others;
    std::vector<int> ids;
    for (const auto& [d, car] : near) {
        if (others.size() >= static_cast<size_t>(EngineSound::kOthers) + 2) break;
        EngineState s = engineState(*car, accel_[car->id()]);
        const double fade = 1.0 - d / kHearingRange;  // nothing at the edge of the range
        s.gain = kOtherGain * kNearDistance / (kNearDistance + d) * fade;
        s.pan = std::clamp((car->worldPosition().x - you.x) / kPanWidth, -1.0, 1.0) * 0.85;
        s.doppler = std::clamp(kSpeedOfSound / (kSpeedOfSound + closing_[car->id()]), 0.85, 1.15);
        others.push_back(s);
        ids.push_back(car->id());
    }
    EngineState mine = engineState(*player_, accel_[player_->id()]);
    const bool muted = !running || game_.radioAudio().muted();
    engine_.update(dt, mine, others, ids, muted, game_.radioAudio().talking());
}

void RaceScene::updatePaused(double dt) {
    paused_ = true;
    clock_ += dt;
    updateEngineSound(dt);  // the engines fade out
}

void RaceScene::restart() {
    game_.radioAudio().clear();
    game_.startRace(playerCode_);
}

void RaceScene::update(double dt) {
    paused_ = false;
    clock_ += dt;
    updateEngineSound(dt);
    if (resultsShown_) return;
    if (skipRace_) {
        showResults();
        return;
    }
    if (player_->finished() || player_->stopped()) {
        sinceEnd_ += dt;
        if (sinceEnd_ >= kResultsDelay) {
            showResults();
            return;
        }
    }

    director_->update(dt, game_.rng());
    orders_.update(dt, *player_, *director_, radio_, game_.rng());
    radio_.watch(*player_, *director_);
    radio_.update(dt);
    sendRadioSound(dt);
    hud_->update(dt, *player_);
    camera_.follow(player_->worldPosition(), track_.headingAt(player_->lapDistance()), player_->speed(), dt);
}

void RaceScene::showResults() {
    if (resultsShown_) return;
    resultsShown_ = true;
    fastForward(*director_, game_.rng());
    RaceResults results = RaceResults::build(*director_, *player_, track_.name());

    // Demo options --podium / --no-podium: the same driver races again (new dice) a few times; a
    // real result in the wanted places is kept. Otherwise the closest finish is moved there
    // (to the nearest wanted place), so the demo never waits.
    if (finishFrom_ > 0) {
        const int from = finishFrom_, to = std::min(finishTo_, static_cast<int>(results.rows.size()));
        RaceResults best = results;
        int tries = 1;
        for (; placesOff(best, from, to) > 0 && tries < kDemoTries; ++tries) {
            RaceGrid grid = RaceSetup::build(game_.roster(), track_, game_.rng(), playerCode_, true, true);
            RaceDirector director(track_, grid.cars, laps_, game_.rng());
            fastForward(director, game_.rng());
            RaceResults next = RaceResults::build(director, *grid.player, track_.name());
            if (placesOff(next, from, to) < placesOff(best, from, to)) best = std::move(next);
        }
        const bool real = placesOff(best, from, to) == 0;
        const int raced = best.player().out ? 0 : best.player().position;
        if (!real) movePlayerTo(best, raced == 0 ? (from <= 3 ? to : from) : std::clamp(raced, from, to));
        const std::string how = real ? "raced" : "moved from " + (raced > 0 ? "P" + std::to_string(raced) : "a DNF");
        std::fprintf(stderr, "%s: %s P%d (%s, %d simulated race%s)\n", from <= 3 ? "--podium" : "--no-podium",
                     playerCode_.c_str(), best.player().position, how.c_str(), tries, tries == 1 ? "" : "s");
        results = std::move(best);
    }
    game_.changeScene(std::make_unique<EndingScene>(game_, std::move(results)));
}

void RaceScene::draw() {
    // Ground (grass, or the city at night) and the circuit, in world space
    camera_.apply();
    Vec2 topLeft, bottomRight;
    camera_.visibleArea(topLeft, bottomRight);
    track_.drawGround(topLeft, bottomRight);
    track_.draw(game_.roster().teams());

    for (const auto& car : cars_) {
        if (car.get() != player_) car->draw();
    }
    const Vec2 p = player_->worldPosition();
    al_draw_circle(static_cast<float>(p.x), static_cast<float>(p.y), 7.0f, al_map_rgb(255, 215, 0), 0.6f);
    player_->draw();

    // Screen space
    Screen::useScreenTransform();
    hud_->draw(*player_, cars_, *director_, radio_, orders_, camera_, clock_);

    if (!paused_ && (player_->finished() || player_->stopped())) drawFinishOverlay();
}

void RaceScene::drawFinishOverlay() const {
    const float w = 460, h = 130, x = Game::kWidth / 2.0f - w / 2, y = 150;
    al_draw_filled_rounded_rectangle(x, y, x + w, y + h, 8, 8, al_premul_rgba(10, 10, 14, 220));
    // Chequered strip (only for cars that took the flag)
    for (int i = 0; i < 23 && player_->finished(); ++i) {
        for (int row = 0; row < 2; ++row) {
            const bool black = (i + row) % 2 == 0;
            al_draw_filled_rectangle(x + i * 20, y + row * 10, x + i * 20 + 20, y + row * 10 + 10,
                                     black ? al_map_rgb(20, 20, 20) : al_map_rgb(240, 240, 240));
        }
    }
    // The ending screens follow (EndingScene) after a few seconds.
    std::string title, reason;
    ALLEGRO_COLOR color = al_map_rgb(255, 215, 0);
    if (player_->disqualified()) {
        title = "DISQUALIFIED";
        reason = "Only one tyre compound used: two are mandatory";
        color = al_map_rgb(230, 60, 60);
    } else if (player_->retired()) {
        title = "DNF";
        reason = (player_->retireCause() == RetireCause::Collision ? "Crash damage on lap " : "Power unit failure on lap ") +
                 std::to_string(player_->lapsCompleted() + 1);
        color = al_map_rgb(230, 60, 60);
    } else {
        title = "FINISHED  P" + std::to_string(director_->positionOf(*player_));
    }
    Text::draw(x + w / 2, y + 28, color, 40, ALLEGRO_ALIGN_CENTRE, title);
    if (!reason.empty()) Text::draw(x + w / 2, y + 74, al_map_rgb(220, 220, 220), 16, ALLEGRO_ALIGN_CENTRE, reason);
    Text::draw(x + w / 2, y + 100, al_map_rgb(170, 170, 170), 16, ALLEGRO_ALIGN_CENTRE,
               "ENTER  results");
}
