#include "scenes/TrackSelectScene.h"

#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "core/Game.h"
#include "race/RaceContext.h"
#include "track/Track.h"
#include "ui/Format.h"
#include "ui/HudStyle.h"
#include "ui/Text.h"

using namespace hud;

namespace {

constexpr const char* kTrackFolder = "data/tracks";
constexpr int kLapChoices[] = {kDemoLaps, 3, 5, 10};  // 2 = demo mode
constexpr int kLapChoiceCount = 4;
constexpr float kCardTop = 108, kCardH = 440;

ALLEGRO_COLOR faded(ALLEGRO_COLOR c, float alpha) {
    float r, g, b, a;
    al_unmap_rgba_f(c, &r, &g, &b, &a);
    return al_map_rgba_f(r * alpha, g * alpha, b * alpha, a * alpha);
}

}  // namespace

TrackSelectScene::TrackSelectScene(Game& game, const GameOptions& options) : Scene(game) {
    // Every circuit file in the folder; one that does not load is skipped (and reported).
    std::vector<std::string> paths;
    std::error_code ec;
    for (const auto& file : std::filesystem::directory_iterator(kTrackFolder, ec)) {
        if (file.path().extension() == ".txt") paths.push_back(file.path().generic_string());
    }
    for (const std::string& path : paths) {
        auto track = std::make_unique<Track>();
        std::string error;
        if (track->load(path, error)) tracks_.push_back({path, std::move(track)});
        else std::fprintf(stderr, "%s\n", error.c_str());
    }
    std::sort(tracks_.begin(), tracks_.end(),
              [](const Entry& a, const Entry& b) { return a.track->name() < b.track->name(); });
    game_.music().play("f1_theme", true);  // the menu music (keeps going into the team draw)
    if (tracks_.empty()) error_ = std::string("No circuit files found in ") + kTrackFolder;

    // Start on the circuit and lap count of the last race.
    const std::filesystem::path current(options.trackPath);
    for (size_t i = 0; i < tracks_.size(); ++i) {
        if (std::filesystem::equivalent(tracks_[i].path, current, ec)) selected_ = static_cast<int>(i);
    }
    for (int i = 0; i < kLapChoiceCount; ++i) {
        if (kLapChoices[i] == options.laps) lapChoice_ = i;
    }
}

TrackSelectScene::~TrackSelectScene() = default;

void TrackSelectScene::handleInput(const ALLEGRO_EVENT& event) {
    if (event.type != ALLEGRO_EVENT_KEY_DOWN) return;
    const int count = static_cast<int>(tracks_.size());
    switch (event.keyboard.keycode) {
        case ALLEGRO_KEY_LEFT:
            if (count > 0) selected_ = (selected_ + count - 1) % count;
            break;
        case ALLEGRO_KEY_RIGHT:
            if (count > 0) selected_ = (selected_ + 1) % count;
            break;
        case ALLEGRO_KEY_UP:
            lapChoice_ = std::min(lapChoice_ + 1, kLapChoiceCount - 1);
            break;
        case ALLEGRO_KEY_DOWN:
            lapChoice_ = std::max(lapChoice_ - 1, 0);
            break;
        case ALLEGRO_KEY_ENTER:
            if (count > 0) {
                game_.setRace(tracks_[selected_].path, kLapChoices[lapChoice_]);
                game_.startTeamDraw();
            }
            break;
        case ALLEGRO_KEY_BACKSPACE:
            game_.showMainMenu();
            break;
        default:
            break;
    }
}

void TrackSelectScene::update(double dt) { clock_ += dt; }

void TrackSelectScene::draw() {
    al_clear_to_color(rgb(14, 15, 20));
    const float cx = Game::kWidth / 2.0f;
    Text::draw(cx, 22, white(), 32, ALLEGRO_ALIGN_CENTRE, "CHOOSE A CIRCUIT");
    if (!error_.empty()) {
        Text::draw(cx, 300, red(), 20, ALLEGRO_ALIGN_CENTRE, error_);
        return;
    }
    Text::draw(cx, 62, grey(), 15, ALLEGRO_ALIGN_CENTRE, "Then the team draw picks your team and driver");

    // The cards side by side, as wide as fits.
    const int n = static_cast<int>(tracks_.size());
    const float gap = 28, maxW = 400;
    const float w = std::min(maxW, (Game::kWidth - 120 - gap * (n - 1)) / n);
    const float left = cx - (n * w + (n - 1) * gap) / 2;
    for (int i = 0; i < n; ++i) drawCard(left + i * (w + gap) + w / 2, kCardTop, w, kCardH, tracks_[i], i == selected_);

    drawLaps(cx, kCardTop + kCardH + 26);

    const float pulse = 0.65f + 0.35f * static_cast<float>(std::sin(clock_ * 4.0));
    Text::draw(cx, 688, faded(grey(), pulse), 15, ALLEGRO_ALIGN_CENTRE,
               "LEFT / RIGHT  circuit      UP / DOWN  laps      ENTER  team draw      BACKSPACE  main menu");
}

