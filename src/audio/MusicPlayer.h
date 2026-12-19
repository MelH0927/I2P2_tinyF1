#pragma once

#include <allegro5/allegro_audio.h>

#include <string>

// Background music, streamed from data/music/<name>.opus (or .ogg / .flac / .wav).
// Changing the song crossfades; the music is turned down while the team radio talks.
// A missing file only means silence.
class MusicPlayer {
public:
    MusicPlayer() = default;
    ~MusicPlayer();

    MusicPlayer(const MusicPlayer&) = delete;
    MusicPlayer& operator=(const MusicPlayer&) = delete;

    // Call after the audio system is up (RadioAudio::init installs it).
    void init(bool muted);
    void shutdown();

    // Starts this song (fading out the one before). The song already playing keeps going.
    void play(const std::string& name, bool loop);
    void stop();  // fades out

    // radioTalking: duck the music under the voice.
    void update(double dt, bool radioTalking);

    // The music level from the Settings menu: 1 = normal, 0 = silent.
    void setVolume(float volume) { volume_ = volume; }

    const std::string& current() const { return name_; }

private:
    static ALLEGRO_AUDIO_STREAM* open(const std::string& name);
    void dropFading();

    bool ready_ = false;
    bool muted_ = false;

    ALLEGRO_AUDIO_STREAM* stream_ = nullptr;   // the song playing now
    std::string name_;
    float fadeIn_ = 1.0f;                       // 0..1
    ALLEGRO_AUDIO_STREAM* fading_ = nullptr;   // the song before, fading out
    float fadeOut_ = 0.0f;                      // 1..0
    float duck_ = 1.0f;                         // 1 = full volume, lower while the radio talks
    float volume_ = 1.0f;                       // Settings
};
