#include "ui/Screen.h"

#include <algorithm>
#include <cmath>

float Screen::scale_ = 1.0f;
float Screen::offsetX_ = 0.0f;
float Screen::offsetY_ = 0.0f;
int Screen::pixelWidth_ = Screen::kWidth;
int Screen::pixelHeight_ = Screen::kHeight;

void Screen::resize(int pixelWidth, int pixelHeight) {
    pixelWidth_ = std::max(1, pixelWidth);
    pixelHeight_ = std::max(1, pixelHeight);
    scale_ = std::min(static_cast<float>(pixelWidth_) / kWidth, static_cast<float>(pixelHeight_) / kHeight);
    offsetX_ = std::floor((pixelWidth_ - kWidth * scale_) / 2.0f);
    offsetY_ = std::floor((pixelHeight_ - kHeight * scale_) / 2.0f);
}

void Screen::beginFrame() {
    al_reset_clipping_rectangle();
    ALLEGRO_TRANSFORM identity;
    al_identity_transform(&identity);
    al_use_transform(&identity);
    al_clear_to_color(al_map_rgb(0, 0, 0));
    clip(0, 0, kWidth, kHeight);
    useScreenTransform();
}

void Screen::useScreenTransform() {
    ALLEGRO_TRANSFORM identity;
    al_identity_transform(&identity);
    use(identity);
}

void Screen::use(const ALLEGRO_TRANSFORM& local) {
    ALLEGRO_TRANSFORM t = local;
    ALLEGRO_TRANSFORM canvas;
    al_identity_transform(&canvas);
    al_scale_transform(&canvas, scale_, scale_);
    al_translate_transform(&canvas, offsetX_, offsetY_);
    al_compose_transform(&t, &canvas);
    al_use_transform(&t);
}

void Screen::clip(float x, float y, float w, float h) {
    const int left = static_cast<int>(std::floor(offsetX_ + x * scale_));
    const int top = static_cast<int>(std::floor(offsetY_ + y * scale_));
    const int right = static_cast<int>(std::ceil(offsetX_ + (x + w) * scale_));
    const int bottom = static_cast<int>(std::ceil(offsetY_ + (y + h) * scale_));
    al_set_clipping_rectangle(left, top, right - left, bottom - top);
}
