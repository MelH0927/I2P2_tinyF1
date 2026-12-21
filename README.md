# Tiny F1 26

A top-down Formula 1 race game set in the 2026 season. You don't steer: you race from the
steering-wheel buttons. Brake on time, manage the battery, pick when to attack and when to
defend, call your pit stops, and answer your team on the radio.

Final project for Introduction to Programming II (I2P2), written in C++17 with
[Allegro 5](https://liballeg.org/) and nothing else.

<p align="center">
  <img src="docs/screenshots/race.png" width="720" alt="Racing at Monza: steering-wheel HUD, timing tower, track map and team radio">
</p>
<p align="center">
  <img src="docs/screenshots/menu.png" width="720" alt="Main menu over a live race in Las Vegas">
</p>

## Features

- **22 cars, 11 teams.** The 2026 grid races against you, run by rule-based AI.
- **Three circuits:** Monza, Las Vegas (a night race with street lights) and the Red Bull Ring.
  You can add more as text files in `data/tracks/`.
- **The 2026 rules:** electric power with energy modes, active aero (Straight Mode), Overtake
  Mode in place of DRS, two tyre compounds you must both use, and power-unit stress that can end
  your race.
- **Wheel-to-wheel duels:** both cars pick a side (inside or outside). The outcome is a pass,
  a held position or contact, and contact can damage both cars.
- **Team orders and Team trust:** answer the pit wall's questions with Y / N. Each team has its
  own rules, such as "Papaya rules" at McLaren.
- **Steering-wheel HUD:** the grips turn with the corners while the screen stays level.
- **Synthesized sound:** a V6 engine with an 8-speed gearbox, turbo and MGU-K whine, plus nearby
  cars with Doppler. Team radio is spoken through macOS text-to-speech with a radio filter.

## Build and run

Tested on macOS. You need Allegro 5 and pkg-config:

```sh
brew install allegro pkg-config   # once
make                              # builds ./tinyf1
./tinyf1                          # main menu -> circuit -> team draw -> race
```

Run the game from the project folder: it loads `data/` from the current directory.

### Music and sounds

The music and the radio beep in `data/music/` and `data/sounds/` are recordings by other people
(see [Credits](#credits)). They are here only so the course project can be graded, and they may
be removed later. The game runs without them: there is no music, and the radio uses a built-in
beep.

You can also use your own songs. The game looks for `f1_theme`, `podium` and `dutch_anthem` in
`data/music/`, with the extension `.opus`, `.ogg`, `.flac` or `.wav`.

## How to play

**Game flow:** pick a circuit and the number of laps (3 / 5 / 10). A draw then gives you a team
and one of its two drivers. After you race, the rest of the field finishes, and you get the
podium or result screen and then the full classification.

| Key | Action |
|---|---|
| Space | Brake: press when the sliding cue hits the marker (Perfect / Good / Early / Late) |
| W | Straight Mode (only in the cyan zones; opening it too early near a corner exit can spin you) |
| E | Energy mode: Harvest / Balanced / Deploy |
| Q | Boost: 3 s of maximum power |
| R | Overtake Mode: +20% battery once and +2% top speed until the next braking zone, if you crossed the detection line within 1.0 s of the car ahead (the ring flashes when it is ready) |
| ← / → | In a duel: pick a side (the prompt shows which way is inside and which is outside). Otherwise, after P: choose the tyre compound |
| P | Box this lap (the pit lane is closed on the final lap) |
| Enter (racing) | Lock in the pit tyre, so a late duel key cannot change it |
| Y / N | Answer the team's question on the radio |
| M | Race sound (radio and engines) on / off |
| Esc | Settings menu (music and sound volume). In a race it is the pause menu (also Restart race) |
| Enter / Backspace | Select / back in the menus |

### Race rules

- **Following:** a car can close up behind the car ahead but never drive through it. The only
  way past is to win a duel. Lapped cars move over (blue flag). Within 0.6 s on a straight you
  are in the slipstream (+2% top speed).
- **Corner duels** start when you are within 1.0 s of the car ahead before a braking zone. You get
  about 2.5 s to pick a side.
- **Straight duels** need the slipstream and at least 4% more speed (from the tow, Overtake
  Mode, Boost, Deploy, Straight Mode or a stronger engine).
- The dice weigh whether the defender covered your side, Attack vs Defense, energy, tyre wear
  and damage. A held attack can be tried again at the next straight or corner.
- **Contact damage** (Light / Heavy) is repaired at a pit stop. Heavy damage can end your race.
- **Power-unit stress:** Boost and Deploy raise it, Balanced and Harvest lower it. Above 50% the
  chance of a failure rises sharply, and the PU lamp flashes red when that chance reaches 5% a lap.
- **Tyres:** you must use both compounds. A car that finishes on only one compound is
  disqualified.
- **Pit stops** take about 2 s with the best crew. Teammates share a pit box, so if both cars box
  on the same lap, the second one waits.

### Team orders

The team asks on the radio and you have 8 s to answer Y or N (no answer counts as no). Who goes
first when the teammates meet depends on the team. At most teams it is the lead driver; at
McLaren it is the faster driver; at Ferrari the pit wall picks each lap.

| Order | Yes | No |
|---|---|---|
| Let your teammate by | +12 trust | −15 |
| Hold position behind your teammate | +8 | −10 |
| Box now (worn tyres) | +6 | −6 |

Team trust starts at 50. Below 50 the team picks your tyres and your pit stops get slower
(up to +1.5 s).

## Command-line options

| Option | Effect |
|---|---|
| `--laps 5` | Race length |
| `--driver NOR` | Skip the team draw |
| `--track data/tracks/lasvegas.txt` | Skip the menus and go straight to this circuit |
| `--seed 42` | Fixed random seed |
| `--window 2560x1440` | Window size in pixels |
| `--mute` | No music; race sound off at the start |
| `--fallback` | Beep-only radio and a common font, to see what another computer shows |

Developer options:

| Option | Effect |
|---|---|
| `--sim` | Run a race of 22 AI cars without a window and print the results |
| `--autopilot` | The AI drives your car |
| `--skip-race` | Simulate the race at once and go to the ending screens |
| `--podium` | For demos: like `--skip-race`, and you finish on the podium (`--podium 1`: you win). A few races are simulated; if none gets there, your best finish is moved onto the podium |
| `--no-podium` | For demos: like `--podium`, but you finish P4 or lower |
| `--shots out 5,20` | Save screenshots at 5 s and 20 s, then quit |
| `--press 1:DOWN,2:ENTER` | Press keys at these times (with `--shots`: stills of the menus) |
| `--engine-wav out.wav` | Also record the race's engine sound to a file |
| `--radio-wav out.wav "Box, box"` | Write one radio voice line to a file (`--voice NAME` before it picks a macOS voice) |

## Notes on other systems

- **Radio voice:** the voice uses macOS `say`. Without it, the radio only beeps.
- **Font:** DIN Alternate Bold (macOS) if it is installed. Otherwise the game uses Arial,
  Segoe UI, Liberation Sans or DejaVu Sans, and as a last resort Allegro's built-in font.
- **Window:** the game draws on a 1280 × 720 canvas scaled to the window, which you can resize
  (black bars appear when the shape differs). On a Retina screen the window opens at twice the
  pixels.

## Code layout

```
src/core     Game (window, main loop, ESC menu), Scene, Settings, Random
src/audio    RadioAudio (beep + text-to-speech with a radio filter), MusicPlayer, EngineSound (synthesized V6)
src/data     Team, Driver, Roster and the data-file reader
src/track    Track: circuit file, racing line, zones, pit lane, drawing
src/car      Car + PowerUnit, TyreSet, Aero; Controller (Player / NPC); BrakeModel (TimingBrake)
src/race     RaceDirector, DuelSystem, TeamOrders, RaceResults, HUD, SteeringWheel, RadioSystem,
             Camera, RaceSetup, Simulation
src/ui       Screen (canvas scaling), Text, HudStyle, TeamLogo, EscMenu, AboutPages
src/scenes   MainMenuScene, TrackSelectScene, TeamDrawScene, RaceScene, EndingScene
data/        teams.txt (team and driver stats), tracks/*.txt, sounds/, music/
tools/       Scripts that generated the Las Vegas and Red Bull Ring circuit files; voices.sh tries macOS voices
```

Circuit files are plain text. `theme night` gives a circuit dark ground and street lights, and a
`grid` line sets the starting order (without one, cars line up by team pace). Team logos can be
replaced with `data/logos/<TEAM_ID>.png`.

## Credits

- Las Vegas and Red Bull Ring circuit outlines:
  [bacinger/f1-circuits](https://github.com/bacinger/f1-circuits) (MIT licence).
- Built with [Allegro 5](https://liballeg.org/).
- Music and sounds (all rights belong to their owners):
  - `f1_theme.opus`: Formula 1 theme, [YouTube](https://youtu.be/Sks_fMr2Yss)
  - `podium.opus`: podium music, [YouTube](https://youtu.be/o8qRZA-PIV8)
  - `dutch_anthem.opus`: Dutch national anthem (Wilhelmus), [YouTube](https://youtu.be/SBt9VJ6axB0)
  - `radio_beep.wav`: F1 team radio notification sound, [Myinstants](https://www.myinstants.com/en/instant/formula-1-radio-notification-89793/)
- This is a non-commercial student project, not affiliated with Formula 1 or any team.
  Team and driver names belong to their owners.
