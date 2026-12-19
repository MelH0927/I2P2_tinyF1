#include "audio/RadioAudio.h"

#include <allegro5/allegro_acodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <regex>

#if !defined(_WIN32)
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace {

constexpr double kPi = 3.14159265358979323846;

// Voices (macOS). If one is missing, the system default voice is used.
const char* kEngineerVoice = "Moira";                // race engineer (Irish English)
const char* kDriverVoice = "Daniel";                 // our driver (British English)
const char* kEngineerRate = "185";                   // words per minute
const char* kDriverRate = "200";                     // the driver talks a bit faster

constexpr float kVoiceGain = 1.0f;
constexpr int kSayTimeoutMs = 6000;   // text-to-speech that takes longer than this is stopped
constexpr size_t kMaxWaiting = 3;      // lines waiting to be read; older ones are dropped
constexpr double kStale = 6.0;         // a line not started this long after it appeared is skipped

// ----- WAV files -----

uint32_t readLe(const std::vector<char>& b, size_t at, int bytes) {
    uint32_t v = 0;
    for (int i = bytes - 1; i >= 0; --i) v = (v << 8) | static_cast<unsigned char>(b[at + i]);
    return v;
}

// 16-bit mono PCM at RadioAudio::kRate only (that is what we ask `say` for).
bool readWav(const std::string& path, std::vector<int16_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const std::vector<char> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (b.size() < 12 || std::string(b.data(), 4) != "RIFF" || std::string(b.data() + 8, 4) != "WAVE") return false;
    bool formatOk = false;
    for (size_t at = 12; at + 8 <= b.size();) {
        const std::string id(b.data() + at, 4);
        const size_t size = readLe(b, at + 4, 4);
        const size_t body = at + 8;
        if (body + size > b.size()) break;
        if (id == "fmt ") {
            const uint32_t format = readLe(b, body, 2), channels = readLe(b, body + 2, 2);
            const uint32_t rate = readLe(b, body + 4, 4), bits = readLe(b, body + 14, 2);
            formatOk = format == 1 && channels == 1 && rate == RadioAudio::kRate && bits == 16;
        } else if (id == "data" && formatOk) {
            out.resize(size / 2);
            for (size_t i = 0; i < out.size(); ++i) out[i] = static_cast<int16_t>(readLe(b, body + 2 * i, 2));
            return !out.empty();
        }
        at = body + size + (size & 1);
    }
    return false;
}

void put(std::ofstream& f, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) f.put(static_cast<char>((v >> (8 * i)) & 0xff));
}

bool writeWav(const std::string& path, const std::vector<int16_t>& pcm) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    const uint32_t data = static_cast<uint32_t>(pcm.size() * 2);
    f.write("RIFF", 4);
    put(f, 36 + data, 4);
    f.write("WAVEfmt ", 8);
    put(f, 16, 4);
    put(f, 1, 2);
    put(f, 1, 2);
    put(f, RadioAudio::kRate, 4);
    put(f, RadioAudio::kRate * 2, 4);
    put(f, 2, 2);
    put(f, 16, 2);
    f.write("data", 4);
    put(f, data, 4);
    for (int16_t s : pcm) put(f, static_cast<uint16_t>(s), 2);
    return static_cast<bool>(f);
}

// ----- Text-to-speech -----

