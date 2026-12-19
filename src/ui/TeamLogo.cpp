#include "ui/TeamLogo.h"

#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include "ui/Text.h"

namespace {

constexpr float kPi = 3.14159265f;

struct P {
    float x, y;
};

std::map<std::string, ALLEGRO_BITMAP*> g_pngs;  // nullptr = looked for it, no file
float g_alpha = 1.0f;

// Colour with the current alpha, premultiplied for Allegro's default blender.
ALLEGRO_COLOR col(int r, int g, int b) {
    return al_map_rgba_f(r / 255.0f * g_alpha, g / 255.0f * g_alpha, b / 255.0f * g_alpha, g_alpha);
}

// Filled simple polygon; the points may come in either order.
void fill(std::vector<P> pts, ALLEGRO_COLOR c) {
    float area = 0.0f;
    for (size_t i = 0; i < pts.size(); ++i) {
        const P& a = pts[i];
        const P& b = pts[(i + 1) % pts.size()];
        area += a.x * b.y - b.x * a.y;
    }
    if (area > 0.0f) std::reverse(pts.begin(), pts.end());  // counter-clockwise on screen
    std::vector<float> v;
    for (const P& p : pts) {
        v.push_back(p.x);
        v.push_back(p.y);
    }
    al_draw_filled_polygon(v.data(), static_cast<int>(pts.size()), c);
}

std::vector<P> moved(const std::vector<P>& pts, float scale, float dx, float dy, bool mirror = false) {
    std::vector<P> out;
    for (const P& p : pts) out.push_back({(mirror ? -p.x : p.x) * scale + dx, p.y * scale + dy});
    return out;
}

// A charging bull facing right (Red Bull, Racing Bulls): head down, horns forward, tail up.
const std::vector<P>& bull() {
    static const std::vector<P> pts = {
        {-0.86f, -0.04f}, {-0.62f, -0.14f}, {-0.42f, -0.24f}, {-0.26f, -0.18f}, {-0.20f, -0.10f}, {-0.04f, -0.30f},
        {-0.14f, -0.06f}, {-0.08f, 0.04f},  {-0.02f, 0.20f},  {-0.12f, 0.22f},  {-0.24f, 0.16f},  {-0.34f, 0.24f},
        {-0.20f, 0.36f},  {-0.10f, 0.46f},  {-0.16f, 0.50f},  {-0.30f, 0.40f},  {-0.46f, 0.28f},  {-0.62f, 0.30f},
        {-0.80f, 0.44f},  {-0.90f, 0.44f},  {-0.86f, 0.38f},  {-0.74f, 0.24f},  {-0.84f, 0.10f},  {-0.90f, 0.02f},
        {-0.97f, -0.10f}, {-1.00f, -0.28f}, {-0.93f, -0.12f}};
    return pts;
}

// ----- The emblems, in a unit box: x and y from -1 to 1, y down. Shapes follow the badges
// around the 2026 engine-supplier chart; on the dark HUD, parts that are black there are white. -----

void mercedes() {
    const ALLEGRO_COLOR light = col(232, 235, 240), dark = col(150, 156, 166);
    al_draw_circle(0, 0, 0.86f, col(200, 205, 212), 0.12f);
    for (int k = 0; k < 3; ++k) {
        const float a = -kPi / 2 + k * 2 * kPi / 3;
        const P tip{std::cos(a) * 0.82f, std::sin(a) * 0.82f};
        const P left{std::cos(a - kPi / 3) * 0.16f, std::sin(a - kPi / 3) * 0.16f};
        const P right{std::cos(a + kPi / 3) * 0.16f, std::sin(a + kPi / 3) * 0.16f};
        al_draw_filled_triangle(tip.x, tip.y, left.x, left.y, 0, 0, light);
        al_draw_filled_triangle(tip.x, tip.y, right.x, right.y, 0, 0, dark);
    }
}

void ferrari() {
    const std::vector<P> shield = {{-0.60f, -0.88f}, {0.60f, -0.88f}, {0.60f, 0.40f}, {0.0f, 0.95f}, {-0.60f, 0.40f}};
    fill(shield, col(255, 205, 0));
    const float y0 = -0.88f, y1 = -0.72f, w = 1.2f / 3;
    al_draw_filled_rectangle(-0.60f, y0, -0.60f + w, y1, col(0, 146, 70));
    al_draw_filled_rectangle(-0.60f + w, y0, -0.60f + 2 * w, y1, col(250, 250, 250));
    al_draw_filled_rectangle(-0.60f + 2 * w, y0, 0.60f, y1, col(206, 43, 55));
    // The prancing horse, rearing, facing left.
    fill({{-0.34f, -0.38f}, {-0.24f, -0.52f}, {-0.17f, -0.64f}, {-0.12f, -0.52f}, {0.00f, -0.40f}, {0.08f, -0.22f},
          {0.22f, -0.14f}, {0.30f, -0.12f}, {0.42f, -0.32f}, {0.48f, -0.26f}, {0.38f, -0.04f}, {0.32f, 0.06f},
          {0.28f, 0.24f}, {0.30f, 0.40f}, {0.30f, 0.60f}, {0.20f, 0.60f}, {0.20f, 0.42f}, {0.12f, 0.24f},
          {-0.02f, 0.12f}, {-0.10f, 0.08f}, {-0.26f, 0.06f}, {-0.38f, 0.16f}, {-0.40f, 0.08f}, {-0.24f, -0.04f},
          {-0.14f, -0.10f}, {-0.20f, -0.26f}, {-0.30f, -0.30f}},
         col(15, 15, 15));
    std::vector<float> v;
    for (const P& p : shield) {
        v.push_back(p.x);
        v.push_back(p.y);
    }
    al_draw_polygon(v.data(), 5, ALLEGRO_LINE_JOIN_ROUND, col(190, 150, 0), 0.05f, 1.0f);
}

void redBull() {
    al_draw_filled_circle(0, -0.08f, 0.34f, col(255, 196, 0));
    fill(moved(bull(), 0.95f, -0.02f, 0.02f), col(214, 30, 48));
    fill(moved(bull(), 0.95f, 0.02f, 0.02f, true), col(214, 30, 48));
}

// Bezier point
P bez(P a, P b, P c, P d, float t) {
    const float u = 1 - t;
    return {u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x,
            u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y};
}

void mcLaren() {
    // The speedmark: a black swoosh rising to the right, thin at the tail, a sharp point at the front.
    const P a{-0.95f, 0.55f}, b{-0.30f, 0.05f}, c{0.35f, -0.35f}, d{0.98f, -0.40f};
    std::vector<P> top, bottom;
    constexpr int kSteps = 28;
    for (int i = 0; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        const P p = bez(a, b, c, d, t);
        const P q = bez(a, b, c, d, std::min(1.0f, t + 0.01f));
        const P r = bez(a, b, c, d, std::max(0.0f, t - 0.01f));
        const float len = std::max(1e-4f, std::hypot(q.x - r.x, q.y - r.y));
        const P n{-(q.y - r.y) / len, (q.x - r.x) / len};
        // max(0): sin(pi) comes out a hair below zero, and pow() of that is NaN.
        const float wave = std::max(0.0f, std::sin(kPi * std::pow(t, 1.6f)));
        const float thick = 0.46f * std::pow(wave, 1.2f) * (0.35f + 0.75f * t);
        top.push_back(p);
        bottom.push_back({p.x + n.x * thick, p.y + n.y * thick});
    }
    std::vector<P> outline = top;
    for (auto it = bottom.rbegin(); it != bottom.rend(); ++it) outline.push_back(*it);
    fill(outline, col(239, 135, 51));  // papaya
}

void alpine() {
    // A blue italic A whose crossbar runs out to the left like a stripe.
    const ALLEGRO_COLOR blue = col(40, 140, 235);
    fill({{-0.70f, 0.70f}, {-0.42f, 0.70f}, {0.12f, -0.52f}, {0.08f, -0.80f}, {-0.10f, -0.80f}}, blue);
    fill({{0.08f, -0.80f}, {0.30f, -0.80f}, {0.72f, 0.70f}, {0.44f, 0.70f}, {0.12f, -0.52f}}, blue);
    fill({{-0.95f, 0.42f}, {0.36f, 0.12f}, {0.42f, 0.30f}, {-0.90f, 0.56f}}, blue);
}

void haas() {
    // A red outline H, leaning forward, inside an open ring.
    const ALLEGRO_COLOR red = col(222, 28, 38);
    al_draw_arc(0, 0, 0.86f, kPi * 0.55f, kPi * 0.75f, red, 0.11f);  // the lower-left sweep
    const auto bar = [&red](float x) {
        const float v[] = {x - 0.14f, 0.66f, x + 0.12f, -0.66f, x + 0.36f, -0.66f, x + 0.10f, 0.66f};
        al_draw_polygon(v, 4, ALLEGRO_LINE_JOIN_MITER, red, 0.09f, 4.0f);
    };
    bar(-0.52f);
    bar(0.12f);
    al_draw_line(-0.28f, -0.02f, 0.28f, -0.02f, red, 0.18f);
}

void audi() {
    for (int i = 0; i < 4; ++i) al_draw_circle(-0.63f + 0.42f * i, 0, 0.3f, col(240, 240, 242), 0.08f);
}

void williams() {
    // The W: the first half in light blue, the second in Williams blue.
    const ALLEGRO_COLOR light = col(90, 200, 250), dark = col(30, 110, 230);
    const float a[] = {-0.90f, -0.60f, -0.48f, 0.60f, -0.02f, -0.12f};
    const float b[] = {-0.02f, -0.12f, 0.44f, 0.60f, 0.90f, -0.60f};
    al_draw_polyline(a, 2 * sizeof(float), 3, ALLEGRO_LINE_JOIN_MITER, ALLEGRO_LINE_CAP_NONE, light, 0.24f, 4.0f);
    al_draw_polyline(b, 2 * sizeof(float), 3, ALLEGRO_LINE_JOIN_MITER, ALLEGRO_LINE_CAP_NONE, dark, 0.24f, 4.0f);
}

void astonMartin() {
    // Wide, flat wings with the name plate in the middle.
    const ALLEGRO_COLOR wing = col(225, 228, 232);
    for (int i = 0; i < 5; ++i) {
        const float y = -0.24f + i * 0.11f;
        const float reach = 0.98f - 0.17f * i;
        for (float side : {-1.0f, 1.0f}) {
            fill({{side * 0.26f, y - 0.035f}, {side * reach, y - 0.14f + 0.02f * i}, {side * (reach - 0.06f), y - 0.08f + 0.02f * i},
                  {side * 0.26f, y + 0.035f}},
                 wing);
        }
    }
    al_draw_filled_rectangle(-0.32f, -0.34f, 0.32f, 0.04f, col(240, 240, 242));
    al_draw_line(-0.22f, -0.15f, 0.22f, -0.15f, col(40, 42, 48), 0.05f);  // the lettering
}

void cadillac() {
    // The wide 2026 crest: black outline, black and white blocks.
    const std::vector<P> crest = {{-0.92f, -0.52f}, {-0.30f, -0.62f}, {0.0f, -0.48f}, {0.30f, -0.62f},
                                  {0.92f, -0.52f},  {0.80f, 0.22f},   {0.0f, 0.62f},  {-0.80f, 0.22f}};
    const ALLEGRO_COLOR black = col(240, 240, 242);  // black on the real crest, white on the dark HUD
    for (int i = 0; i < 4; ++i) {
        const float x0 = -0.72f + i * 0.36f;
        al_draw_filled_rectangle(x0, (i % 2 == 0) ? -0.42f : -0.08f, x0 + 0.36f, (i % 2 == 0) ? -0.08f : 0.24f, black);
    }
    std::vector<float> v;
    for (const P& p : crest) {
        v.push_back(p.x);
        v.push_back(p.y);
    }
    al_draw_polygon(v.data(), static_cast<int>(crest.size()), ALLEGRO_LINE_JOIN_MITER, black, 0.09f, 4.0f);
}

void racingBullsBull() {
    fill(moved(bull(), 0.95f, -0.47f, 0.42f, true), col(240, 240, 242));  // charging left, under the letters
}

ALLEGRO_BITMAP* png(const std::string& teamId) {
    auto it = g_pngs.find(teamId);
    if (it != g_pngs.end()) return it->second;
    ALLEGRO_BITMAP* bmp = al_load_bitmap(("data/logos/" + teamId + ".png").c_str());
    g_pngs[teamId] = bmp;
    return bmp;
}

}  // namespace

