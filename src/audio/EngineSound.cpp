#include "audio/EngineSound.h"

#include <allegro5/allegro.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr double kTwoPi = 6.283185307179586;

// Gearbox: speed (km/h) at 12,000 rpm in each of the 8 gears.
constexpr double kGearTop[] = {100.0, 136.0, 171.0, 206.0, 241.0, 277.0, 315.0, 360.0};
constexpr int kGears = 8;
constexpr double kMaxRpm = 12000.0;
constexpr double kPitch = 0.82;                 // the engine note, lower than a real V6 (taste: about 3 semitones)
constexpr double kIdleRpm = 4000.0;
constexpr double kUpshiftRpm = 11600.0;
constexpr double kDownshiftBraking = 11300.0;  // braking: shift down while the lower gear stays under this
constexpr double kLugRpm = 7200.0;              // on the throttle or coasting: too slow for this gear
constexpr double kLaunchClutchRpm = 9500.0;     // first gear off the line: the clutch slips
constexpr double kDownshiftGap = 0.14;          // seconds between downshifts (each one a blip)
constexpr double kShiftCut = 0.035;             // seconds of ignition cut at an upshift
constexpr double kBlipTime = 0.07;              // seconds of throttle blip at a downshift

// Mix
constexpr int kFragments = 8;          // 8 x 512 samples: about 0.09 s of sound queued
constexpr int kFragmentFrames = 512;
constexpr float kEngineGain = 0.3f;    // under the radio voice (which plays at 1.0)
constexpr float kDuckedGain = 0.55f;   // share left while the radio talks
constexpr float kMasterSpeed = 4.0f;   // per second, towards the master target

double smoothing(double seconds, int rate) { return 1.0 - std::exp(-1.0 / (seconds * rate)); }

}  // namespace

// ---------------------------------------------------------------- EngineVoice

double EngineVoice::gearRpm(int gear, double kmh) const { return kMaxRpm * kmh / kGearTop[gear - 1]; }

float EngineVoice::whiteNoise() {
    noise_ ^= noise_ << 13;  // xorshift: its own generator, so sound never changes the race
    noise_ ^= noise_ >> 17;
    noise_ ^= noise_ << 5;
    return static_cast<float>(noise_ & 0xFFFFFF) / 8388608.0f - 1.0f;
}

void EngineVoice::reset(const EngineState& state) {
    state_ = state;
    state_.gain = 0.0;
    gear_ = 1;
    while (gear_ < kGears && gearRpm(gear_, state.speedKmh) > kUpshiftRpm) ++gear_;
    rpmTarget_ = rpm_ = std::max(kIdleRpm, gearRpm(gear_, state.speedKmh));
    throttle_ = state.throttle;
    gain_ = 0.0;
    pan_ = state.pan;
    doppler_ = state.doppler;
    speed_ = state.speedKmh;
}

void EngineVoice::setState(const EngineState& state, double dt) {
    state_ = state;
    const double v = state.speedKmh;
    shiftWait_ = std::max(0.0, shiftWait_ - dt);

    if (state.launchRpm > 0.0) {
        // On the grid: the driver holds the revs, wavering a little.
        launchWobble_ += dt;
        gear_ = 1;
        rpmTarget_ = state.launchRpm * (1.0 + 0.025 * std::sin(launchWobble_ * 7.0) + 0.015 * std::sin(launchWobble_ * 2.3));
        return;
    }

    if (state.braking) {
        // Down through the gears one at a time, each with a blip of throttle.
        if (shiftWait_ <= 0.0 && gear_ > 1 && gearRpm(gear_ - 1, v) < kDownshiftBraking) {
            --gear_;
            shiftWait_ = kDownshiftGap;
            blipLeft_ = kBlipTime;
        }
    } else {
        while (gear_ < kGears && gearRpm(gear_, v) > kUpshiftRpm) {
            ++gear_;
            if (state.throttle > 0.5) cutLeft_ = kShiftCut;
        }
        while (gear_ > 1 && gearRpm(gear_, v) < kLugRpm) --gear_;
    }
    double rpm = gearRpm(gear_, v);
    if (gear_ == 1 && state.throttle > 0.5) rpm = std::max(rpm, kLaunchClutchRpm);
    if (v < 1.0 && state.throttle <= 0.5) rpm = kIdleRpm;
    rpmTarget_ = std::clamp(rpm, kIdleRpm, kMaxRpm + 200.0);
}

