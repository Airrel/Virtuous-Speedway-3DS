# Sound

The game plays its sound through libctru's `ndsp`. The sound driver (`source/audio/RaceSound`) reproduces the command
set of the original 68000 sound driver. The sounds themselves are not shipped: they are recorded from the user's own
ROM with the user's own BizHawk at build time, or taken from the user's `sound/` folder. Without either, the game runs
silent.

## Voices (`source/audio/AudioVoice`)

- `vraudio::Init` starts `ndsp` in stereo. It needs the DSP firmware (`sdmc:/3ds/dspfirm.cdc`); if the file is missing,
  the game extracts it from the console on the first run (section "DSP firmware"). If even that fails, the game runs
  silent and the statistics console (SELECT) shows "Som: sem o DSP (<reason>)" (Sound: no DSP).
- `Voice`: one DSP channel playing a mono `.vrs` sound from memory (DSP-ADPCM), once or looping. A loop is two buffers
  with the same data taking turns, each starting from the ADPCM state at the start (ndsp's own `looping` flag is not
  used). Pitch = sound rate × pitch factor, with polyphase interpolation. `Voice::SetLowPass` turns on the channel's
  biquad low-pass and reapplies it on each `Play` (because `ndspChnReset` clears it). Loops longer than 1 s get seek
  points (`vrassets::Sound::BuildSeekTable`: the ADPCM state every 1/32 of the sound, found by decoding it once at
  load), so `Voice::Play` can start at an offset and `Voice::Position` reports the DSP position.