namespace TeamLogo {

void draw(const std::string& teamId, float cx, float cy, float size, float alpha) {
    g_alpha = std::clamp(alpha, 0.0f, 1.0f);

    if (ALLEGRO_BITMAP* bmp = png(teamId)) {
        const float w = static_cast<float>(al_get_bitmap_width(bmp)), h = static_cast<float>(al_get_bitmap_height(bmp));
        const float scale = size / std::max(w, h);
        al_draw_tinted_scaled_bitmap(bmp, al_map_rgba_f(g_alpha, g_alpha, g_alpha, g_alpha), 0, 0, w, h,
                                     cx - w * scale / 2, cy - h * scale / 2, w * scale, h * scale, 0);
        return;
    }
    // The emblem in a unit box: (-1, -1) .. (1, 1) maps onto the size x size square.
    ALLEGRO_TRANSFORM t;
    const ALLEGRO_TRANSFORM saved = *al_get_current_transform();
    al_identity_transform(&t);
    al_scale_transform(&t, size * 0.48f, size * 0.48f);
    al_translate_transform(&t, cx, cy);
    al_compose_transform(&t, &saved);
    al_use_transform(&t);

    bool drawn = true;
    if (teamId == "MER") mercedes();
    else if (teamId == "FER") ferrari();
    else if (teamId == "RBR") redBull();
    else if (teamId == "MCL") mcLaren();
    else if (teamId == "ALP") alpine();
    else if (teamId == "HAA") haas();
    else if (teamId == "AUD") audi();
    else if (teamId == "WIL") williams();
    else if (teamId == "AST") astonMartin();
    else if (teamId == "CAD") cadillac();
    else if (teamId == "RBT") racingBullsBull();
    else drawn = false;

    al_use_transform(&saved);
    if (teamId == "RBT") {
        const int textSize = std::max(8, static_cast<int>(size * 0.36f));
        Text::draw(cx, cy - size * 0.48f, col(240, 240, 242), textSize, ALLEGRO_ALIGN_CENTRE, "RB");
    }
    if (!drawn) {  // a team without an emblem: its id on the badge
        const int textSize = std::max(8, static_cast<int>(size * 0.3f));
        Text::draw(cx, cy - Text::lineHeight(textSize) / 2.0f, col(240, 240, 242), textSize, ALLEGRO_ALIGN_CENTRE, teamId);
    }
}

void shutdown() {
    for (auto& entry : g_pngs) {
        if (entry.second != nullptr) al_destroy_bitmap(entry.second);
    }
    g_pngs.clear();
}

}  // namespace TeamLogo
