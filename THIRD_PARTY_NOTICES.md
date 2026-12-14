# Third-party notices

VirtuousSpeedway3D is distributed under the GPL-3.0-or-later (`LICENSE`). The parts below come from other projects, or
were written from them, and keep their licenses. All of them are compatible with the GPL-3.0.

## sega-vr-disasm — MIT

<https://github.com/matiaszanolli/sega-vr-disasm>

The game logic (`source/sim`, translated to C++ from the author's earlier C# reimplementation of the game) was written from this
disassembly and the analysis that comes with it, including the logic constants that appear in the code.

```
MIT License

Copyright (c) 2026 32X Playground Contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

The `sega-vr-disasm` license file then adds its own notice about the game content: their repository holds only tools
and analysis, and the game belongs to SEGA. The same applies here.

## libctru and citro3d — zlib

<https://github.com/devkitPro/libctru>, <https://github.com/devkitPro/citro3d>

Linked into the `.3dsx`. Their copyright notices and the zlib license text are in their repositories.

## gc-dspadpcm-encode — public domain

<https://github.com/jackoalan/gc-dspadpcm-encode>, by Jack Andersen

The DSP-ADPCM encoder algorithm in `tools/dspadpcm` follows the form published by this project. The prebuilt
`tools/bin/dspadpcm.exe` is compiled from `tools/dspadpcm`: the algorithm is public domain, and the port's code around
it is under the project's license (GPL-3.0-or-later). It is a build tool and does not go into the `.3dsx`.

## makerom — MIT

<https://github.com/3DSGuy/Project_CTR>, by 3DSGuy, applestash, Jakcron and others

Builds the optional `.cia` (`cia = yes` in `build.ini`). The prebuilt `tools/bin/makerom.exe` (makerom v0.19.0) is
shipped in the repository, with its license text in `tools/bin/licenses/makerom-LICENSE.txt`. It is a build tool:
nothing of it goes into the `.3dsx` or the `.cia` besides the container format.

## bannertool — MIT

<https://github.com/diasurgical/bannertool> (the diasurgical fork of Steveice10's bannertool), copyright Steveice10

Makes the banner of the optional `.cia`. The prebuilt `tools/bin/bannertool.exe` (bannertool 1.2.0) is
shipped in the repository, with its license text in `tools/bin/licenses/bannertool-LICENSE.txt`. It is a build tool:
nothing of it goes into the `.3dsx` or the `.cia` besides the container format.

## DSP1 — MIT (method only)

<https://github.com/zoogie/DSP1>, by zoogie

`source/audio/DspFirmware.cpp` extracts the DSP firmware from the console itself using the same method as DSP1. The
code was written anew; nothing from DSP1 was copied.

## BizHawk — MIT (external tool)

<https://github.com/TASEmulators/BizHawk>

`tools/rom_sounds.py` runs the builder's own BizHawk to record the sounds of their ROM (with
`tools/record_sounds.lua`, written for this project). BizHawk is not part of this repository or of the `.3dsx`.

## Consulted only

VirtuaRacingDeluxeEnhanced (<https://github.com/PokaMilkTea/VirtuaRacingDeluxeEnhanced>; non-commercial, "all
rights reserved") was read as a reference. None of its code is in this project.
