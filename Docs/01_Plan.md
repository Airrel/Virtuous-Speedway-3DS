# Overview

VirtuousSpeedway3D is a native port of Virtua Racing Deluxe (Mega Drive 32X) to the Nintendo 3DS, written in C++17
with devkitARM, libctru and citro3d. It is not emulation: the game logic is rewritten from the open disassembly
(`sega-vr-disasm`), and the presentation (3D, HUD, menus, sound) is rebuilt for the 3DS's two screens. The aim is the
same game as the original, at 60 FPS on the New 3DS and as fast as possible on the Old 3DS. Current version: **0.8.0**
(the `VERSION` file, also shown on the SELECT console). License: GPL-3.0-or-later.

Source comments are in Portuguese; identifiers and docs are in English. Nothing from the ROM is in the source: the
build converts the user's ROM (`02_Build.md`, `03_Data.md`).

## Where it comes from

The game logic was first rewritten from the disassembly in the author's earlier C# reimplementation of the game and
then translated to C++ (`source/sim`); many of the rendering, sound and UI findings in these docs are inherited from
that reimplementation. The architecture outside the simulation follows the patterns of the author's earlier 3DS
projects. Full credits are in the README's "How it was made" section.

## Package layout

```
source/main.cpp     initialization (services, renderer, sound, aptHook) and the main loop
source/sim/         the simulation (physics, AI, collision, track, race rules), translated from the C#
                    reimplementation; cs.h holds the small helpers that keep the C# semantics
source/assets/      readers for the converted data: .vrm models, .t3x textures, .vrs sounds, UI layouts, JSON
source/render/      3D and 2D rendering with citro3d: Renderer, RaceView, CarView, SceneryView, PitCrewView,
                    SpriteBatch, RaceHud, DemoScreens, FpsCounter, VersionLabel
source/shaders/     PICA vertex shaders (palette, sky, sprite)
source/audio/       sound through ndsp: AudioVoice (voices and streaming), RaceSound (the sound driver), DspFirmware
source/flow/        the flow: Game (the game manager), one scene per file (Logo, Demo, Menu, Loading, Race, Records),
                    MenuRig, OptionsPanel, SaveSystem, RaceReplay, Settings
source/debug/       SimTrace, DataCheck, InputScript (sdmc:/vrport/keys.txt), SoundCapture
tools/              the build steps (build.py, called by build3ds.bat), ROM extractor (extractor.py), converters and
                    packers (convert_*.py, pack_*.py, make_romfs.py), ROM sound recording (rom_sounds.py +
                    record_sounds.lua), engine_loops.py, vrpaths.py,
                    the DSP-ADPCM encoder source (dspadpcm/), build_tools.bat and bin/ (the prebuilt encoder,
                    dspadpcm.exe, and the hash of its source; makerom.exe and bannertool.exe for the optional
                    .cia, with their licenses in bin/licenses/)
Logo/               the application icon, the .cia banner (Banner.png) and the logo
Docs/               these notes (01 to 07)
Makefile            the 3DS build (devkitARM); build3ds.bat runs the whole build on Windows
build.example.ini   the commented template of the optional build settings (copied to build.ini)
VirtuousSpeedway3D.rsf
                    the title description for makerom (the optional .cia)
VERSION             the version
README.md, LICENSE (GPL-3.0), THIRD_PARTY_NOTICES.md
```

Folders the user creates or the build writes (they hold game content and are never distributed, see the README's
Legal section):

```
rom/                the user's ROM (USA required, Japanese optional), recognized by MD5
extracted/          the extractor output and the sounds recorded from the ROM
sound/              optional: the user's own sounds, replacing the ROM ones by name
BizHawk*/           optional: the user's BizHawk, to record the ROM sounds
build/              build outputs and the romfs with the converted data
build.ini           optional: this machine's settings (devkitPro, Python, deploy folder and so on)
```

## Components and state

### Simulation

