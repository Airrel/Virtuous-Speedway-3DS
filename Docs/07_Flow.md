# Flow and save

A game manager switches scenes, each scene has its own controller, a save system keeps the player's data, and a
shared rig handles the two screens. The structure follows the author's earlier 3DS projects; the
behaviour of OPTIONS, the pause menu, the bindings and the volumes is inherited from the author's
earlier C# reimplementation.

Loading screen: the Loading scene only comes before heavy scenes (the race and the replay); the logo, the demo, the menu
and the Records scene come in directly.

## Scenes (`source/flow`)

- `Game.h/.cpp`: the game manager and what the scenes share. `Game` holds the renderer, the sprites, the demo and race
  2D, the sound and the tables; the timing (`logicPerDraw`, `fps`); the statistics console (L+R+B, B last, on any
  screen: `ToggleStats`, which drops that B so that it does not also go back); the `DemoRotation` (`demoTrack`, `demoCar`, `sceneryTimer`); the `RaceSelection` (`raceTrack`,
  `raceCar`, `manualGearbox`); the last choices of each mode (`savedCar`, `savedManual`, `savedTrack`), which CAR /
  COURSE SELECT return to; what Loading loads (`afterLoading`, `raceAssets`); the save; the records; and the replay
  tape. Each scene is a `Run*(Game&)` function that runs until it exits and returns the next one (`SceneId`); `main.cpp`
  only initializes and calls the current one.
- `LogoScene.cpp`: 50 black frames, the `SFX/SEGALOGO` jingle at frame 25 (DSP channel 7), then one tick every 3
  frames: Clear, Delay, Wipe (the logo images of `ui/SegaLogo`, 27 with the Japanese ROM, 16 with the USA one; START,
  A or Y skip to the last one), Hold (40 ticks), Fade (9 steps, colour × 8/8 .. 0/8). Then the current demo.
- `DemoScene.cpp`: the track and car from the `DemoRotation` (gearbox and parameters always the Formula's), with C8E2
  carried from the previous demo. START, A or Y go to `DemoDirector::Tick`: the bars close with the logo, $9D plays
  and, with `Demo.Finished = 2`, the game goes to the menu. At the end of the script (`Finished = 1`) the rotation moves
  to the next track (after all 5, to the next car) and goes back to the logo. The version label shows in the
  bottom-left corner of the bottom screen.
- `LoadingScene.cpp`: "LOADING" in the yellow SH2 demo font (`ui/DemoOverlay`) in the bottom-left corner of the top
  screen, 8 pixels from the edges, with one yellow dot per block of progress ("LOADING...."); the bottom screen is
  black. It loads the race in 20 blocks (the track files: 6; models and textures: 17; the map: 20) and then waits one
  full second.
- `RaceScene.cpp`: the race, the Time Attack and the replay, with what Loading loaded and the `RaceSelection`
  choices; it frees everything on exit.
- `MenuScene.cpp`: MODE SELECT, CAR SELECT, COURSE SELECT, the Time Attack COURSE SELECT, OPTIONS and RECORDS.
- `RecordsScene.cpp`: NAME ENTRY, RESULT and TA RESULT after the race.

## MenuRig (`source/flow/MenuRig`)

The dual-screen rig shared by the Menu and Records scenes: the checkerboard on both screens, the model spinning on the
top screen (SH2 projection, the `ui/ModeSelect` light) and the fades. `MenuPad` (same file) reads the buttons into the
`NameEntry` bits (D-pad, A, B, Y = C, START) and the Circle Pad as up/down.

## Menu (`MenuScene.cpp`)

A `Menu` class with the menu controller's flow and the screens' controllers. Everything it loads (the
`ui/ModeSelect|CarSelect|CourseSelect|TimeAttackCourse|Options|Rankings` layouts, the atlases, the `ui/ModeSelectBack`
checkerboard, the models in `models/ModeSelect|CarSelect|CourseSelect`) exists only while the scene runs. It exits to
Loading (race), to the Records scene, or to the logo (B or L+R+B in MODE SELECT).

- **Flow:** fade in and fade out per screen (black by alpha on both screens; 32 / 20 / 30 frames), the input held
  until the last frame of the screen's cycle (3 / 2 / 3 frames; START, A or C select), the model heading ($80 per
  cycle, interpolated within the cycle, carried from one screen to the next), the sounds $A9 (cursor) and $A8 (select)
  and music $81 fading out with the scene's exit fade. Coming back from a screen without the menu music restarts it.
