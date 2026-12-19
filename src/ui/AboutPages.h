#pragma once

#include <string>
#include <vector>

// The About pages of the main menu: what the game is, the 2026 rules it uses,
// the race rules, the controls and the credits. LEFT / RIGHT turn the page.
class AboutPages {
public:
    AboutPages();

    int count() const { return static_cast<int>(pages_.size()); }
    int page() const { return page_; }
    void reset() { page_ = 0; }
    void next() { page_ = (page_ + 1) % count(); }
    void previous() { page_ = (page_ + count() - 1) % count(); }

    // The whole About screen, over the menu background.
    void draw(double clock) const;

private:
    enum class Kind { Paragraph, Point, Key };
    struct Block {
        Kind kind;
        std::string head;  // Point: bold lead-in; Key: the key
        std::string text;
    };
    struct Page {
        std::string tab;   // short name in the tab row
        std::string title;
        std::vector<Block> blocks;
    };

    void drawTabs(float x, float y, float w) const;
    void drawPage(const Page& page, float x, float y, float w) const;

    std::vector<Page> pages_;
    int page_ = 0;
};
