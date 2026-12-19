#pragma once

#include <vector>

struct Settings;

// The menu ESC opens over any screen: the settings (music and sound volume), plus
// Resume / Restart race / Main menu / Quit game where they make sense.
//   In a race it is the pause menu ("PAUSED", with Restart race); the race stands still.
//   UP / DOWN choose, LEFT / RIGHT change a volume, ENTER select, ESC close.
// Game owns it and carries out what it asks for (EscMenu::Action).
class EscMenu {
public:
    enum class Action { None, Close, Restart, MainMenu, Quit, MusicChanged, SoundChanged };

    // inRace: pause menu with Restart race. atMainMenu: no "Main menu" item.
    void open(bool inRace, bool atMainMenu);
    void close() { open_ = false; }
    bool isOpen() const { return open_; }

    // A key while the menu is open. Volumes are changed in `settings` straight away.
    Action handleKey(int key, Settings& settings);
    void update(double dt) { clock_ += dt; }
    void draw(const Settings& settings) const;

private:
    enum class Item { Resume, Restart, Music, Sound, MainMenu, Quit };

    static const char* label(Item item, bool inRace);
    void drawVolume(float x, float y, int level, bool selected) const;

    bool open_ = false;
    bool inRace_ = false;
    std::vector<Item> items_;
    int selected_ = 0;
    double clock_ = 0.0;
};