void EngineVoice::render(float* out, int frames, int rate) {
    const double dt = 1.0 / rate;
    const double aRpm = smoothing(0.035, rate);
    const double aThrottle = smoothing(0.05, rate);
    const double aGain = smoothing(0.08, rate);
    const double aSlow = smoothing(0.15, rate);

    const double gainTarget = state_.running ? state_.gain : 0.0;
    if (gainTarget <= 0.0 && gain_ < 1e-4) {  // silent and staying silent
        gain_ = 0.0;
        return;
    }

    for (int i = 0; i < frames; ++i) {
        const double throttleTarget = blipLeft_ > 0.0 ? 0.75 : state_.throttle;
        rpm_ += (rpmTarget_ - rpm_) * aRpm;
        throttle_ += (throttleTarget - throttle_) * aThrottle;
        gain_ += (gainTarget - gain_) * aGain;
        pan_ += (state_.pan - pan_) * aSlow;
        doppler_ += (state_.doppler - doppler_) * aSlow;
        speed_ += (state_.speedKmh - speed_) * aSlow;
        cutLeft_ -= dt;
        blipLeft_ -= dt;

        // The firing note: a V6 fires 3 times per turn of the crank (then kPitch lowers it).
        const double freq = rpm_ / 60.0 * 3.0 * kPitch * character_ * doppler_;
        phase_ += freq * dt;
        phase_ -= std::floor(phase_);
        halfPhase_ += 0.5 * freq * dt;
        halfPhase_ -= std::floor(halfPhase_);

        const double t = throttle_;
        const double b = 0.3 + 0.7 * t;  // brightness: more harmonics on full throttle
        const double p = kTwoPi * phase_;
        double tone = std::sin(p) + 0.55 * b * std::sin(2 * p) + 0.4 * b * std::sin(3 * p) +
                      0.28 * b * b * std::sin(4 * p) + 0.2 * b * b * std::sin(5 * p) +
                      0.14 * b * b * b * std::sin(6 * p) + 0.45 * std::sin(kTwoPi * halfPhase_);
        tone *= 0.3;

        // Combustion noise, in a pulse at every firing.
        noiseLow_ += (whiteNoise() - noiseLow_) * 0.35f;
        double pulse = 0.5 + 0.5 * std::cos(p);
        pulse = pulse * pulse * pulse;
        pulse *= pulse;
        const double bark = noiseLow_ * pulse * (0.5 + 1.2 * t);

        double level = 0.3 + 0.7 * t;
        if (cutLeft_ > 0.0) level *= 0.3;  // upshift: the ignition cut, then the lower note
        double x = (tone + bark) * level;

        // Pops and crackles on the overrun.
        if (t < 0.3 && rpm_ > 6500.0 && popLeft_ <= 0.0 && (whiteNoise() * 0.5f + 0.5f) < 9.0 * dt) {
            popLeft_ = 0.006 + 0.006 * (whiteNoise() * 0.5 + 0.5);
            popLevel_ = 0.25f + 0.35f * (whiteNoise() * 0.5f + 0.5f);
        }
        if (popLeft_ > 0.0) {
            x += popLevel_ * whiteNoise() * std::min(1.0, popLeft_ / 0.004);
            popLeft_ -= dt;
        }

        // Exhaust: soft clipping, darker off the throttle, no DC.
        x = std::tanh(1.8 * x);
        const double cutoff = 1400.0 + 4200.0 * t;
        tone_ += static_cast<float>((x - tone_) * (1.0 - std::exp(-kTwoPi * cutoff * dt)));
        const float y = tone_ - dcIn_ + 0.995f * dcOut_;
        dcIn_ = tone_;
        dcOut_ = y;

        // Turbo whistle and the electric motor (MGU-K) whine, which rises with road speed.
        turboPhase_ += (2600.0 + 0.2 * rpm_) * doppler_ * dt;
        turboPhase_ -= std::floor(turboPhase_);
        motorPhase_ += (150.0 + 6.5 * speed_) * doppler_ * dt;
        motorPhase_ -= std::floor(motorPhase_);
        const double turbo = 0.025 * t * (rpm_ / kMaxRpm) * std::sin(kTwoPi * turboPhase_);
        const double motorLevel = std::min(1.0, speed_ / 80.0) * (state_.braking ? 0.05 : 0.03);
        const double motor = motorLevel * std::sin(kTwoPi * motorPhase_);

        double sample = 0.85 * y + turbo + motor;
        if (wind_) {
            windLow_ += (whiteNoise() - windLow_) * 0.06f;
            const double s = speed_ / 330.0;
            sample += 0.35 * s * s * windLow_;
        }
        sample *= gain_;

        // Equal-power pan: the same loudness in the middle as on one side.
        const double angle = (pan_ + 1.0) * 0.25 * 3.141592653589793;
        out[2 * i] += static_cast<float>(sample * std::cos(angle) * 1.41421356);
        out[2 * i + 1] += static_cast<float>(sample * std::sin(angle) * 1.41421356);
    }
}