- **Top screen:** the checkerboard (`backScroll` 4, 25% of the width extra on each side, on a plane 32 units from the
  back camera, with the 3D offset) and the chosen model, `T · Rx(-x) · Ry(-heading) · Rz(-z)`, in a camera with the
  SH2 projection (`Renderer::SetOffCenterCamera`: focus 112, centre 160, 64, clip 16..304 × 16..128 scaled 2 times,
  near 0.1, far 64) and the menu 3D (0.2 / 3). The COURSE SELECT tracks are drawn at scale 0.7 and x position 0.8.
- **Light:** the palette shader has a `light` uniform (the direction in view space). The race uses (0, -1, 0); the menu
  uses the light from `ui/ModeSelect` (the camera sits at the origin without rotation, so view = world) and restores
  the race's on exit.
- **Bottom screen:** the checkerboard in whole pixels and the 2D at the `PixelGraphic` origin (x 0, line 8). The layout
  offsets are computed at load time: `CenterInFrame` in CAR SELECT (the car strip moves up 48 lines), `CourseZigzag` in
  COURSE SELECT (the times bar at line 36, the strip at 146 and the even tracks 50 higher) and `TimeAttackZigzag`. The
  times bar shows the ranking's 1st place and the best lap of the chosen car on the track.
- **SELECT** works as START in the logo, the demo, the menus and Records.
- **MODE SELECT:** Time Attack, RECORDS and OPTIONS are enabled. 2P is always greyed out (there is no multiplayer); the
  code that opens the RESULT of the recorded race from it remains.
- **Time Attack:** CAR SELECT with the mode 1 choices, then the Time Attack COURSE SELECT (`ui/TimeAttackCourse`,
  $88D4A4): cycle of 3, fades of 30, the tracks and the LAPS strip (5, 10, 15, 20, `Game::LapChoices`). Up/down change
  the row ($A9 only when it changes); both rows are always highlighted, with the frame of the active row moving. The
  models are those of COURSE SELECT.

### OPTIONS (`MenuScene.cpp` + `OptionsPanel.h/.cpp`, `ui/Options`)

- Timing: one pass every 2 frames, fades of 32 and the grey checkerboard `ui/OptionsBack` without scrolling on both
  screens. On the top screen, the Options model from MODE SELECT spins. The screen is silent: music $81 fades out during
  the fade in. The cursor blinks (on for 8 passes, off for 8). The version label shows in the bottom-left corner.
- The list has 8 items, one every 20 lines: LEVEL, B.G.M., S.E., VOICE, CONTROL SETTINGS, AUDIO SETTINGS, VIDEO
  SETTINGS and EXIT. The SETTINGS items are left-aligned (x 56) and open the pages; the ROM labels end at x 128 and the
  values start at x 136. The labels and bars that the ROM does not have are assembled by the extractor from the ROM's
  own letters (`options_volume`, `options_extra`). Text off the cursor is dimmed (140/255); the cursor's text is lit.
- Up/down move with wrap-around and stop whatever the sound test is playing. Left/right change LEVEL (3 values),
  B.G.M. (26), S.E. (13) and VOICE (10) with wrap-around.
- A or Y (C) decide: on B.G.M., S.E. or VOICE they play the sound test through the layout's commands (`bgmCommands` /
  `seCommands` / `voiceCommands`; `RaceSound::PlayTest`, music plays once); on a SETTINGS item they open its page; on
  EXIT they leave with $A8. B or START leave the list from any item, without sound. On exit, LEVEL goes to the save
  (`Flush`).
- On the pages: up/down move with wrap-around, A or Y choose, and B, START or the page's EXIT return to the list with
  the cursor on the page's item and write the save.

**AUDIO SETTINGS:** MASTER, ENGINE, MUSIC and SFX, from 0 to 10 on a bar of 10 "I" (the lit ones are the volume, the
others translucent). Changes apply immediately (the cursor beep already plays at the new volume). 10 is the normal
level, each step below takes off 3 dB and 0 mutes; MASTER multiplies the other three; ENGINE controls the engine
voices and SFX the effects and voices (see `06_Sound.md`).

**VIDEO SETTINGS** (lines 40, 64, 100, 124, 148 and 184): CAR LOD (default ON), SMOOTH SKY (default OFF), DEPTH OF
VIEW (0.0..1.0, default 0.2), DEPTH LEVEL (0.1..3.0, default 2.0), DEFAULT (resets the two 3D values) and EXIT.
Numbers use the time digits and the point. Changes apply immediately; the demo and the race read these settings when
they start.