// Runs `say` (no shell: the text is passed as one argument). true if it exited cleanly.
bool runSay(const std::string& text, const char* voice, const char* rate, const std::string& path) {
#if defined(_WIN32)
    (void)text, (void)voice, (void)rate, (void)path;
    return false;
#else
    std::vector<std::string> args = {"say"};
    if (voice != nullptr) args.insert(args.end(), {"-v", voice});
    args.insert(args.end(), {"-r", rate, "--file-format=WAVE", "--data-format=LEI16@" + std::to_string(RadioAudio::kRate),
                             "-o", path, text});
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    pid_t pid = 0;
    const int err = posix_spawnp(&pid, "say", &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (err != 0) return false;
    // macOS speech now and then hangs: give up after a few seconds, so the radio (and quitting
    // the game) never waits on it.
    int status = 0;
    for (int waited = 0;; waited += 20) {
        const pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) break;
        if (done < 0) return false;
        if (waited >= kSayTimeoutMs) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            return false;
        }
        usleep(20 * 1000);
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

// ----- Sounds made in code -----

// The radio beep: two short rising tones, a bit "digital" (odd harmonics).
std::vector<int16_t> makeBeep() {
    const double tones[][3] = {{0.000, 0.075, 990.0}, {0.105, 0.110, 1320.0}};  // start, length, Hz
    const double total = 0.24;
    std::vector<int16_t> pcm(static_cast<size_t>(total * RadioAudio::kRate), 0);
    for (const auto& t : tones) {
        const size_t from = static_cast<size_t>(t[0] * RadioAudio::kRate);
        const size_t n = static_cast<size_t>(t[1] * RadioAudio::kRate);
        for (size_t i = 0; i < n && from + i < pcm.size(); ++i) {
            const double time = static_cast<double>(i) / RadioAudio::kRate;
            const double env = std::min({1.0, time / 0.004, (t[1] - time) / 0.006});
            const double w = 2.0 * kPi * t[2] * time;
            const double v = (std::sin(w) + 0.30 * std::sin(3.0 * w) + 0.12 * std::sin(5.0 * w)) / 1.42;
            pcm[from + i] = static_cast<int16_t>(std::clamp(v * env * 0.8, -1.0, 1.0) * 32767.0);
        }
    }
    return pcm;
}

}  // namespace

// ---------------------------------------------------------------------------------------------

RadioAudio::~RadioAudio() {
    shutdown();
}

bool RadioAudio::init(bool muted, bool silent, bool voice) {
    muted_ = muted;
    voice_state_ = voice ? Voice::Checking : Voice::Off;
    if (!al_install_audio() || !al_init_acodec_addon() || !al_reserve_samples(6)) {
        std::fprintf(stderr, "no audio device: the radio stays silent\n");
        return false;
    }
    if (silent) al_set_mixer_gain(al_get_default_mixer(), 0.0f);
    for (const char* path : {"data/sounds/radio_beep.wav", "data/sounds/radio_beep.ogg"}) {
        if (al_filename_exists(path)) beep_ = al_load_sample(path);
        if (beep_ != nullptr) {
            beepGain_ = 1.0f;
            break;
        }
    }
    if (beep_ == nullptr) {
        beepPcm_ = makeBeep();
        radioFilter(beepPcm_, 7);
        beep_ = al_create_sample(beepPcm_.data(), static_cast<unsigned>(beepPcm_.size()), kRate,
                                 ALLEGRO_AUDIO_DEPTH_INT16, ALLEGRO_CHANNEL_CONF_1, false);
    }
    if (beep_ != nullptr) {
        // Wait for the whole beep (a file may be longer than the built-in one) before talking.
        beepGap_ = std::min(1.5, static_cast<double>(al_get_sample_length(beep_)) / al_get_sample_frequency(beep_) + 0.05);
    }
    thread_ = std::thread(&RadioAudio::worker, this);
    ready_ = true;
    return true;
}

void RadioAudio::shutdown() {
    if (thread_.joinable()) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        wake_.notify_all();
        thread_.join();
    }
    stopVoice();
    if (beep_ != nullptr) {
        al_destroy_sample(beep_);
        beep_ = nullptr;
    }
    ready_ = false;
}

void RadioAudio::setNames(const std::map<std::string, std::string>& codeToSurname) {
    names_ = codeToSurname;
}

void RadioAudio::message(const std::string& text, bool driverSpeaking) {
    if (!ready_ || muted_) return;
    if (beep_ != nullptr && sinceBeep_ > beepGap_) {
        al_play_sample(beep_, beepGain_ * volume_, 0.0f, 1.0f, ALLEGRO_PLAYMODE_ONCE, nullptr);
        sinceBeep_ = 0.0;
        ++beeps_;
    }
    if (voice_state_ == Voice::Off) return;  // no text-to-speech: the beep is all
    std::lock_guard<std::mutex> lock(mutex_);
    // A long backlog is old news: drop the oldest lines nobody has heard yet.
    while (lines_.size() >= kMaxWaiting) {
        const int dropped = lines_.front().id;
        lines_.pop_front();
        jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(), [dropped](const Job& j) { return j.id == dropped; }),
                    jobs_.end());
    }
    const int id = nextId_++;
    jobs_.push_back({id, speechText(text, names_), driverSpeaking});
    lines_.push_back(Line{id, false, 0.0, {}});
    wake_.notify_one();
}

