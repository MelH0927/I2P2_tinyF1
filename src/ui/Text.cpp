#include "ui/Text.h"

#include <allegro5/allegro_ttf.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

std::string Text::ttfPath_;
std::map<int, ALLEGRO_FONT*> Text::fonts_;
ALLEGRO_FONT* Text::builtin_ = nullptr;

namespace {

// The font the game was designed with (macOS). Tried first.
const char* const kDesignFonts[] = {
    "/System/Library/Fonts/Supplemental/DIN Alternate Bold.ttf",
};

// Used when the design font is missing (another computer): a common bold sans-serif.
const char* const kFallbackFonts[] = {
    "/System/Library/Fonts/Supplemental/Arial Bold.ttf",            // macOS
    "/Library/Fonts/Arial Bold.ttf",                                // macOS (older)
    "C:/Windows/Fonts/arialbd.ttf",                                 // Windows
    "C:/Windows/Fonts/segoeuib.ttf",                                // Windows
    "/usr/share/fonts/truetype/msttcorefonts/Arial_Bold.ttf",       // Linux
    "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf", // Linux
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",         // Linux
};

// How many pixels one unit of the current transform covers (e.g. 2 on a Retina screen).
float currentScale() {
    const ALLEGRO_TRANSFORM* t = al_get_current_transform();
    if (t == nullptr) return 1.0f;
    const float det = t->m[0][0] * t->m[1][1] - t->m[0][1] * t->m[1][0];
    return std::max(0.25f, std::sqrt(std::fabs(det)));
}

// The font is loaded at the size it will have in pixels, so scaled text stays sharp.
int pixelSize(int size, float scale) {
    return std::max(1, static_cast<int>(std::lround(size * scale)));
}

}  // namespace

bool Text::init(bool fallbackOnly) {
    if (!al_init_font_addon() || !al_init_ttf_addon()) return false;
    builtin_ = al_create_builtin_font();

    // Try the design font; if it cannot be loaded, try the common fonts; if none of them
    // loads either, Allegro's built-in font is used.
    const auto tryFonts = [](const char* const* paths, size_t count) {
        for (size_t i = 0; i < count; ++i) {
            ALLEGRO_FONT* probe = al_load_ttf_font(paths[i], 16, 0);
            if (probe == nullptr) continue;
            ttfPath_ = paths[i];
            fonts_[16] = probe;
            return true;
        }
        return false;
    };
    const bool design = !fallbackOnly && tryFonts(kDesignFonts, std::size(kDesignFonts));
    const bool fallback = !design && tryFonts(kFallbackFonts, std::size(kFallbackFonts));
    if (design) std::fprintf(stderr, "font: %s\n", ttfPath_.c_str());
    else if (fallback) std::fprintf(stderr, "font: %s (%s)\n", ttfPath_.c_str(), fallbackOnly ? "--fallback" : "design font not found");
    else std::fprintf(stderr, "font: Allegro built-in (no TrueType font found)\n");
    return builtin_ != nullptr;
}

void Text::shutdown() {
    for (auto& entry : fonts_) al_destroy_font(entry.second);
    fonts_.clear();
    if (builtin_ != nullptr) al_destroy_font(builtin_);
    builtin_ = nullptr;
}

ALLEGRO_FONT* Text::fontFor(int size) {
    if (ttfPath_.empty()) return nullptr;
    auto it = fonts_.find(size);
    if (it != fonts_.end()) return it->second;
    ALLEGRO_FONT* font = al_load_ttf_font(ttfPath_.c_str(), size, 0);
    fonts_[size] = font;
    return font;
}

void Text::draw(float x, float y, ALLEGRO_COLOR color, int size, int align, const std::string& text) {
    const float pixels = currentScale();
    const int px = pixelSize(size, pixels);
    if (ALLEGRO_FONT* font = fontFor(px)) {
        if (px == size) {
            al_draw_text(font, color, std::round(x), std::round(y), align, text.c_str());
            return;
        }
        // Draw the big font shrunk back to `size` units; the transform scales it up again.
        ALLEGRO_TRANSFORM t, saved = *al_get_current_transform();
        al_identity_transform(&t);
        al_scale_transform(&t, static_cast<float>(size) / px, static_cast<float>(size) / px);
        al_translate_transform(&t, std::round(x * pixels) / pixels, std::round(y * pixels) / pixels);
        al_compose_transform(&t, &saved);
        al_use_transform(&t);
        al_draw_text(font, color, 0, 0, align, text.c_str());
        al_use_transform(&saved);
        return;
    }
    if (builtin_ == nullptr) return;

    // Built-in font: scale an 8 px font with a transform.
    const float scale = static_cast<float>(std::max(1, static_cast<int>(std::lround(size / 8.0))));
    const float w = al_get_text_width(builtin_, text.c_str()) * scale;
    float left = x;
    if (align == ALLEGRO_ALIGN_CENTRE) left -= w / 2;
    if (align == ALLEGRO_ALIGN_RIGHT) left -= w;

    ALLEGRO_TRANSFORM t, saved = *al_get_current_transform();
    al_identity_transform(&t);
    al_scale_transform(&t, scale, scale);
    al_translate_transform(&t, std::round(left), std::round(y));
    al_compose_transform(&t, &saved);
    al_use_transform(&t);
    al_draw_text(builtin_, color, 0, 0, 0, text.c_str());
    al_use_transform(&saved);
}

float Text::width(const std::string& text, int size) {
    const int px = pixelSize(size, currentScale());
    if (ALLEGRO_FONT* font = fontFor(px)) return al_get_text_width(font, text.c_str()) * static_cast<float>(size) / px;
    if (builtin_ == nullptr) return 0.0f;
    const float scale = static_cast<float>(std::max(1, static_cast<int>(std::lround(size / 8.0))));
    return al_get_text_width(builtin_, text.c_str()) * scale;
}

int Text::lineHeight(int size) {
    const int px = pixelSize(size, currentScale());
    if (ALLEGRO_FONT* font = fontFor(px)) {
        return static_cast<int>(std::lround(al_get_font_line_height(font) * static_cast<float>(size) / px));
    }
    return std::max(1, static_cast<int>(std::lround(size / 8.0))) * 8;
}

std::vector<std::string> Text::wrap(const std::string& text, int size, float maxWidth) {
    std::vector<std::string> lines;
    std::string line, word;
    const auto flushWord = [&]() {
        if (word.empty()) return;
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (!line.empty() && width(candidate, size) > maxWidth) {
            lines.push_back(line);
            line = word;
        } else {
            line = candidate;
        }
        word.clear();
    };
    for (char ch : text) {
        if (ch == ' ') flushWord();
        else word += ch;
    }
    flushWord();
    if (!line.empty()) lines.push_back(line);
    return lines;
}
