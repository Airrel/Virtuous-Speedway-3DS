# Build

## Requirements

- **devkitPro** with the "3DS Development" group: devkitARM, libctru, citro3d and the tools `3dsxtool`,
  `smdhtool`, `tex3ds` and `picasso`. `build3ds.bat` looks for it in `C:\devkitPro` (the installer default)
  unless `DEVKITPRO_WIN` says otherwise.
- **Python 3** (devkitPro's msys2 has no Python).
- **Your own Virtua Racing Deluxe ROM** in `rom/`, any file name (`.32x` or `.bin`): the tools find it by MD5. The USA
  ROM is required; the Japanese one is optional (see "Without the Japanese ROM", below).

Optional:
- **BizHawk**, to record the ROM's sounds (`tools/rom_sounds.py`, `06_Sound.md`);
- **Visual Studio with C++** (any edition), to compile the DSP-ADPCM encoder `tools/dspadpcm`;
- **ffmpeg**, to decode MP3 files in your `sound/` folder;
- a **`sound/` folder** with your own WAV/MP3 sounds, which replace the ROM ones by name.

Without BizHawk and without `sound/`, or without Visual Studio (MSVC), the build warns and the game runs silent.

## Building

Run `build3ds.bat` from the package folder. It:
1. calls `build3ds.local.bat`, if it exists (an optional per-machine file you create; see "Local settings");
2. checks for devkitPro (`%DEVKITPRO_WIN%\msys2\usr\bin\bash.exe`) and finds Python (`VR_PYTHON`, else `py -3`, else
   `python` from the PATH);
3. if `extracted/` has no data yet, runs `tools/extractor.py`, which finds the ROMs by MD5 and extracts everything the
   port uses, all 5 tracks included (a few seconds, only the first time);
4. runs `tools/make_romfs.py`, which builds `build/romfs` from `extracted/` and the sounds (`03_Data.md`). First,
   `tools/rom_sounds.py` records the ROM's sounds with BizHawk into `extracted/Sound` and `extracted/EngineSteps`
   (about 2 minutes, only the first time; `06_Sound.md`). Then the sound converter merges those sounds with your
   `sound/` folder, whose files replace the ROM ones by name. The encoder is compiled by `tools/build_tools.bat` when
   needed: MSVC comes from `vswhere` (any Visual Studio with C++) or from the `vcvars64.bat` named in `VR_VCVARS`;
5. runs make in devkitPro's msys2 bash, which compiles `source/` and produces `build/VirtuousSpeedway3D.3dsx` with the
   romfs inside;
6. if `VR_DEPLOY` is set, copies the `.3dsx` to that folder.

`build3ds.bat clean` deletes the objects and the `.3dsx`.

The `Makefile` is the project's own (not devkitPro's template) and uses only paths relative to the package folder, so
the package can live in a folder whose path contains spaces. `build3ds.bat` sets `DEVKITPRO=/opt/devkitpro` and
`DEVKITARM=/opt/devkitpro/devkitARM` before calling make.

Important compiler flags: `-fwrapv` (signed integer overflow wraps, as in the original's arithmetic; the simulation
depends on it), `-O2`, `-std=gnu++17`, `-fno-rtti` and `-fno-exceptions`.

The `.3dsx` contains data derived from your ROM in its romfs: it is for personal use only (see the README's
[Legal](../README.md#legal) section).

### Local settings (`build3ds.local.bat`)

An optional file next to `build3ds.bat`, not part of the package, for paths specific to your machine. It is a plain
batch file of `set` lines, for example `set "DEVKITPRO_WIN=E:\Tools\devkitPro"`.

| Variable | Meaning | Default |
|---|---|---|
| `DEVKITPRO_WIN` | the devkitPro folder | `C:\devkitPro` |
| `VR_DEPLOY` | folder to copy the `.3dsx` to after a build | no copy |
| `VR_FFMPEG` | the `ffmpeg.exe` used to decode MP3 files | `ffmpeg` from the PATH; without it, MP3s are skipped with a warning |
| `VR_PYTHON` | the Python command | `py -3`, then `python` |
| `VR_SOUND` | your sounds folder | `sound/` |
| `VR_ROM_DIR` | the folder with your ROMs | `rom/` |
| `VR_EXTRACTED` | the extractor's output folder | `extracted/` |

`VR_BIZHAWK` (the BizHawk folder) and `VR_VCVARS` (a specific `vcvars64.bat`) can be set the same way.

### Folders (`tools/vrpaths.py`)

| Folder | Contents | Variable |
|---|---|---|
| `rom/` | your ROMs, any name (found by MD5) | `VR_ROM_DIR` |
| `extracted/` | the output of `tools/extractor.py` (derived from the ROM) | `VR_EXTRACTED` |
| `sound/` | your sounds (WAV/MP3), which replace the ROM ones by name | `VR_SOUND` |
| `BizHawk*/` | your BizHawk (the folder with `EmuHawk.exe`), used to record the ROM's sounds | `VR_BIZHAWK` |

All of them live inside the package folder by default, and each can be moved with its environment variable.

`make_romfs.py` checks whether `extracted/` is complete for this version (for example the sky without dithering,
`SkySmooth.png`, and the OPTIONS sub-screens); if not, it runs the extractor again (about 10 seconds).

### Without the Japanese ROM

With only the USA ROM, the extractor uses the USA SEGA logo (16 frames) and the USA Bay Bridge sky, and the track
cells with the cows (Acropolis) and with the tractor, signs and strips (Highland) come from the USA version, which does
not have those objects, and the SEGA logo is silent (the jingle exists only in the Japanese ROM). Everything else is
identical. With the Japanese ROM in `rom/` as well, those come from it.

## In-game debugging aids

- **SELECT** (in the race, **L+R+B while paused**) switches the bottom screen to the statistics console: model (Old/New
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
