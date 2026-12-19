#pragma once

#include <allegro5/allegro_audio.h>

#include <cstdint>
#include <string>
#include <vector>

// What one engine is doing this frame (filled in by EngineSound from a Car).
struct EngineState {
    double speedKmh = 0.0;
    double throttle = 0.0;     // 0 = off (braking, coasting) .. 1 = flat out
    bool braking = false;      // downshifting with blips, pops on the overrun
    bool running = true;       // false: the engine is off (retired car)
    double launchRpm = 0.0;    // > 0: revving on the grid at this rpm (start lights)
    double gain = 1.0;         // loudness (distance)
    double pan = 0.0;          // -1 left .. +1 right
    double doppler = 1.0;      // pitch factor from the car moving towards / away from you
};

// One synthesized V6 turbo hybrid engine. Nothing is recorded: every sample is computed.
//   - rpm from the speed and an 8-speed gearbox (upshift near 11,600 rpm, the pitch drops)
//   - the firing note (3 pulses per turn of a V6) and its harmonics, brighter on full throttle
//   - combustion noise in pulses, pops and crackles on the overrun
//   - turbo whistle and the electric whine of the MGU-K (the 2026 hybrid "zoom")
class EngineVoice {
public:
    explicit EngineVoice(unsigned seed = 1) : noise_(seed | 1u) {}

    void setCharacter(double pitch) { character_ = pitch; }  // power unit maker: slightly different note
    void setWind(bool wind) { wind_ = wind; }                // your own car: wind noise at speed
    // A new frame: pick the gear and rpm. dt: seconds since the last call.
    void setState(const EngineState& state, double dt);
    // A new car in this voice: jump straight to its rpm (no sweep), starting silent.
    void reset(const EngineState& state);
    // Adds `frames` stereo samples (interleaved L R) to `out`.
    void render(float* out, int frames, int rate);

    double rpm() const { return rpmTarget_; }
    int gear() const { return gear_; }
    double gain() const { return gain_; }

private:
    double gearRpm(int gear, double kmh) const;
    float whiteNoise();

    // targets, set once a frame
    EngineState state_;
    int gear_ = 1;
    double rpmTarget_ = 4000.0;
    double character_ = 1.0;
    bool wind_ = false;
    double launchWobble_ = 0.0;

    // smoothed per sample
    double rpm_ = 4000.0;
    double throttle_ = 0.0;
    double gain_ = 0.0;
    double pan_ = 0.0;
    double doppler_ = 1.0;
    double speed_ = 0.0;

    // oscillators and filters
    double phase_ = 0.0, halfPhase_ = 0.0, turboPhase_ = 0.0, motorPhase_ = 0.0;
    float noiseLow_ = 0.0f, windLow_ = 0.0f, tone_ = 0.0f, dcIn_ = 0.0f, dcOut_ = 0.0f;
    double cutLeft_ = 0.0;      // seconds of ignition cut left (an upshift)
    double blipLeft_ = 0.0;     // seconds of throttle blip left (a downshift)
    double shiftWait_ = 0.0;    // seconds until the next downshift
    double popLeft_ = 0.0;      // seconds left of an overrun pop
    float popLevel_ = 0.0f;
    uint32_t noise_;
};

// The engines you hear in a race: your own car, plus the closest few cars around you.
// Fills an Allegro audio stream from the main loop (call update every frame).
class EngineSound {
public:
    static constexpr int kRate = 44100;
    static constexpr int kOthers = 3;   // other cars heard at once

    EngineSound() = default;
    ~EngineSound();

    EngineSound(const EngineSound&) = delete;
    EngineSound& operator=(const EngineSound&) = delete;

    // silent: everything runs at zero volume (screenshot runs).
    // recordPath: developer option, also write everything to this WAV file at the end.
    void init(bool silent, const std::string& recordPath);
    void shutdown();

    // You: your own engine. others[i] with others[i].gain == 0 is not heard.
    // carIds: which car each `others` entry is, so a voice keeps following the same car.
    void update(double dt, const EngineState& you, const std::vector<EngineState>& others,
                const std::vector<int>& carIds, bool muted, bool radioTalking);
    // The sound-effects level from the Settings menu: 1 = normal, 0 = silent.
    void setVolume(float volume) { volume_ = volume; }

private:
    void fill(float* out, int frames);
    void writeRecording() const;

    ALLEGRO_AUDIO_STREAM* stream_ = nullptr;
    bool silent_ = false;
    float master_ = 0.0f;       // smoothed: mute, radio ducking

    float masterTarget_ = 0.0f;
    float volume_ = 1.0f;       // Settings
    EngineVoice you_{7};
    EngineVoice others_[kOthers] = {EngineVoice{11}, EngineVoice{23}, EngineVoice{37}};
    int otherCar_[kOthers] = {-1, -1, -1};   // car id each voice follows (-1: free)
    EngineState lastOther_[kOthers];

    std::string recordPath_;
    std::vector<float> recording_;
};
