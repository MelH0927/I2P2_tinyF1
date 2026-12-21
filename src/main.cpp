// Tiny F1 26 - I2P2 final project
//
//   ./tinyf1                      choose a circuit, team draw, race
//   ./tinyf1 --laps 5             2 (demo mode), 3, 5 or 10 laps
//   ./tinyf1 --driver NOR         choose the player's driver
//   ./tinyf1 --track FILE         race on this circuit file (skips the circuit selection)
//   ./tinyf1 --seed 42            repeat the same race
//   ./tinyf1 --sim                22 NPCs, no window: prints results (for balancing)
//   ./tinyf1 --autopilot          NPC rules drive your car (testing)
//   ./tinyf1 --skip-race          the race is simulated at once: straight to the ending screens
//   ./tinyf1 --podium [1|2|3]     demo: like --skip-race, and you finish on the podium (in that place)
//   ./tinyf1 --no-podium          demo: like --skip-race, and you finish P4 or lower
//   ./tinyf1 --shots out 5,20     save out_1.png, out_2.png at those seconds, then quit (silent)
//   ./tinyf1 --press 1:ESCAPE,2:DOWN   press these keys at these seconds (with --shots: menu stills)
//   ./tinyf1 --fallback           no `say` voice (beep only) and no design font: what another computer shows
//   ./tinyf1 --mute               no music, and the race sound starts off (M toggles it)
//   ./tinyf1 --engine-wav f.wav   also record the engine sound of the race to a WAV file
//   ./tinyf1 --radio-wav f.wav "Box, box"   write one radio voice line to a WAV file, then quit
//   ./tinyf1 --voice Moira --radio-wav f.wav "Box, box"   ...in another voice (say -v '?' lists them)

#include <allegro5/allegro.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <string>

#include "audio/RadioAudio.h"
#include "core/Game.h"
#include "race/Simulation.h"

int main(int argc, char** argv) {
    GameOptions options;
    bool simulate = false;
    std::string voice;  // --voice: try a text-to-speech voice with --radio-wav

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--sim") {
            simulate = true;
        } else if (arg == "--autopilot") {
            options.autopilot = true;
        } else if (arg == "--skip-race") {  // implies --autopilot: someone has to drive
            options.skipRace = true;
            options.autopilot = true;
        } else if (arg == "--podium") {  // demo: skip the race and finish on the podium
            options.skipRace = true;
            options.autopilot = true;
            options.finishFrom = 1;
            options.finishTo = 3;
            const std::string next = hasValue ? argv[i + 1] : "";
            if (next == "1" || next == "2" || next == "3") options.finishFrom = options.finishTo = std::atoi(argv[++i]);
        } else if (arg == "--no-podium") {  // demo: skip the race and finish P4 or lower
            options.skipRace = true;
            options.autopilot = true;
            options.finishFrom = 4;
            options.finishTo = 99;
        } else if (arg == "--voice" && hasValue) {
            voice = argv[++i];
        } else if (arg == "--window" && hasValue) {
            // --window 2560x1440: window size in pixels (testing the scaling)
            if (std::sscanf(argv[++i], "%dx%d", &options.windowWidth, &options.windowHeight) != 2) {
                options.windowWidth = options.windowHeight = 0;
            }
        } else if (arg == "--engine-wav" && hasValue) {
            options.engineWav = argv[++i];
        } else if (arg == "--press" && hasValue) {
            // --press 1.5:ESCAPE,2:DOWN (Allegro key names: ENTER, SPACE, LEFT, A, ...)
            if (!al_init() || !al_install_keyboard()) return 1;  // for the key names
            std::string list = argv[++i];
            size_t start = 0;
            while (start < list.size()) {
                size_t comma = list.find(',', start);
                if (comma == std::string::npos) comma = list.size();
                const std::string part = list.substr(start, comma - start);
                const size_t colon = part.find(':');
                int key = 0;
                for (int k = 1; colon != std::string::npos && k < ALLEGRO_KEY_MAX && key == 0; ++k) {
                    const std::string name = al_keycode_to_name(k), want = part.substr(colon + 1);
                    if (std::equal(name.begin(), name.end(), want.begin(), want.end(),
                                   [](char a, char b) { return std::toupper(a) == std::toupper(b); })) key = k;
                }
                if (key == 0) {
                    std::fprintf(stderr, "--press: cannot read \"%s\"\n", part.c_str());
                    return 1;
                }
                options.presses.push_back({std::atof(part.substr(0, colon).c_str()), key});
                start = comma + 1;
            }
            std::sort(options.presses.begin(), options.presses.end());
        } else if (arg == "--fallback") {
            options.fallback = true;
        } else if (arg == "--mute") {
            options.mute = true;
        } else if (arg == "--radio-wav" && i + 2 < argc) {
            const std::string path = argv[++i];
            const std::string text = argv[++i];
            if (!RadioAudio::renderToFile(text, voice, path)) {
                std::fprintf(stderr, "text-to-speech failed (is the voice name right? see: say -v '?')\n");
                return 1;
            }
            return 0;
        } else if (arg == "--laps" && hasValue) {
            options.laps = std::max(1, std::atoi(argv[++i]));
        } else if (arg == "--seed" && hasValue) {
            options.seed = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
        } else if (arg == "--driver" && hasValue) {
            options.playerCode = argv[++i];
        } else if (arg == "--track" && hasValue) {
            options.trackPath = argv[++i];
            options.chooseTrack = false;  // straight to this circuit
        } else if (arg == "--shots" && i + 2 < argc) {
            // --shots <prefix> <t1,t2,...>: save screenshots at those times, then quit
            options.shotPrefix = argv[++i];
            std::string times = argv[++i];
            size_t start = 0;
            while (start <= times.size()) {
                const size_t comma = times.find(',', start);
                const std::string part = times.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                if (!part.empty()) options.shotTimes.push_back(std::atof(part.c_str()));
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        } else {
            std::fprintf(stderr,
                         "usage: %s [--laps N] [--seed N] [--driver CODE] [--track FILE] [--sim] "
                         "[--shots PREFIX T1,T2,...] [--press T:KEY,...] [--autopilot] [--skip-race] [--podium [1|2|3]] [--no-podium] [--mute] [--fallback] [--engine-wav FILE] [--window WxH] [--voice NAME] [--radio-wav FILE TEXT]\n",
                         argv[0]);
            return 1;
        }
    }

    if (simulate) {
        return runSimulation(options.rosterPath, options.trackPath, options.laps, options.seed != 0 ? options.seed : 1);
    }

    Game game(options);
    if (!game.init()) return 1;
    game.run();
    return 0;
}
