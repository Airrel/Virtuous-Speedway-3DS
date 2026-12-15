# Build

## Requirements

- **devkitPro** with the "3DS Development" group: devkitARM, libctru, citro3d and the tools `3dsxtool`,
  `smdhtool`, `tex3ds` and `picasso`. The build looks for it in `C:\devkitPro` (the installer default)
  unless the `devkitpro` setting of `build.ini` says otherwise (see "Settings", below).
- **Python 3** from <https://www.python.org> (devkitPro's msys2 has no Python), standard library only.
- **Your own Virtua Racing Deluxe ROM** in `rom/`, any file name (`.32x` or `.bin`): the tools find it by MD5. The USA
  ROM is required; the Japanese one is optional (see "Without the Japanese ROM", below).

Optional:
- **BizHawk** (`win-x64`), to record the ROM's sounds (`tools/rom_sounds.py`, `06_Sound.md`). Unblock the `.zip`
  (Properties, Unblock) before extracting it into a `BizHawk*` folder inside the package folder;
- **ffmpeg**, only to decode MP3 files in your `sound/` folder;
- a **`sound/` folder** with your own WAV/MP3 sounds, which replace the ROM ones by name;
- **makerom** and **bannertool**, only for the optional `.cia` (`cia = yes`). They come prebuilt in `tools/bin` (see
  "The CIA", below).

Without BizHawk and without `sound/`, the build warns and the game runs silent. The DSP-ADPCM encoder comes prebuilt
in `tools/bin` (see "The sound encoder", below): building the game needs no C++ compiler for the PC.

## Building

Double-click `build3ds.bat`, or run it from a command prompt in the package folder (in PowerShell: `.\build3ds.bat`).
`build3ds.bat` only finds Python: the `VR_PYTHON` variable, else the `python` setting of `build.ini`, else `py -3`,
else `python` from the PATH. The last two are tested by running them, so the Windows `python` alias that only opens
the Microsoft Store is skipped. It then runs `tools/build.py`, which does the rest:
1. reads `build.ini`, if it exists, and warns about settings no tool reads (a typo, probably); checks for devkitPro
   (`<devkitpro>\msys2\usr\bin\bash.exe`) and, with `cia = yes`, for makerom and bannertool;
2. creates `rom/` if it does not exist (only when the `rom` setting is not used);
3. if `extracted/` has no data yet, checks that the USA ROM is in the ROM folder (if not, it says where to put it and
   stops) and runs `tools/extractor.py`, which finds the ROMs by MD5 and extracts everything the port uses, all 5
   tracks included (a few seconds, only the first time);
4. runs `tools/make_romfs.py`, which builds `build/romfs` from `extracted/` and the sounds (`03_Data.md`). First,
   `tools/rom_sounds.py` records the ROM's sounds with BizHawk into `extracted/Sound` and `extracted/EngineSteps`
   (about 2 minutes, only the first time; `06_Sound.md`). Then the sound converter merges those sounds with your
   `sound/` folder, whose files replace the ROM ones by name, and encodes them with the prebuilt encoder;
5. runs make in devkitPro's msys2 bash, which compiles `source/` and produces `build/VirtuousSpeedway3D.3dsx` with the
   romfs inside, and prints `Done: build\VirtuousSpeedway3D.3dsx ...`;
6. with `cia = yes`, also builds `build\VirtuousSpeedway3D.cia` (see "The CIA", below);
7. if the `deploy` setting is used, copies the `.3dsx` (and the `.cia`, if it was built) to that folder.

If a step fails, the build stops with a message saying what is missing. The tools' messages are in English. With
`pause = auto` (the default), the window waits for Enter at the end only when `build3ds.bat` was opened with a
double-click, so the message stays visible; `pause = yes` always waits, `pause = no` never does.

`build3ds.bat clean` runs `make clean`, which deletes the objects, the `.3dsx`, the `.cia`,
`build/VirtuousSpeedway3D_cia.smdh` and `build/banner.*` (it does not touch `extracted/` or `build/romfs`).

Warnings you can ignore in the build log:
- `Warning: end of file in comment`: from `bin2s`/`picasso` on the shader headers;
- `missing .note.GNU-stack section implies executable stack`: from the devkitARM linker, about a toolchain file.

### The sound encoder (`tools/bin`)

`tools/bin/dspadpcm.exe` is the DSP-ADPCM encoder compiled from `tools/dspadpcm/dspadpcm.cpp` (static, with the
runtime linked in, so it runs on any Windows PC); `tools/bin/dspadpcm.sha256` is the SHA-256 of that source (with
CR removed). `tools/convert_sounds.py` uses, in order:
1. `build/tools/dspadpcm.exe`, if it is newer than the source;
2. the prebuilt `tools/bin/dspadpcm.exe`, if the hash matches the current source;
3. otherwise, it compiles the source with `tools/build_tools.bat`.

