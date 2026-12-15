# VirtuousSpeedway3D

Native (devkitARM) port of Virtua Racing Deluxe to the Nintendo 3DS.

> **Fan project, educational and non-commercial.** It is not affiliated with or endorsed by SEGA or Nintendo. This
> repository **contains no ROM and nothing generated from one**: models, tracks, textures and sounds are converted by
> each user from their own copy of the game. See [Legal](#legal).

A port of **Virtua Racing Deluxe** (Mega Drive 32X, 1994) to the **Nintendo 3DS**, in C++17 with libctru and citro3d.
It is not emulation: the game logic (physics, AI, collision, track, race rules) is rewritten from the game's open
disassembly, and the presentation (3D, HUD, menus, sound) is rebuilt for the 3DS's two screens.

Current version: **0.8.1**.

## Features

- **Faithful gameplay:** the race logic (physics, opponents, rules) is a translation of the original 68000 code,
  checked tick by tick against the 32X game. The rendering is new, made for the 3DS: 60 FPS and stereoscopic 3D.
- **Japanese extras:** with the Japanese ROM as well, you get the SEGA logo jingle, the Japanese logo and Bay Bridge
  sky, the Acropolis cows and the Highland tractor, signs and strips.
- **Custom sounds:** replace any music, effect or voice with your own WAV or MP3 files
  (see [Sound](#sound)).
- **Smooth sky:** an optional filter (SMOOTH SKY) that removes the dithering from the backgrounds.
- **Adjustable 3D:** set the depth to your liking (3D DEPTH), on top of the 3D slider.
- **Analog steering** with the Circle Pad, and remappable buttons (including ZL/ZR).

Also: all 5 tracks and the 3 cars, race, Time Attack, records, replay and NAME ENTRY, a pause menu, the bottom screen
with the track map, and the save written on HOME or sleep.

## Performance

| Console | Result |
|---|---|
| New 3DS / New 2DS XL | 60 FPS all the time, with 3D on |

The logic runs at 20 ticks per second, as in the original; the renderer interpolates between ticks.

## Requirements

On the console:
- a 3DS with the Homebrew Launcher (Luma3DS);
- the DSP firmware: if `sdmc:/3ds/dspfirm.cdc` does not exist, the game extracts it from the console itself on the
  first run and says so on the bottom screen.

On the PC: Windows, devkitPro, Python 3 and your own copy of the game (see [How to build](#how-to-build)).

The ROMs (`.32x`, any file name; the build recognizes them by their MD5):
- **Virtua Racing Deluxe (USA)**, MD5 `72b1ad0f949f68da7d0a6339ecd51a3f`: required.
- **Virtua Racing Deluxe (Japan)**, MD5 `08cae0a96d9ee07001c6e1c247d407c6`: optional. It adds the SEGA logo with its
  jingle, the Japanese Bay Bridge sky, the Acropolis cows and the Highland tractor, signs and strips. Without it, the
  logo (silent) and the sky come from the USA version and those details are left out.

## How to build

Quick start (Windows):

1. Install **devkitPro** (<https://github.com/devkitPro/installer/releases>) and tick **3DS Development**. Keep the
   default folder, `C:\devkitPro`.
2. Install **Python 3** from <https://www.python.org> (keep the "py launcher" option).
3. Optional, for sound: download **BizHawk** (<https://github.com/TASEmulators/BizHawk/releases>, the `win-x64`
   `.zip`). **Before extracting**, right-click the `.zip`, choose **Properties**, tick **Unblock** and click OK. Then
   extract it into a folder whose name starts with `BizHawk` inside this project folder (for example
   `BizHawk-win-x64`). Without BizHawk the game runs silent.
4. Put your ROM (and, if you have it, the Japanese one) in the `rom\` folder. If the folder is not there, create it or
   run `build3ds.bat` once and it is created.
5. Double-click `build3ds.bat` (in PowerShell, type `.\build3ds.bat`). The first time, it extracts the ROM data (a
   few seconds), records the sounds with BizHawk (about 2 minutes, in silence: BizHawk plays nothing on your speakers; a BizHawk
   window may flash) and builds the game
   (about 1 minute); later builds reuse what is already done. It ends with `Done: build\VirtuousSpeedway3D.3dsx`; if
   something is missing, it says what and stops. When opened with a double-click, the window waits for Enter before
   closing.
6. Copy `build\VirtuousSpeedway3D.3dsx` to `sdmc:/3ds/` on the SD card and open it from the Homebrew Launcher.

Optional, a CIA: with `cia = yes` in `build.ini` (see below), the build also makes `build\VirtuousSpeedway3D.cia`,
from the same game, icon and data. Install it with **FBI**; the game then shows up on the HOME Menu. The tools for it
(makerom and bannertool) come ready in `tools/bin`.

Warnings you can ignore (they do not affect the game):
- `Warning: end of file in comment`, from the shader step;
- `missing .note.GNU-stack section implies executable stack`, from the devkitARM linker.

Optional settings go in a `build.ini` file in the project folder (it stays out of git): copy `build.example.ini` to
`build.ini` and remove the `;` in front of the lines you want to change. For example, `devkitpro` if devkitPro is
somewhere else, `deploy` to copy the `.3dsx` (and the `.cia`) to your SD card after each build, `cia = yes` to also
build the `.cia`, or `pause` to choose whether the window waits for Enter at the end. All the settings are described
in `build.example.ini` and in [`Docs/02_Build.md`](Docs/02_Build.md).

The `rom/`, `extracted/` and `build/` folders and the generated `.3dsx` and `.cia` contain game content: **they are
for you only**, do not distribute them.

## Sound

In the original, sound is generated on the fly by the Mega Drive FM chip and the 32X PWM; there are no sound files in
the ROM. The port plays ready-made files, which come from two sources:

1. **Recorded from your ROM, at build time.** `tools/rom_sounds.py` opens the ROM in BizHawk, asks the game's own sound
   driver for each music track, effect, voice and engine step, records and trims it (`extracted/Sound`). The menu and
   replay music keep the original loop point. It takes about 2 minutes, only the first time.
2. **Your own, in the `sound/` folder.** Each file replaces the ROM one with the same name; for example, your own
   soundtrack in place of the ROM music. The names are those in `extracted/Sound` (or in the list in
   [`Docs/06_Sound.md`](Docs/06_Sound.md#sound-names-and-the-users-sound-folder)), as 16-bit WAV or MP3. MP3 files
   need **ffmpeg** (in the `PATH`, or the `ffmpeg` setting in `build.ini`); without it they are skipped with a
   warning. The engine is the exception: it always comes from the ROM recording.

With neither of them, the game runs without sound. The audio encoder comes ready in `tools/bin`: nothing else to
install.

## Controls

| Button | Race | Menus |
|---|---|---|
| Circle Pad / D-pad | steering | choose |
| A or Y | accelerate (remappable) | confirm |
| B | brake (remappable) | back |
| R / L | shift up / down (manual; remappable) | |
| X | change camera (remappable) | |
| START | pause menu | confirm; back in OPTIONS; start (in the logo and demo; A or Y too) |
| SELECT | video settings, while paused | same as START |
| L + R + B (B last) | statistics console on the bottom screen | statistics console on the bottom screen |

## Known issues

- Performance on the Old 3DS has not been measured.
- No multiplayer: the 2P option is disabled.
- The OPTIONS CONTROL screen (the Mega Drive buttons) was not ported: CONTROL SETTINGS (the 3DS buttons) takes its
  place.

## Documentation

The port notes are in [`Docs/`](Docs): overview (`01_Plan.md`), build and debugging
(`02_Build.md`), data (`03_Data.md`), rendering (`04_Render.md`), UI
(`05_UI.md`), sound (`06_Sound.md`) and flow and save (`07_Flow.md`).

## Legal

- Fan project, educational and non-commercial. The name VirtuousSpeedway3D belongs to the project, not to the game:
  the original game and its trademarks are not part of it.
- **Do not distribute** anything taken from the game: the ROM, the data converted from it (`extracted/`,
  `build/romfs`, including the sounds recorded from the ROM), the `.3dsx` and `.cia` you build (they embed that
  data), or screenshots, videos and sound captures of the game. That content belongs to SEGA, and this code's license
  does not apply to it. The same goes for your DSP firmware (`dspfirm.cdc`). The `.gitignore` blocks these files.
- No ROM, game image or game sound is in this repository. Each user converts the data from their own copy.
- SEGA, Virtua Racing and Mega Drive / 32X are trademarks of SEGA. Nintendo 3DS is a trademark of Nintendo. All
  original game content belongs to its owners. If you can, buy the game in its official releases.
- The game logic was written from the [sega-vr-disasm](https://github.com/matiaszanolli/sega-vr-disasm) disassembly
  (MIT license). [VirtuaRacingDeluxeEnhanced](https://github.com/PokaMilkTea/VirtuaRacingDeluxeEnhanced) was only
  consulted: none of its code is here.

## License

Copyright (C) 2026 VirtuousSpeedway3D contributors.

This project's code is free software, under the **GNU General Public License, version 3 or later**
(GPL-3.0-or-later; full text in [`LICENSE`](LICENSE)). You may use, study, modify and redistribute the code, including
in modified versions, as long as they remain under the GPL-3.0 with the source code available. There is no warranty
whatsoever.

The license covers only the code and the documents written for this project. It does not cover the original game,
the ROM, anything generated from it, or the sounds. Third-party components keep their own licenses, listed in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).

## How it was made

The code and the documentation were written with the help of an LLM (Claude, by Anthropic). The project did not start
from scratch: the architecture (scenes, screens and the flow between them, the save system, the two-screen handling)
follows the patterns of the author's earlier commercial 3DS projects, and the in-game key
script used for testing (`source/debug/InputScript`) comes from the author's Virtua3DS project. Those projects are not
public; only what is in this repository follows its license. The author also set the direction, made the decisions and
tested the game on hardware.

It was done in two phases. First the author wrote an earlier reimplementation of the game, with the logic rewritten in
C# from the disassembly; then this native port, with the logic translated from C# to C++ and verified against the C#
during development. The port also inherits that reimplementation's findings: the rendering adjustments (near-camera
clipping, depth bias, track layers, smooth sky, stereo depth), the OPTIONS pages, the pause menu and the remappable
controls.

## Credits

- Airrel: project author.
- [sega-vr-disasm](https://github.com/matiaszanolli/sega-vr-disasm): the disassembly and analysis of the game (MIT).
- [devkitPro](https://devkitpro.org): devkitARM, libctru and citro3d (zlib).
- [DSP1](https://github.com/zoogie/DSP1), by zoogie: the method for extracting the DSP firmware (MIT; the code here is
  different).
- [BizHawk](https://github.com/TASEmulators/BizHawk) (MIT): the emulator that records the ROM's sounds at build time.
  It is not part of the repository; each user downloads their own.
- [gc-dspadpcm-encode](https://github.com/jackoalan/gc-dspadpcm-encode), by Jack Andersen: the algorithm of the
  DSP-ADPCM encoder in `tools/dspadpcm` (public domain).
- [makerom](https://github.com/3DSGuy/Project_CTR) (Project_CTR), by 3DSGuy, applestash, Jakcron and others: builds the
  optional `.cia` (MIT; the prebuilt `.exe` is in `tools/bin`).
- [bannertool](https://github.com/diasurgical/bannertool), the diasurgical fork of Steveice10's bannertool: makes the
  `.cia` banner (MIT; the prebuilt `.exe` is in `tools/bin`).
- SEGA AM2 and SEGA: the original game.
