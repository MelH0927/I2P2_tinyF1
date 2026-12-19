#include "audio/MusicPlayer.h"

#include <allegro5/allegro.h>

#include <algorithm>

namespace {

constexpr const char* kFolder = "data/music/";
constexpr const char* kExtensions[] = {".opus", ".ogg", ".flac", ".wav"};
constexpr float kMusicGain = 0.55f;   // under the radio voice (which plays at 1.0)
constexpr float kDuckedGain = 0.3f;   // share of the music volume left while the radio talks
constexpr float kFadeInTime = 0.6f;   // seconds
constexpr float kFadeOutTime = 1.2f;
constexpr float kDuckSpeed = 3.0f;    // per second, towards the ducked / full level

}  // namespace

MusicPlayer::~MusicPlayer() { shutdown(); }

void MusicPlayer::init(bool muted) {
    ready_ = al_is_audio_installed();
    muted_ = muted;
}

void MusicPlayer::shutdown() {
    dropFading();
    if (stream_ != nullptr) {
        al_destroy_audio_stream(stream_);
        stream_ = nullptr;
    }
    name_.clear();
}

ALLEGRO_AUDIO_STREAM* MusicPlayer::open(const std::string& name) {
    for (const char* ext : kExtensions) {
        const std::string path = kFolder + name + ext;
        if (!al_filename_exists(path.c_str())) continue;
        ALLEGRO_AUDIO_STREAM* s = al_load_audio_stream(path.c_str(), 4, 2048);
        if (s != nullptr) return s;
    }
    return nullptr;
}

void MusicPlayer::play(const std::string& name, bool loop) {
    if (!ready_ || muted_ || name == name_) return;
    stop();
    stream_ = open(name);
    if (stream_ == nullptr) return;  // no file: no music
    name_ = name;
    fadeIn_ = 0.0f;
    al_set_audio_stream_playmode(stream_, loop ? ALLEGRO_PLAYMODE_LOOP : ALLEGRO_PLAYMODE_ONCE);
    al_set_audio_stream_gain(stream_, 0.0f);
    al_attach_audio_stream_to_mixer(stream_, al_get_default_mixer());
}

void MusicPlayer::stop() {
    if (stream_ == nullptr) return;
    dropFading();  // a third song in a row: the oldest one just ends
    fading_ = stream_;
    fadeOut_ = fadeIn_;  // fade out from wherever the fade-in had got to
    stream_ = nullptr;
    name_.clear();
}

void MusicPlayer::update(double dt, bool radioTalking) {
    const float step = static_cast<float>(dt);
    const float duckTarget = radioTalking ? kDuckedGain : 1.0f;
    duck_ += std::clamp(duckTarget - duck_, -kDuckSpeed * step, kDuckSpeed * step);

    if (stream_ != nullptr) {
        fadeIn_ = std::min(1.0f, fadeIn_ + step / kFadeInTime);
        al_set_audio_stream_gain(stream_, kMusicGain * volume_ * fadeIn_ * duck_);
        if (!al_get_audio_stream_playing(stream_)) {  // a song played once has ended
            al_destroy_audio_stream(stream_);
            stream_ = nullptr;
            name_.clear();
        }
    }
    if (fading_ != nullptr) {
        fadeOut_ -= step / kFadeOutTime;
        if (fadeOut_ <= 0.0f) dropFading();
        else al_set_audio_stream_gain(fading_, kMusicGain * volume_ * fadeOut_ * duck_);
    }
}

void MusicPlayer::dropFading() {
    if (fading_ != nullptr) {
        al_destroy_audio_stream(fading_);
        fading_ = nullptr;
    }
}
