#include "ui/EscMenu.h"

#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "core/Settings.h"
#include "ui/HudStyle.h"
#include "ui/Screen.h"
#include "ui/Text.h"

using namespace hud;

namespace {

constexpr float kPanelW = 460;
constexpr float kRowH = 46;
constexpr float kHeaderH = 92, kFooterH = 54;
constexpr int kSegments = Settings::kMaxLevel;

}  // namespace

void EscMenu::open(bool inRace, bool atMainMenu) {
    open_ = true;
    inRace_ = inRace;
    selected_ = 0;
    items_ = {Item::Resume};
    if (inRace) items_.push_back(Item::Restart);
    items_.push_back(Item::Music);
    items_.push_back(Item::Sound);
    if (!atMainMenu) items_.push_back(Item::MainMenu);
    items_.push_back(Item::Quit);
}

const char* EscMenu::label(Item item, bool inRace) {
    switch (item) {
        case Item::Resume: return inRace ? "Resume" : "Back";
        case Item::Restart: return "Restart race";
        case Item::Music: return "Music";
        case Item::Sound: return "Sound effects";
        case Item::MainMenu: return inRace ? "Leave race (main menu)" : "Main menu";
        case Item::Quit: return "Quit game";
    }
    return "";
}

EscMenu::Action EscMenu::handleKey(int key, Settings& settings) {
    const int n = static_cast<int>(items_.size());
    const Item item = items_[selected_];
    int* level = item == Item::Music ? &settings.music : item == Item::Sound ? &settings.sound : nullptr;
    const Action changed = item == Item::Music ? Action::MusicChanged : Action::SoundChanged;

    switch (key) {
        case ALLEGRO_KEY_ESCAPE:
            return Action::Close;
        case ALLEGRO_KEY_UP:
            selected_ = (selected_ + n - 1) % n;
            return Action::None;
        case ALLEGRO_KEY_DOWN:
            selected_ = (selected_ + 1) % n;
            return Action::None;
        case ALLEGRO_KEY_LEFT:
        case ALLEGRO_KEY_RIGHT: {
            if (level == nullptr) return Action::None;
            const int before = *level;
            *level = std::clamp(*level + (key == ALLEGRO_KEY_RIGHT ? 1 : -1), 0, Settings::kMaxLevel);
            return *level != before ? changed : Action::None;
        }
        case ALLEGRO_KEY_ENTER:
        case ALLEGRO_KEY_SPACE:
            switch (item) {
                case Item::Resume: return Action::Close;
                case Item::Restart: return Action::Restart;
                case Item::MainMenu: return Action::MainMenu;
                case Item::Quit: return Action::Quit;
                case Item::Music:
                case Item::Sound:
                    // ENTER on a volume: off, or back to full from off
                    *level = *level > 0 ? 0 : Settings::kMaxLevel;
                    return changed;
            }
            return Action::None;
        default:
            return Action::None;
    }
}

void EscMenu::draw(const Settings& settings) const {
    if (!open_) return;
    Screen::useScreenTransform();
    al_draw_filled_rectangle(0, 0, Screen::kWidth, Screen::kHeight, al_premul_rgba(0, 0, 0, 165));

    const float h = kHeaderH + kRowH * items_.size() + kFooterH;
    const float x = (Screen::kWidth - kPanelW) / 2, y = (Screen::kHeight - h) / 2;
    al_draw_filled_rounded_rectangle(x, y, x + kPanelW, y + h, 12, 12, rgb(16, 18, 24));
    al_draw_rounded_rectangle(x, y, x + kPanelW, y + h, 12, 12, rgb(60, 64, 74), 1.5f);
    // A red stripe across the top, like a timing screen
    al_draw_filled_rectangle(x + 24, y + 20, x + 72, y + 25, red());

    Text::draw(x + 24, y + 34, white(), 34, ALLEGRO_ALIGN_LEFT, inRace_ ? "PAUSED" : "SETTINGS");

    for (size_t i = 0; i < items_.size(); ++i) {
        const Item item = items_[i];
        const bool on = static_cast<int>(i) == selected_;
        const float ry = y + kHeaderH + kRowH * i;
        if (on) {
            al_draw_filled_rounded_rectangle(x + 12, ry + 3, x + kPanelW - 12, ry + kRowH - 3, 6, 6, rgb(38, 42, 52));
            al_draw_filled_rectangle(x + 12, ry + 9, x + 16, ry + kRowH - 9, red());
        }
        const ALLEGRO_COLOR c = item == Item::Quit && on ? rgb(255, 120, 110) : on ? white() : grey();
        Text::draw(x + 30, ry + 13, c, 19, ALLEGRO_ALIGN_LEFT, label(item, inRace_));
        if (item == Item::Music) drawVolume(x + kPanelW - 236, ry + 12, settings.music, on);
        if (item == Item::Sound) drawVolume(x + kPanelW - 236, ry + 12, settings.sound, on);
    }

    const float pulse = 0.65f + 0.35f * static_cast<float>(std::sin(clock_ * 4.0));
    const unsigned char g = static_cast<unsigned char>(150 * pulse);
    Text::draw(x + kPanelW / 2, y + h - 34, rgb(g, g, g + 10), 13, ALLEGRO_ALIGN_CENTRE,
               "UP / DOWN  choose    LEFT / RIGHT  volume    ENTER  select    ESC  close");
}

// < [##########] >  10
void EscMenu::drawVolume(float x, float y, int level, bool selected) const {
    const ALLEGRO_COLOR arrow = selected ? white() : dim();
    al_draw_filled_triangle(x, y + 11, x + 9, y + 4, x + 9, y + 18, level > 0 ? arrow : dim());
    const float segW = 13, gap = 3, bx = x + 18;
    for (int i = 0; i < kSegments; ++i) {
        const float sx = bx + i * (segW + gap);
        const bool lit = i < level;
        // Louder segments are taller, like a volume wedge
        const float top = y + 18 - (6 + 12.0f * (i + 1) / kSegments);
        al_draw_filled_rectangle(sx, top, sx + segW, y + 18,
                                 lit ? (selected ? green() : rgb(60, 150, 100)) : rgb(48, 52, 60));
    }
    const float ax = bx + kSegments * (segW + gap) + 6;
    al_draw_filled_triangle(ax + 9, y + 11, ax, y + 4, ax, y + 18, level < kSegments ? arrow : dim());
    Text::draw(ax + 36, y + 1, selected ? white() : grey(), 17, ALLEGRO_ALIGN_RIGHT,
               level == 0 ? "OFF" : std::to_string(level));
}
