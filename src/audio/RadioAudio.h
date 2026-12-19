#pragma once

#include <allegro5/allegro.h>
#include <allegro5/allegro_audio.h>

#include <atomic>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// The sound of the team radio:
//   - a two-tone beep the moment a message pops up (so it is noticed mid-race)
//   - then the message read out loud, filtered to sound like a radio
//
// The voice comes from the computer's text-to-speech (macOS `say`). It is made on a
// worker thread, so the race never waits for it. When the game starts, the worker tries
// `say` once: if it works the messages are read out, if not (another system, no `say`)
// the radio falls back to the beep alone for the whole session.
// data/sounds/radio_beep.wav (or .ogg) replaces the built-in beep.
class RadioAudio {
public:
    static constexpr int kRate = 22050;  // samples per second (mono, 16 bit)

    RadioAudio() = default;
    ~RadioAudio();

    RadioAudio(const RadioAudio&) = delete;
    RadioAudio& operator=(const RadioAudio&) = delete;

    // Starts Allegro audio and the voice thread. false: no sound (the game still runs).
    // silent: everything runs (beeps, voices) but at zero volume - for screenshot runs.
    // voice = false: never try text-to-speech (beep only), to check the fallback.
    bool init(bool muted, bool silent = false, bool voice = true);
    void shutdown();

    // Driver codes to names, so "LEC is through" is read as "Leclerc is through".
    void setNames(const std::map<std::string, std::string>& codeToSurname);

    // A message has appeared on the radio card.
    void message(const std::string& text, bool driverSpeaking);
    void update(double dt);   // starts the next voice line when the previous one is done
    void clear();             // new race: forget anything not yet said

    // The radio is busy: a beep, a voice line, or a line still being prepared.
    bool talking();

    void setMuted(bool muted);
    bool muted() const { return muted_; }
    // The sound-effects level from the Settings menu: 1 = normal, 0 = silent.
    // Used from the next beep or voice line on.
    void setVolume(float volume) { volume_ = volume; }
    void testBeep();  // the beep alone, at the current level (while the player changes it)
    bool ready() const { return ready_; }
    // Text-to-speech: not checked yet, works, or not available (beep only).
    enum class Voice { Checking, On, Off };
    Voice voice() const { return voice_state_.load(); }
    int beepsPlayed() const { return beeps_; }
    int linesPlayed() const { return linesPlayed_; }

    // Developer check: write the radio voice for `text` to a WAV file (no window, no playback).
    // voice: a macOS voice name to try out (empty = the engineer's voice).
    static bool renderToFile(const std::string& text, const std::string& voice, const std::string& path);

private:
    struct Job {
        int id;
        std::string text;
        bool driver;
    };
    struct Line {
        int id;
        bool done = false;            // the worker has finished (pcm may be empty: failed)
        double age = 0.0;             // seconds since the message appeared
        std::vector<int16_t> pcm;
    };

    static std::string speechText(const std::string& text, const std::map<std::string, std::string>& names);
    static bool synthesize(const std::string& text, bool driver, int id, std::vector<int16_t>& out,
                           const std::string& voiceOverride = "");
    static void radioFilter(std::vector<int16_t>& pcm, unsigned seed);
    void worker();
    void stopVoice();

    std::atomic<Voice> voice_state_{Voice::Checking};
    bool ready_ = false;
    bool muted_ = false;
    float volume_ = 1.0f;
    int beeps_ = 0, linesPlayed_ = 0;

    ALLEGRO_SAMPLE* beep_ = nullptr;
    std::vector<int16_t> beepPcm_;
    double sinceBeep_ = 10.0;
    float beepGain_ = 0.55f;         // the built-in beep is loud; a file keeps its own level
    double beepGap_ = 0.35;          // the voice starts this long after the beep (its length)

    // The voice line playing now
    ALLEGRO_SAMPLE* voice_ = nullptr;
    ALLEGRO_SAMPLE_ID voiceId_{};
    std::vector<int16_t> voicePcm_;
    double voiceLeft_ = 0.0;

    // Worker thread
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    std::deque<Job> jobs_;           // waiting for text-to-speech
    std::deque<Line> lines_;         // in the order they should be heard
    std::map<std::string, std::string> names_;
    int nextId_ = 1;
};