- `MusicStream`: music read from the romfs in chunks, 4 buffers of 8 KiB per channel (14,336 samples, 0.33 s at
  44.1 kHz). Stereo uses two DSP channels (ndsp only plays ADPCM in mono), one on each side. Only the first buffer
  carries the initial ADPCM state; the others continue from the previous one. A reader thread (priority just above the
  game's, same core, waiting on a `LightEvent`) opens the file, fills the buffers and refills those the DSP has
  played: `Play` only records the request and wakes it, and `Update()` (every drawn frame) only wakes it, so starting a
  track never stalls the game frame. A `LightLock` protects the file, the buffers and the request. Looping tracks jump
  back to their loop point with the ADPCM state stored in the `.vrs` (section "Loop points").

DSP channels: 0 and 1 music, 2 to 5 engine, 6 effects, 7 the SEGA logo jingle (`LogoScene`).

## Driver (`source/audio/RaceSound`)

- **Music** $81..$9F on the music source; a new track cuts the previous one. Tracks in the `Menu` bank loop, and so
  does the replay music ($9A), as in the original driver; race and demo music plays once.
- **Effects** $B0..$D2, $A6 and $A7 on a single channel, with the priority from the ROM's table at $32B30: a new
  effect only plays if its priority is greater than or equal to the current one's; $C8 cuts. $F0..$FF stop everything.
- **Engine** $A0..$A2: one loop recorded from the 32X every $40 of the engine value (C8760), from $1A5E up to the
  car's limit (Stock Car 16 loops, Prototype 30, Formula 31). It plays the nearest loop with pitch = value ratio /
  loop ratio (at most 3), and switches loop over 4 frames (constant power) when the value passes the halfway point
  + 4. On a switch, `RaceSound::PlayLoop` starts the new loop at the same fraction of its cycle as the outgoing one
  (this matters for the long Prototype loops, section "Engine loops"). In tunnels ($AD..$AF, $AB) two more voices play
  the value 16 or 32 lower, each at 0.92. The four engine voices go through a 2nd-order Butterworth low-pass
  (`ndspChnIirBiquadSetParamsLowPassFilter`, Q = 1/√2) at `EngineLowPass` = 2500 Hz, standing in for the analog
  filter on the real console's output; set the constant to 0 to turn it off.
- **Base levels:** music 1, engine 0.45, effects 1. On top of them come the AUDIO SETTINGS volumes
  (`RaceSound::SetVolumes`): MASTER, ENGINE, MUSIC and SFX (effects and voices), each from 0 to 10; 10 is the base
  level, each step below takes off 3 dB and 0 mutes. MASTER multiplies the other three. `SetMusicLevel` scales the
  music for the menu fades; playing a new track restores full level.
- **Banks:** the demo bank has only music $9B and $9D (START); the race bank has the race sounds; the `Menu` bank has
  the menu music ($81, $8E, $8F, $92) and $A8 / $A9 (`SFX/14 DECIDE`, `SFX/13 SELECT`). A command outside the current
  bank is ignored. The engine loops are outside the banks and apply to all of them. `RaceSound::PlayTest` (the
  OPTIONS sound test) finds a sound in any bank.
- `FadeMusic` / `MusicFrame` fade the music at the end of the replay.

In the demo the game sends one `DemoDirector::SoundFrame` command per 60 Hz frame; in the race the sim's sound
mailbox (`SoundMailbox::SoundFrame`, `EngineFrame`, `SetEngine`) and `MusicFrame`. The pause stops all channels and
resumes them where they were (`SetPaused`); leaving the demo or the race stops everything.

Memory: the effects, voices and engine loops stay loaded in linear memory (the 30 Prototype loops alone take
~2.6 MB); music only uses its 64 KiB of stream buffers. The DSP does the mixing; the CPU only queues buffers.

## DSP firmware (`source/audio/DspFirmware`)

`ndsp` needs `sdmc:/3ds/dspfirm.cdc`, which cannot ship with the game (it belongs to Nintendo). Following the method
of DSP1 (zoogie/DSP1, MIT license; the code here is a rewrite), the game generates it on the first run, before
`vraudio::Init`:

1. If the file already exists (size > 0), there is nothing to do.
2. It reads the HOME Menu `.code` through `FSUSER_OpenFileDirectly` (archive 0x2345678A, NAND), trying the titles
   0004003000008F02, 8202, 9802, A102, A902 and B102 (the regions).
3. It decompresses it (backwards LZSS, the ExeFS format); if it is not compressed, it uses it as is.
4. It looks for "DSP1": the component starts 0x100 earlier (signature), its size is the u32 at +0x104, and the
   segments (up to 10, 0x30 bytes each from +0x120: offset, size, SHA-256) are verified. It prefers a candidate with
   correct hashes; with none, it accepts the first consistent one.
5. It writes `sdmc:/3ds/dspfirm.cdc.tmp` and renames it, so a half-written file is never left behind. The path is the
   shared one, so other homebrew can use the same file.

The extracted firmware is also handed to ndsp from memory (`ndspUseComponent`, masks 0xFF/0x7F as libctru uses for its
own file), so sound works in that run even if writing to the SD fails.

While extracting, the bottom screen says so for 3 s. The result stays on the statistics console (SELECT; some of its
strings are in Portuguese): "firmware do DSP extraido do console" (extracted), "... (hashes nao conferem)" (hashes
do not match), "firmware do DSP extraido, mas nao gravado no SD" (extracted but not written), "sem o Menu HOME para
extrair" (no HOME Menu to extract from) or "componente do DSP nao achado no Menu HOME" (DSP component not found).

Emulators with audio HLE, such as Azahar, need a `dspfirm.cdc` for `ndspInit` to pass but accept any file with that
name; their NAND has no system titles, so the extraction fails there and the game runs silent unless a file is
provided.

## Sounds from the ROM

The ROM has no ready-made sound files. The music, the FM effects and the engine come from a custom 68000 driver
(`$030000`–`$034200`) that drives the YM2612 and the SN76489 every frame, a small Z80 program plays DAC samples, and
the voices and the SEGA jingle are 32X PWM played by the SH2. Rather than emulating all of that on the 3DS (a YM2612
alone would cost a large share of an Old 3DS core), the build records the sounds from the user's ROM with the user's
BizHawk.

**`tools/rom_sounds.py` + `tools/record_sounds.lua`** (run by `make_romfs.py` before `convert_sounds.py`):

- BizHawk is found through the `bizhawk` setting of `build.ini` or a `BizHawk*` folder in the project (see
  `tools/vrpaths.py`); without it, the script warns and the build goes on without ROM sounds.
- EmuHawk runs in silence, with its own settings (`--config=build/tmp/bizhawk_config.ini`): sound off and volume 0
  (`SoundEnabled`, `SoundVolume`), since the recording comes from the dump, not the speakers; the recording is the
  same byte for byte. `LastWrittenFrom` carries the EmuHawk.exe version, so it
  does not ask about a mismatched config version. The user's own BizHawk `config.ini` is not touched. If EmuHawk does
  not finish in 15 minutes, it is closed and the build stops with a message.
- EmuHawk opens the USA ROM (found by MD5) with the audio dump on (`--dump-type=wave`, 44.1 kHz, 735 samples per
  frame). The Lua script only plays back a schedule (`build/tmp/rom_sounds_schedule.txt`): buttons and writes to the
  68000 RAM per frame.
- The schedule enters OPTIONS, which is silent (START, START, left, START; frame 1500), and writes each command into
  the driver's mailboxes, like the sound test: `C8A5` for music and the engine, `C8A4` for effects and voices,
  `C822 = $F0` to silence between them (60 frames of silence).
- The engine follows the value at `$FF8760` in OPTIONS too: the schedule steps it by `$40` with `$A2` / `$A0` / `$A1`,
  40 frames per step (320 on the Prototype, section "Engine loops").
- The whole recording is 86,604 frames (~24 min of game time) and takes ~110 s; cutting takes ~30 s.
- The SEGA logo jingle (`SFX/SEGALOGO`, the SH2 PWM at power-on) exists only in the Japanese ROM. When it is in
  `rom/`, a second short recording boots it with no input for 290 frames: the jingle runs from frame ~28 to ~250
  (~4 s) and the rest is silence, used as the resting level. It is cut like an effect but kept mono at the recorded
  level (only limited to a 32000 peak). Without the Japanese ROM there is no jingle and the logo is silent, as on the
  USA ROM.
- It is only redone when the script, the Lua, the ROM or the presence of the Japanese ROM change
  (`extracted/Sound/stamp.txt`). Options: `--force`, `--keep` (keeps the recordings in `build/tmp/rom_sounds.wav` and
  `build/tmp/rom_sounds_logo.wav`) and `--reuse` (cuts the kept recordings again).

The cutting:

- **Effects and voices:** mono. The rest level (DC) is taken from the end of the segment, already silenced (the PWM
  voices change the rest level, and the cut catches the new one). Cut from the first to the last sound (|x| > 48), with
  16-sample and 10 ms fades, and normalized to RMS 6500 with a limiter at 29200 (5 ms look-ahead, ~20 ms release),
  except the start lights (`$A6` / `$A7`), which keep the recording level. DECIDE (`$A8`) is cut at 0.172 s with a
  6 ms fade: the ROM's DECIDE has a quieter tail after the main 170 ms, which is dropped.
- **Music:** stereo, with a 5 Hz high-pass (a `$F0` that silences a track may leave the DAC at another level). Cut at
  the end of the sound, with a gain of up to 1.3 without exceeding 32000.
- **Looping tracks:** the tracks the driver repeats (Select `$81`, Name Entry `$92`, Replay `$9A`, Records `$8F`,
  Result `$8E`) have a period of a whole number of frames: 4123, 4337, 10547, 5114 and 4337 (68.7 s to 175.8 s),
  measured by energy per frame (the waveform does not repeat sample by sample, because the FM phase drifts). The file
  holds the intro and one period; the end crossfades over 2048 samples into the stretch just before the loop point,
  and the point (a multiple of 14 samples) goes into `extracted/Sound/loops.txt`.
- **Engine:** the raw steps go to `extracted/EngineSteps/steps_car<N>.wav/.txt`, which `tools/engine_loops.py` turns
  into loops.

### Loop points

The music `.vrs` (version 2, see `03_Data.md`) can carry a loop point: `tools/dspadpcm` receives the point and writes,
right after the two channels, the ADPCM state at it (predictor/scale and the last two samples). `MusicStream` jumps
back to the point with that state.

### Engine loops (`tools/engine_loops.py`)

Pure Python, run by `make_romfs.py`. It cuts one loop per `$40` step from the recorded steps, without filtering (the
low-pass runs on the DSP) and with a single gain (3.007) for all cars. Output: `build/romfs/sound/EngineLoops32X/
<Car>_<value>.vrs`. Formula and Stock Car use short loops (0.1–0.3 s), which match the original's spectrum within a
fraction of a dB.

The Prototype's timbre swirls slowly in the original (the low bands rise and fall ~3 dB over a cycle of ~2.7–3.3 s),
so a short loop would freeze one instant of it. Its loops cover a whole cycle (`slow_loop`):

- the recording stays 320 frames on each Prototype step;
- the length is the cycle that repeats best in the 3-band envelope (between 140 and 220 frames), and the start is the
  stretch where it repeats best;
- the end is a whole number of fundamental periods with the best seam, plus a 2048-sample transition;
- the loop is rotated to start at the peak of the low band, the same phase at every step.

Because the game starts the new loop at the same fraction of the cycle on each step change (section "Driver"),
accelerating does not keep replaying the start of the cycle.

### Sound names and the user's `sound/` folder

`tools/convert_sounds.py` reads `extracted/Sound` (the ROM recordings) first and then the user's `sound/` folder
(the `sound` setting of `build.ini`): each file there replaces the ROM one with the same name (without extension).
Changing the source redoes the `.vrs` (`build/romfs_sound_sources.txt`). Files are 16-bit WAV or MP3 (MP3 needs ffmpeg,
from the `ffmpeg` setting or the `PATH`); the original rate is kept, effects and voices are converted to mono and
music stays stereo.

| Folder | Files |
|---|---|
| `Music/OriginalSoundtrack/` | `01. Demonstration`, `02. Select BGM`, `03. Big Forest`, `04. Bay Bridge`, `05. Acropolis`, `06. Highland`, `07. Sand Park`, `08. Time Extend 1` to `12. Time Extend 5`, `13. Laps 1` to `17. Laps 5`, `18. Pit In`, `19. Pit Out`, `20. Get Goal`, `21. Name Entry`, `22. Replay`, `23. Records`, `24. Result`, `25. 2P Battle`, `26. Time Attack`, `27. Fastest Lap`, `28. Game Over` |
| `SFX/` | `0 PASSINGV8`, `1 PASSINGV10`, `2 PASSINGV12`, `3 BRAKE`, `4 ROADNOISE`, `5 BOUNDING`, `6 HITOBJECT1`, `7 HITOBJECT2`, `8 CRUSH`, `9 SLIP1`, `10 SLIP2`, `11 SPIN`, `12 PITWORK`, `13 SELECT`, `14 DECIDE`, `DEMOSTART`, `STARTLIGHT1`, `STARTLIGHT2` |
| `Voices/` | `0 TIMEBONUS`, `1 FINALLAP`, `2 CONGRATULATIONS`, `3 TITLELOGO`, `4 FASTESTLAP`, `5 GETGOAL`, `6 THREE`, `7 TWO`, `8 ONE`, `9 GO` |

`SFX/SEGALOGO` (the SEGA logo jingle) comes from the Japanese ROM recording and can be replaced through this folder
too. A sound whose source disappears (for example the jingle after removing the Japanese ROM) is also removed from the
romfs by `convert_sounds.py`. The engine loops cannot be replaced through this folder: they always come from the recordings
(`engine_loops.py`).