void RadioAudio::update(double dt) {
    if (!ready_) return;
    sinceBeep_ += dt;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (Line& line : lines_) line.age += dt;
    }
    if (voiceLeft_ > 0.0) {
        voiceLeft_ -= dt;
        if (voiceLeft_ <= 0.0) stopVoice();
        return;
    }
    if (sinceBeep_ < beepGap_) return;  // let the beep finish first

    std::vector<int16_t> pcm;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // Skip lines that failed, and lines that are old news by now.
        while (!lines_.empty() && ((lines_.front().done && lines_.front().pcm.empty()) || lines_.front().age > kStale)) {
            const int dropped = lines_.front().id;
            lines_.pop_front();
            jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(), [dropped](const Job& j) { return j.id == dropped; }),
                        jobs_.end());
        }
        if (lines_.empty() || !lines_.front().done) return;
        pcm = std::move(lines_.front().pcm);
        lines_.pop_front();
    }
    voicePcm_ = std::move(pcm);
    voice_ = al_create_sample(voicePcm_.data(), static_cast<unsigned>(voicePcm_.size()), kRate,
                              ALLEGRO_AUDIO_DEPTH_INT16, ALLEGRO_CHANNEL_CONF_1, false);
    if (voice_ == nullptr) return;
    if (!al_play_sample(voice_, kVoiceGain * volume_, 0.0f, 1.0f, ALLEGRO_PLAYMODE_ONCE, &voiceId_)) {
        stopVoice();
        return;
    }
    voiceLeft_ = static_cast<double>(voicePcm_.size()) / kRate + 0.15;
    ++linesPlayed_;
}

bool RadioAudio::talking() {
    if (!ready_ || muted_) return false;
    if (sinceBeep_ < beepGap_ || voiceLeft_ > 0.0) return true;
    std::lock_guard<std::mutex> lock(mutex_);
    return !lines_.empty();
}

void RadioAudio::clear() {
    stopVoice();
    std::lock_guard<std::mutex> lock(mutex_);
    jobs_.clear();
    lines_.clear();
}

void RadioAudio::testBeep() {
    if (!ready_ || muted_ || beep_ == nullptr) return;
    al_play_sample(beep_, beepGain_ * volume_, 0.0f, 1.0f, ALLEGRO_PLAYMODE_ONCE, nullptr);
}

void RadioAudio::setMuted(bool muted) {
    muted_ = muted;
    if (muted) clear();
}

void RadioAudio::stopVoice() {
    if (voice_ != nullptr) {
        al_stop_sample(&voiceId_);
        al_destroy_sample(voice_);
        voice_ = nullptr;
    }
    voiceLeft_ = 0.0;
}

void RadioAudio::worker() {
    // Try text-to-speech once. Works: the messages are read out. Fails: beep only.
    if (voice_state_ == Voice::Checking) {
        std::vector<int16_t> probe;
        const bool works = synthesize("Radio check", false, -1, probe);
        voice_state_ = works ? Voice::On : Voice::Off;
        std::fprintf(stderr, works ? "radio voice: text-to-speech (say)\n"
                                   : "radio voice: text-to-speech not available, beep only\n");
    } else {
        std::fprintf(stderr, "radio voice: off, beep only\n");
    }
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
            if (stop_) return;
            job = jobs_.front();
            jobs_.pop_front();
        }
        std::vector<int16_t> pcm;  // stays empty without text-to-speech: the line is skipped
        if (voice_state_ == Voice::On && synthesize(job.text, job.driver, job.id, pcm)) radioFilter(pcm, static_cast<unsigned>(job.id));
        std::lock_guard<std::mutex> lock(mutex_);
        for (Line& line : lines_) {
            if (line.id != job.id) continue;
            line.pcm = std::move(pcm);
            line.done = true;
        }
    }
}