**CONTROL SETTINGS:** ACCEL, BRAKE, SHIFT UP, SHIFT DOWN and VIEW, each with its button written in the SH2 font. A or Y
on an action blinks "PRESS BUTTON" and waits for A, B, X, Y, L, R, ZL or ZR (START cancels); a button already used by
another action is swapped with it. DEFAULT restores A, B, R, L and X. In the race, Y also accelerates while no action
uses it; left/right stay on the D-pad and Circle Pad; START and SELECT are reserved. The bindings only affect the
race; the menus and the pause keep their fixed buttons.

### RECORDS (`ui/Rankings`)

- One pass every 2 frames, fades of 20 and music $8F (looping). It always starts on Formula, Big Forest and the car
  type row. On the top screen spins the car of the chosen type, the one from CAR SELECT.
- Up/down change the row and left/right the value, with wrap-around.
- A held (or the Circle Pad up) scrolls the list up and Y (C) held (or down) scrolls it down: 8 passes of 2 lines per
  record, without reading input until the scroll finishes.
- B or START leave with $A8.
- The list shows 6 records clipped at line 128, with the header on top, and the car's FASTEST LAP on the track.

## Records scene (`RecordsScene.cpp`, `ui/Records`)

Comes in directly after the race (a light scene, without Loading). On the top screen, the car of `book.Type` (the one
from CAR SELECT) spins $80 every 2 frames.

- **NAME ENTRY** ($88FB98): only with `NewRecordFlags` (the player made the ranking or set the best lap), and not after
  the replay or 2P. Music $92, one pass every `NameEntry::PassFrames()` frames, `Pass(held << 8 | pressed)`, the sounds
  $A9 / $A8 and the `NameEntry` fades (mode 2 also lowers the music). At the end, `Game::SaveRecords` writes the
  records immediately.
- **RESULT** ($8909AE): music $8E, fades of 10, one pass per frame. With all 5 laps it asks INSTANT REPLAY ? YES NO
  (the cursor pulses 0..31, 16 atlas levels; B picks NO at once). YES with a tape goes to the replay through Loading
  (the book's track and the tape's car and gearbox in `raceTrack` / `raceCar` / `manualGearbox`); otherwise MODE
  SELECT.
- **TA RESULT** ($891142): one pass every 2 frames, no TOTAL and no question. Up/down held (or the Circle Pad) scroll
  the laps in the 5-line window (2 pixel lines × 8 passes, up to `ScrollLimit`), clipped with the `Quad`'s `clipTop` /
  `clipBottom`. Exiting opens the menu on the Time Attack COURSE SELECT (`Game::backToTimeAttackCourse`).

## Race, replay and pause (`RaceScene.cpp`)

- **Race:** each tick's pad goes to the tape (`Game::tape`, `InstantReplay::RecordInput`). At the end:
  `SaveReplayLaps`, `DiscardUnfinishedRace`, `RecordResult` and, with all 5 laps, the replay into the save
  (`Game::StoreReplay`, base64; replay version 2, with the Circle Pad). Then the Records scene. The save's LEVEL (0..2,
  `Game::Level()`) goes into `race.Difficulty`.
- **Time Attack:** `TimeAttackRules::Init` with the laps from the panel, without opponents or tape. At the end
  (`TimeAttack.Done`), the best laps go into the save and the game goes to TA RESULT.
- **Replay:** `race.Replay.Active`, `InstantReplay::Init`, music $9A (looping); `CountFrame` in place of the clock; only
  its music and the driver commands, without the engine. The input goes to the camera director (A/Y free, B the TV
  cameras, X the race views). `MusicFade` becomes `FadeMusic(48)`. The LEVEL is the recorded race's. At the end it goes
  to the Records scene without NAME ENTRY.
- **Pause** (`PauseMenu`): START opens it and pauses all sound. The bottom screen gets a black shadow (alpha 0.75) with
  CONTINUE and QUIT centred (lines 100 and 124). Up/down switch, A or Y choose, B or START continue. QUIT: a race goes
  back to the menu, a replay to RESULT. SELECT while paused opens VIDEO SETTINGS, applied at once while the race is
  visible (view and HUD 3D, sky, LoD). The frame that opens the pause reads no other input. After QUIT, the bottom screen keeps the dimmed pause menu
  until the next scene draws: the libctru console draws straight into the bottom screen's single-buffered framebuffer,
  so `Game::ClearConsole()`, called on entering MENU, RECORDS and the race, only clears it while the statistics
  console is shown (`showStats`); clearing it otherwise would blank the visible screen while the menu loads.