void TrackSelectScene::drawCard(float cx, float top, float w, float h, const Entry& entry, bool selected) const {
    const Track& track = *entry.track;
    const float x = cx - w / 2, alpha = selected ? 1.0f : 0.45f;
    // Day circuits on a green card, night races on a deep blue one.
    const ALLEGRO_COLOR base = track.night() ? rgb(20, 24, 44) : rgb(22, 42, 30);
    if (selected) {
        for (int i = 3; i >= 1; --i) {
            const float g = i * 4.0f;
            al_draw_filled_rounded_rectangle(x - g, top - g, x + w + g, top + h + g, 14 + g, 14 + g,
                                             al_premul_rgba(255, 255, 255, 10));
        }
    }
    al_draw_filled_rounded_rectangle(x, top, x + w, top + h, 12, 12, faded(base, alpha));
    al_draw_rounded_rectangle(x, top, x + w, top + h, 12, 12, selected ? white() : faded(dim(), alpha),
                              selected ? 3.0f : 1.5f);

    drawOutline(track, x + 28, top + 24, w - 56, 270, selected);

    Text::draw(cx, top + 318, faded(white(), alpha), 30, ALLEGRO_ALIGN_CENTRE, track.name());
    const std::string info = fmt::format("%.2f km", track.length() / 1000.0) + "     " +
                             std::to_string(track.corners().size()) + " braking zones     " +
                             std::to_string(track.straightZones().size()) + " Straight Mode zones";
    Text::draw(cx, top + 360, faded(grey(), alpha), 14, ALLEGRO_ALIGN_CENTRE, info);
    Text::draw(cx, top + 386, faded(track.night() ? rgb(150, 170, 255) : rgb(150, 210, 160), alpha), 14,
               ALLEGRO_ALIGN_CENTRE, track.night() ? "Night race" : "Day race");
}

// The circuit's shape, scaled to fit the box, with the start line.
void TrackSelectScene::drawOutline(const Track& track, float x, float y, float w, float h, bool selected) const {
    const std::vector<Vec2>& s = track.samples();
    if (s.size() < 2) return;
    double minX = s[0].x, maxX = s[0].x, minY = s[0].y, maxY = s[0].y;
    for (const Vec2& p : s) {
        minX = std::min(minX, p.x), maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y), maxY = std::max(maxY, p.y);
    }
    const double scale = std::min(w / (maxX - minX), h / (maxY - minY));
    const float ox = x + static_cast<float>((w - (maxX - minX) * scale) / 2);
    const float oy = y + static_cast<float>((h - (maxY - minY) * scale) / 2);
    std::vector<float> verts;
    for (size_t i = 0; i < s.size(); i += 4) {
        verts.push_back(ox + static_cast<float>((s[i].x - minX) * scale));
        verts.push_back(oy + static_cast<float>((s[i].y - minY) * scale));
    }
    verts.push_back(verts[0]);
    verts.push_back(verts[1]);
    const int count = static_cast<int>(verts.size() / 2);
    const ALLEGRO_COLOR line = selected ? white() : rgb(110, 114, 124);
    al_draw_polyline(verts.data(), 2 * sizeof(float), count, ALLEGRO_LINE_JOIN_ROUND, ALLEGRO_LINE_CAP_ROUND,
                     line, selected ? 5.0f : 3.0f, 1.0f);
    // A red dot on the start / finish line
    al_draw_filled_circle(verts[0], verts[1], selected ? 7.0f : 5.0f, rgb(230, 60, 60));
}

void TrackSelectScene::drawLaps(float cx, float y) const {
    const float chipW = 56, gap = 12;
    const float total = kLapChoiceCount * chipW + (kLapChoiceCount - 1) * gap;
    Text::draw(cx - total / 2 - 18, y + 2, grey(), 16, ALLEGRO_ALIGN_RIGHT, "LAPS");
    for (int i = 0; i < kLapChoiceCount; ++i) {
        const float x = cx - total / 2 + i * (chipW + gap);
        const bool on = i == lapChoice_;
        if (on) al_draw_filled_rounded_rectangle(x, y, x + chipW, y + 26, 5, 5, white());
        else al_draw_rounded_rectangle(x, y, x + chipW, y + 26, 5, 5, dim(), 1.5f);
        Text::draw(x + chipW / 2, y + 4, on ? rgb(15, 15, 20) : grey(), 17, ALLEGRO_ALIGN_CENTRE,
                   std::to_string(kLapChoices[i]));
    }
    if (isDemoRace(kLapChoices[lapChoice_])) {
        Text::draw(cx, y + 38, rgb(255, 196, 60), 15, ALLEGRO_ALIGN_CENTRE,
                   "DEMO MODE  -  a short race, and the other cars retire more often");
    }
}