`source/sim` is the game logic, translated from the C# reimplementation. Why the sim code looks like this: it keeps
the C# semantics where they differ from C++, with the small helpers in `source/sim/cs.h`:
- C# fields start zeroed: in C++ every field gets `{}`;
- arrays become `std::vector` (deep copy); the two arrays that C# shares with another owner (`TimeAttack.Best` ->
  `RecordBook.TimeAttack`, `Overlay.Records` -> the ranking) become `cs::Shared`;
- `race.Cars[0]` is the player's own car (a reference): `race.Cars` is a `cs::RefArray<Car>`;
- class/array locals without `new` become references; the few that are reassigned become pointers;
- integer overflow: the code is compiled with `-fwrapv` (C# and the 68000 wrap silently).

`tools/pack_tables.py` packs `Physics.json` into `Physics.bin`; `source/sim/TablesFile.cpp` reads it. The C++
simulation was verified against the C# during development. Its worst tick takes about 160 µs on a New 3DS, under 1%
of a frame.

### Data

Details in `03_Data.md`. `tools/extractor.py` reads the user's ROM into `extracted/`, and `tools/make_romfs.py` runs
the converters into `build/romfs`:
- models -> vertex buffers (position, color, normal) per object (`.vrm`), keeping the track's 4x4 blocks and the
  extractor's anti-z-fighting layers;
- textures and sprites -> `.t3x` with `tex3ds` (part of devkitPro);
- tables -> as they are, or packed like `Physics.bin`;
- sounds -> DSP-ADPCM (`.vrs`) for `ndsp`.

### 3D rendering

Details in `04_Render.md`. Track (with its layers), sky (with the optional smooth sky), the simulation's camera with
interpolation between ticks, player car, opponents, cockpit, effects, animated scenery, START/C.P. banner, pit crew,
frustum culling and stereo 3D. Techniques inherited from the C# reimplementation: car and per-object depth bias,
camera-space lighting, near/far per view, stereo per view, the cockpit near the origin (float24 precision) and
decoration back faces. The PICA vertex shaders do per-vertex color and simple lighting, with no lighting on unlit
groups.

### 2D, HUD and bottom screen

Details in `05_UI.md`. A sprite batch draws the UI layouts 1:1: the race HUD on both screens, the bottom-screen map
with the opponents, the demo overlays and ranking, the menus (MODE / CAR / COURSE SELECT, OPTIONS), NAME ENTRY,
RESULT, Loading (in the corner), the FPS counter and the version label. SELECT switches the bottom screen to the
statistics console (in the race, L+R+B while paused).

### Sound

Details in `06_Sound.md`. The sound driver runs on `ndsp` with 3 fixed sources (music, engine and effect, with the
driver's priority): streamed music, the engine with multiple loops and crossfade, pitch from the YM2612 frequency, the
tunnel effect, the engine's low-pass and the low-pass on the replay music. The sounds are recorded from the user's ROM
at build time with BizHawk, or taken from the user's `sound/` folder. The DSP firmware is extracted from the console
itself on the first run if `sdmc:/3ds/dspfirm.cdc` is missing.

### Flow and save

Details in `07_Flow.md`. Boot -> SEGA logo -> demo (track rotation) -> menu -> Loading -> race -> records, with pause,
suspend and the file save. The menu has MODE SELECT, CAR SELECT + TRANSMISSION, COURSE SELECT, RECORDS and OPTIONS
(AUDIO, VIDEO and CONTROL SETTINGS, LEVEL, sound test). After the race: NAME ENTRY, RESULT, INSTANT REPLAY, Time Attack
and TA RESULT. The pause menu (CONTINUE / QUIT) has the video settings at hand. The save (records, best laps, Time
Attack, saved replay, options) is written to `sdmc:/3ds/VirtuousSpeedway3D`, also when the console goes to the HOME
menu or to sleep. The 2P option is always disabled: there is no multiplayer.

### Performance

See the README's [Performance](../README.md#performance) section.