// Written text -> what the voice should say.
std::string RadioAudio::speechText(const std::string& text, const std::map<std::string, std::string>& names) {
    std::string s = std::regex_replace(text, std::regex(R"(\s*\([A-Z]\))"), "");              // key hints "(P)"
    s = std::regex_replace(s, std::regex(R"((\d+):(\d\d)\.(\d)\d*)"), "$1 $2 point $3");     // 1:23.456
    s = std::regex_replace(s, std::regex(R"((\d+\.\d+) s\b)"), "$1 seconds");                 // 2.35 s
    s = std::regex_replace(s, std::regex(R"(\bP(\d+)\b)"), "P $1");                           // P5
    s = std::regex_replace(s, std::regex(R"(\bDNF\b)"), "D N F");
    s = std::regex_replace(s, std::regex(R"(\bPU\b)"), "power unit");
    // Driver codes -> surnames
    std::string out;
    const std::regex code(R"(\b[A-Z]{3}\b)");
    size_t last = 0;
    for (auto it = std::sregex_iterator(s.begin(), s.end(), code); it != std::sregex_iterator(); ++it) {
        const auto found = names.find(it->str());
        if (found == names.end()) continue;
        out += s.substr(last, it->position() - last) + found->second;
        last = it->position() + it->length();
    }
    return out + s.substr(last);
}

bool RadioAudio::synthesize(const std::string& text, bool driver, int id, std::vector<int16_t>& out,
                            const std::string& voiceOverride) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec);
    if (ec) return false;
#if defined(_WIN32)
    const long pid = 0;
#else
    const long pid = static_cast<long>(getpid());
#endif
    const std::string path = (dir / ("tinyf1_radio_" + std::to_string(pid) + "_" + std::to_string(id) + ".wav")).string();
    const char* voice = driver ? kDriverVoice : kEngineerVoice;
    const char* rate = driver ? kDriverRate : kEngineerRate;
    bool ok = voiceOverride.empty() ? runSay(text, voice, rate, path) || runSay(text, nullptr, rate, path)  // missing: default
                                    : runSay(text, voiceOverride.c_str(), rate, path);
    ok = ok && readWav(path, out);
    fs::remove(path, ec);
    return ok;
}

// Make it sound like a radio: only the middle of the voice band, a little overdriven,
// with some hiss, and a burst of static when the button is pressed and released.
void RadioAudio::radioFilter(std::vector<int16_t>& pcm, unsigned seed) {
    if (pcm.empty()) return;
    const double fs = kRate;
    const auto pole = [fs](double hz) { return 1.0 - std::exp(-2.0 * kPi * hz / fs); };
    const double hp = pole(380.0), lp = pole(3100.0);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> noise(-1.0, 1.0);

    const size_t click = static_cast<size_t>(0.05 * fs), tail = static_cast<size_t>(0.09 * fs);
    std::vector<double> x(pcm.size() + click + tail, 0.0);
    for (size_t i = 0; i < pcm.size(); ++i) x[click + i] = pcm[i] / 32768.0;
    for (size_t i = 0; i < click; ++i) x[i] = 0.25 * noise(rng) * (1.0 - static_cast<double>(i) / click);
    for (size_t i = 0; i < tail; ++i) x[click + pcm.size() + i] = 0.3 * noise(rng) * (static_cast<double>(i) / tail);

    double h1 = 0, h2 = 0, l1 = 0, l2 = 0, l3 = 0, peak = 1e-6;
    for (double& v : x) {
        v += 0.012 * noise(rng);           // hiss
        h1 += hp * (v - h1);               // high-pass twice (cut the low end)
        double y = v - h1;
        h2 += hp * (y - h2);
        y -= h2;
        l1 += lp * (y - l1);               // low-pass twice (cut the top)
        l2 += lp * (l1 - l2);
        l3 += lp * (std::tanh(3.0 * l2) - l3);  // overdrive, then soften its top end again
        v = l3;
        peak = std::max(peak, std::fabs(v));
    }
    pcm.resize(x.size());
    for (size_t i = 0; i < x.size(); ++i) pcm[i] = static_cast<int16_t>(x[i] / peak * 0.85 * 32767.0);
}

bool RadioAudio::renderToFile(const std::string& text, const std::string& voice, const std::string& path) {
#if !defined(_WIN32)
    // `say` quietly falls back to the default voice for an unknown name: check the name first.
    if (!voice.empty()) {
        bool found = false;
        if (FILE* list = popen("say -v '?'", "r")) {
            char line[512];
            while (std::fgets(line, sizeof line, list) != nullptr) {
                const std::string l = line;
                if (l.rfind(voice, 0) == 0 && l.size() > voice.size() && l[voice.size()] == ' ') found = true;
            }
            pclose(list);
        }
        if (!found) return false;
    }
#endif
    std::vector<int16_t> pcm;
    if (!synthesize(speechText(text, {}), false, 0, pcm, voice)) return false;
    radioFilter(pcm, 1);
    return writeWav(path, pcm);
}