Only someone who changes `dspadpcm.cpp` needs a compiler: Visual Studio with "Desktop development with C++" and the
Windows SDK (`build_tools.bat` finds it with `vswhere`, or uses the `vcvars64.bat` of the `vcvars` setting; it compiles
with `/MT` and shows the compiler's errors). Then refresh the prebuilt copy and its hash with:
```
tools\build_tools.bat
python -I tools/convert_sounds.py --stamp-prebuilt
```

The `Makefile` is the project's own (not devkitPro's template) and uses only paths relative to the package folder, so
the package can live in a folder whose path contains spaces. `tools/build.py` sets `DEVKITPRO=/opt/devkitpro` and
`DEVKITARM=/opt/devkitpro/devkitARM` before calling make.

Important compiler flags: `-fwrapv` (signed integer overflow wraps, as in the original's arithmetic; the simulation
depends on it), `-O2`, `-std=gnu++17`, `-fno-rtti` and `-fno-exceptions`.

The `.3dsx` contains data derived from your ROM in its romfs, and so does the `.cia`: they are for personal use only,
do not distribute them (see the README's [Legal](../README.md#legal) section).

### The CIA (optional)

With `cia = yes` in `build.ini`, `tools/build.py` also builds `build\VirtuousSpeedway3D.cia` after the `.3dsx`, from
the same `.elf` and romfs, with its own icon file (`build/VirtuousSpeedway3D_cia.smdh`, see "Names and icon texts"
below), and prints
`Done: build\VirtuousSpeedway3D.cia (install it with FBI; it then shows up on the HOME Menu)`. Install it with FBI;
the game then shows up on the HOME Menu.

- **Tools**: `tools/bin/makerom.exe` (makerom v0.19.0, from [Project_CTR](https://github.com/3DSGuy/Project_CTR)) and
  `tools/bin/bannertool.exe` (bannertool 1.2.0, the [diasurgical fork](https://github.com/diasurgical/bannertool) of
  Steveice10's bannertool), prebuilt Windows executables, both MIT, with their license texts in `tools/bin/licenses`.
  They are looked for in this order: the `makerom`/`bannertool` setting, then `tools/bin`, then the PATH. If one is
  missing with `cia = yes`, the build stops at the start with a clear message and the download links. They are build
  tools: nothing of them goes into the `.3dsx` or the `.cia` besides the container format.
- **`VirtuousSpeedway3D.rsf`** (in the package folder): the title description for makerom. Title ID
  `000400000FB3D500` (UniqueId `0xFB3D5`, in the homebrew range), product code `CTR-H-VS3D`, the usual broad homebrew
  access (the game reads the DSP firmware from the HOME Menu, `source/audio/DspFirmware.cpp`), and mappings for the
  DSP memory (needed by the ndsp sound driver; without it the CIA is silent) and VRAM. Old 3DS: 64 MB; New 3DS:
  124 MB, 804 MHz and the L2 cache. The version comes from the `VERSION` file (makerom's `-major`/`-minor`/`-micro`).
- **Banner**: `Logo/Banner.png` (256x128, made from `Logo/Icon.png`). The banner sound is `Logo/Banner.wav` (3 s,
  16-bit PCM, fading out at the end; about 3 s is the limit), nothing from the ROM; without it, the build generates
  half a second of silence (`build/banner.wav`). There is no 3D (CGFX) banner.

### Names and icon texts

The naming rule: the short name (abbreviation) is VS3D, the game name is "Virtuous Speedway 3D" and the description is
"Unofficial fan port of Virtua Racing Deluxe (32X)".

- **`.3dsx` icon**: the `.smdh` the Makefile makes with `smdhtool`, which the Homebrew Launcher reads. Name
  "Virtuous Speedway 3D" (`APP_TITLE`), description "Unofficial fan port of Virtua Racing Deluxe (32X)"
  (`APP_DESCRIPTION`), author "Airrel" (`APP_AUTHOR`), icon `APP_ICON`.
- **`.cia` icon**: its own `.smdh` (`build/VirtuousSpeedway3D_cia.smdh`), made by `tools/build.py` with
  `bannertool makesmdh` from the Makefile's `APP_TITLE`, `APP_AUTHOR` and `APP_ICON`. It has "Virtuous Speedway 3D" in
  both the short and the long description, because the HOME Menu shows the long description as the game's name.
  Region free; flags visible, allow3d and recordusage.
- **Title header**: `Title: VS3D` in `VirtuousSpeedway3D.rsf` (the 8-character process name); product code
  `CTR-H-VS3D`.

### Settings (`build.ini`)

Everything has a default inside the package folder or in the usual install location, so most builds need no
settings. To change one, copy `build.example.ini` (the commented template) to `build.ini` in the package folder (it is
git-ignored) and remove the `;` in front of the lines you want to change. A missing or empty line keeps the default;
relative paths are relative to the package folder; do not put quotes around paths. A key that no tool reads produces
a warning at the start of the build. The tools read the settings through `tools/vrpaths.py`.

| Key | Meaning | Default |
|---|---|---|
| `[paths]` | | |
| `devkitpro` | the devkitPro folder (`make`, `tex3ds`) | `C:\devkitPro` |
| `python` | the full path of `python.exe` (read only by `build3ds.bat`) | `py -3`, then `python` from the PATH |
| `rom` | your ROMs (`.32x`, any name, found by MD5) | `rom/` |
| `sound` | your own sounds (WAV/MP3), which replace the ROM ones by name | `sound/` |
| `extracted` | the data extracted from your ROM (`tools/extractor.py`) | `extracted/` |
| `bizhawk` | the BizHawk folder (with `EmuHawk.exe`), which records the ROM's sounds | a `BizHawk*` folder here |
| `ffmpeg` | the `ffmpeg.exe` that decodes MP3 files (without it, MP3s are skipped) | `ffmpeg` from the PATH |
| `deploy` | a folder to copy the `.3dsx` (and the `.cia`) to after each build (for example, the SD card) | no copy |
| `vcvars` | Visual Studio's `vcvars64.bat`, only to recompile the encoder | the Visual Studio found by `vswhere` |
| `makerom` | the `makerom.exe` that builds the `.cia` (only with `cia = yes`) | `tools/bin`, then the PATH |
| `bannertool` | the `bannertool.exe` that makes the `.cia` banner (only with `cia = yes`) | `tools/bin`, then the PATH |
| `[build]` | | |
| `cia` | also build `build\VirtuousSpeedway3D.cia`: `yes` or `no` | `no` |
| `pause` | wait for Enter at the end: `yes`, `no` or `auto` (only when opened with a double-click) | `auto` |

The ROM is looked for only in the `rom` folder, and nothing else is found by searching folders: the only search is
the `BizHawk*` folder inside the package folder, used when `bizhawk` is not set.

### Environment variables (advanced)

Each setting can also come from an environment variable, which takes precedence over `build.ini`. This is meant for
scripts and tests, not for normal use: `DEVKITPRO_WIN` (devkitpro), `VR_PYTHON`, `VR_ROM_DIR` (rom), `VR_SOUND`,
`VR_EXTRACTED`, `VR_BIZHAWK`, `VR_FFMPEG`, `VR_DEPLOY`, `VR_VCVARS`, `VR_MAKEROM`, `VR_BANNERTOOL`, `VR_CIA` and
`VR_PAUSE`.

`make_romfs.py` checks whether `extracted/` is complete for this version (for example the sky without dithering,
`SkySmooth.png`, and the OPTIONS sub-screens); if not, it runs the extractor again (about 10 seconds).

### Without the Japanese ROM

With only the USA ROM, the extractor uses the USA SEGA logo (16 frames) and the USA Bay Bridge sky, and the track
cells with the cows (Acropolis) and with the tractor, signs and strips (Highland) come from the USA version, which does
not have those objects, and the SEGA logo is silent (the jingle exists only in the Japanese ROM). Everything else is
identical. With the Japanese ROM in `rom/` as well, those come from it.

## In-game debugging aids

- **L+R+B** (B last), on any screen, switches the bottom screen to the statistics console: model (Old/New
  3DS), FPS, version (`VERSION` and the build date), scene, 3D and 2D draw calls, triangles, culled groups, sound status
  and the simulation time per tick.
- The FPS counter sits in the bottom-right corner of the bottom screen.
- **Key script**: with the file `sdmc:/vrport/keys.txt` on the SD card, the game adds its keys to the real ones
  (`source/debug/InputScript`). One entry per line: `<frame> <key> [frames held, 6 if omitted]`, where frame counts the
  frames drawn since boot (60 per second of game time, even when an emulator runs slower than real time). Keys: `A B X
  Y L R START SELECT UP DOWN LEFT RIGHT`. The menu accepts keys from about frame 1000. Delete the file afterwards: it
  applies on every run. This is useful for driving the game in an emulator without relying on window focus.
- **Self-test**: with the file `sdmc:/vrport/autotest`, the game first loads every model, texture and sound of the
  romfs one at a time and writes an FNV-1a hash of each to `sdmc:/vrport/datacheck.txt` (`source/debug/DataCheck.cpp`,
  `03_Data.md`), then runs 7 scripted demos without waiting for vblank and writes their simulation traces to
  `sdmc:/vrport/<name>.trace.txt`, writes `sdmc:/vrport/done.txt` and exits. The trace format is in
  `source/debug/SimTrace.h`; the data check is an FNV-1a hash per file of `build/romfs`.

Sound needs the DSP firmware, `sdmc:/3ds/dspfirm.cdc` (see `06_Sound.md`, "DSP firmware").