## Save (`source/flow/SaveSystem`, `source/flow/Settings.h`; `source/assets/Json`, a minimal JSON)

Two JSON files in `sdmc:/3ds/VirtuousSpeedway3D` (created if missing):

- `playerData.sav` (progress): `version`, the `contentProgress` label/value list, `lastScene`, `ranking` / `bestLaps` /
  `timeAttack` as lists of longs, and `replay` (the last race with all 5 laps: level, car, gearbox, track, laps and the
  tape in base64).
- `playerConfig.sav` (settings): `audioSettings` and `gameplaySettings`, both label/value lists.

| List | Key | Meaning | Default |
|---|---|---|---|
| audio | `MasterMix` | AUDIO SETTINGS MASTER, 0..100 | 100 |
| audio | `Engine` | ENGINE, 0..100 | 80 |
| audio | `Music` | MUSIC, 0..100 | 80 |
| audio | `SFX` | SFX (effects and voices), 0..100 | 80 |
| audio | `Master` | kept for compatibility, not used by any screen | 80 |
| gameplay | `Language` | not used | 0 |
| gameplay | `Level` | 0 EASY, 1 NORMAL, 2 HARD | 1 |
| gameplay | `VolumeOptions` | migration marker: below 2, `Music` and `SFX` are reset to 80 once | 2 |
| gameplay | `CarLod` | CAR LOD, 0/1 | 1 |
| gameplay | `SmoothSky` | SMOOTH SKY, 0/1 | 0 |
| gameplay | `StereoDepthOfView` | DEPTH OF VIEW in tenths, 0..10 | 2 |
| gameplay | `StereoDepthLevel` | DEPTH LEVEL in tenths, 1..30 (larger values read as 30) | 20 |
| gameplay | `BindButton0..4` | ACCEL, BRAKE, SHIFT UP, SHIFT DOWN, VIEW: 0 none, 1 A, 2 B, 3 X, 4 Y, 5 L, 6 R, 7 ZL, 8 ZR | A, B, R, L, X |

The audio volumes are stored 0..100 and shown in steps of 10 (rounded). The video and binding keys are read with their
default when absent and only written once changed.

- **Reading:** only once, on the first query. If the folder lacks a file (and its `.tmp`) and an older save folder
  (`sdmc:/3ds/VirtuaRacingDeluxe`) has it, it is copied over first through a `.tmp`; the old folder is left untouched and
  ignored afterwards. Unreadable JSON becomes a new save. Missing audio entries and `Language` / `Level` are filled
  with their defaults.
- **Writing:** only on `Flush`, and only what changed. Each file is first written whole to `.tmp` and only then replaces
  the real one (`remove` + `rename`). If power drops, the read finds the old file or, if it was already deleted, the
  complete `.tmp`; the `.tmp` of a failed write is deleted. A write failure does not crash the game: the data stays
  dirty and the statistics console (L+R+B) shows "save: FALHOU" (failed).
- **When:** `main.cpp` calls `Flush` on every scene change and on exit; OPTIONS and its pages write on exit;
  `Game::SaveRecords` and the replay store write immediately. An APT hook (`aptHook`) also calls `Flush` on
  `APTHOOK_ONSUSPEND` (HOME), `APTHOOK_ONSLEEP` (lid closed) and `APTHOOK_ONEXIT` (closing from the HOME Menu); libctru
  calls it from inside `aptMainLoop`, on the main thread between two frames, so no scene is in the middle of a write.
- **Records:** `Game::Records()` builds the record book the first time, with the ROM defaults and the saved records on
  top (`FromLongs` ignores a list of a different size). The demo overlay, the race, COURSE SELECT and RECORDS all use
  this book.

## Version label (`source/render/VersionLabel.h`)

"VER " plus the version number from the `VERSION` file, set at link time ("VER 0.8.1"), in a 3 × 5 font built in
code, light grey with a black shadow, 3 pixels from the bottom-left corner of the bottom screen, in the demo and in
OPTIONS.

## Key script

See `02_Build.md`, "In-game debugging aids".