// ---------------------------------------------------------------- EngineSound

EngineSound::~EngineSound() { shutdown(); }

void EngineSound::init(bool silent, const std::string& recordPath) {
    silent_ = silent;
    recordPath_ = recordPath;
    you_.setWind(true);
    if (!al_is_audio_installed() || al_get_default_mixer() == nullptr) return;
    stream_ = al_create_audio_stream(kFragments, kFragmentFrames, kRate, ALLEGRO_AUDIO_DEPTH_FLOAT32,
                                     ALLEGRO_CHANNEL_CONF_2);
    if (stream_ == nullptr) return;
    al_set_audio_stream_gain(stream_, silent ? 0.0f : 1.0f);
    if (!al_attach_audio_stream_to_mixer(stream_, al_get_default_mixer())) {
        al_destroy_audio_stream(stream_);
        stream_ = nullptr;
    }
}

void EngineSound::shutdown() {
    if (stream_ != nullptr) {
        al_drain_audio_stream(stream_);  // no click: let the queued sound (0.1 s) play out
        al_destroy_audio_stream(stream_);
        stream_ = nullptr;
    }
    if (!recordPath_.empty() && !recording_.empty()) writeRecording();
    recording_.clear();
}

void EngineSound::update(double dt, const EngineState& you, const std::vector<EngineState>& others,
                         const std::vector<int>& carIds, bool muted, bool radioTalking) {
    masterTarget_ = muted ? 0.0f : kEngineGain * volume_ * (radioTalking ? kDuckedGain : 1.0f);
    you_.setState(you, dt);

    // Each voice follows one car. A car that is no longer close fades out;
    // only then does its voice take a new car (so the note never jumps).
    const size_t count = std::min(others.size(), carIds.size());
    std::vector<bool> taken(count, false);
    for (int slot = 0; slot < kOthers; ++slot) {
        if (otherCar_[slot] < 0) continue;
        size_t found = count;
        for (size_t i = 0; i < count; ++i) {
            if (carIds[i] == otherCar_[slot]) found = i;
        }
        if (found < count) {
            taken[found] = true;
            lastOther_[slot] = others[found];
            others_[slot].setState(others[found], dt);
        } else {
            lastOther_[slot].gain = 0.0;
            others_[slot].setState(lastOther_[slot], dt);
            if (others_[slot].gain() < 1e-3) otherCar_[slot] = -1;
        }
    }
    for (int slot = 0; slot < kOthers; ++slot) {
        if (otherCar_[slot] >= 0) continue;
        for (size_t i = 0; i < count; ++i) {
            if (taken[i] || others[i].gain <= 0.0) continue;
            taken[i] = true;
            otherCar_[slot] = carIds[i];
            lastOther_[slot] = others[i];
            others_[slot].reset(others[i]);
            others_[slot].setState(others[i], dt);
            break;
        }
    }

    if (stream_ == nullptr) return;
    while (void* buffer = al_get_audio_stream_fragment(stream_)) {
        fill(static_cast<float*>(buffer), kFragmentFrames);
        al_set_audio_stream_fragment(stream_, buffer);
    }
}

void EngineSound::fill(float* out, int frames) {
    std::fill(out, out + 2 * frames, 0.0f);
    you_.render(out, frames, kRate);
    for (EngineVoice& voice : others_) voice.render(out, frames, kRate);

    const float step = kMasterSpeed / kRate;
    for (int i = 0; i < frames; ++i) {
        master_ += std::clamp(masterTarget_ - master_, -step, step);
        for (int c = 0; c < 2; ++c) {
            float& s = out[2 * i + c];
            s = std::clamp(s * master_, -1.0f, 1.0f);
        }
    }
    if (!recordPath_.empty()) recording_.insert(recording_.end(), out, out + 2 * frames);
}

// Developer option --engine-wav: 16-bit stereo WAV of everything the engines played.
void EngineSound::writeRecording() const {
    std::FILE* f = std::fopen(recordPath_.c_str(), "wb");
    if (f == nullptr) return;
    auto u32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = static_cast<uint32_t>(recording_.size() * 2);
    std::fwrite("RIFF", 1, 4, f);
    u32(36 + bytes);
    std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16);
    u16(1);
    u16(2);
    u32(kRate);
    u32(kRate * 4);
    u16(4);
    u16(16);
    std::fwrite("data", 1, 4, f);
    u32(bytes);
    for (float s : recording_) {
        const int16_t v = static_cast<int16_t>(std::lround(std::clamp(s, -1.0f, 1.0f) * 32767.0f));
        std::fwrite(&v, 2, 1, f);
    }
    std::fclose(f);
}
