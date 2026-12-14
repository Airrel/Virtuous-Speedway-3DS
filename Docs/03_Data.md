# Data

Python converters (`tools/`) turn the data extracted from the ROM (`extracted/`, from `tools/extractor.py`) and the
sounds into binary formats ready for the 3DS, in `build/romfs`. The folders are those of `tools/vrpaths.py`
(`02_Build.md`, "Settings"). The content is derived from the ROM: it stays only in the build folder, never in the source
code. `build3ds.bat` runs everything through `tools/make_romfs.py`, and each converter redoes only what
changed (`--force` redoes everything).

| Converter | Input | Output in the romfs | Reader on the 3DS |
|---|---|---|---|
| `convert_models.py` | the extracted OBJ files (`Models/**`, `Tracks/<track>/<track>.obj`) | `models/**.vrm`, `tracks/<track>/Track.vrm`, `models/index.txt` | `source/assets/ModelFile` |
| `convert_textures.py` | the extracted PNG files (palettes, skies, UI; not the `Previews`) | `models/**/Palette.t3x`, `tracks/<track>/*.t3x`, `ui/*.t3x`, `textures.txt` | `source/assets/TextureFile` |
| `convert_sounds.py` | the WAVs recorded from the ROM (`extracted/Sound`) and your `sound/` folder (WAV/MP3) | `sound/**.vrs`, `sound/index.txt` | `source/assets/SoundFile` |

`make_romfs.py` also packs the physics tables, the car corners, each track's collision and segment data, the car
assembly (`pack_cars.py`), the UI layouts (`pack_ui.py`), the pit crew animation (`pack_pit_crew.py`) and the 32X
engine loops (`engine_loops.py`).

## Check

The self-test (`02_Build.md`) writes an FNV-1a hash of each romfs file as loaded on the 3DS; no PC comparison script is
shipped.

## Models (.vrm)

The mesh layout (imported normals, no compression, scale 1):
- one **group** per OBJ `g` (blocks of 4 × 4 cells on the tracks, parts on the cars);
- 3 **submeshes** per group, in the order opaque, transparent and unlit (`VR_Opaque`, `VR_Transparent`, `VR_Unlit`);
- one vertex per OBJ (position, uv, normal) combination, within the group (flat shading: each face has its own
  vertices);
- **game space**: OBJ x negated (position and normal), y and z as they are. It is the original's space (x to the right,
  y up, z forward, left-handed);
- triangles in **OBJ order**, which is the original's order: seen from the front, **clockwise** in the left-handed
  space;
- `palette` = OBJ uv.x: palette index of the face's tone 0, **+ 256 = unlit polygon**. The light step (−4..+3) is
  computed in the vertex shader (`04_Render.md`).

Format (little-endian):

```
header (16 bytes):    "VRMD", u16 version (1), u16 groups, u32 vertices, u32 indices
groups × 88 bytes:    char name[32], float min[3], max[3] (box in game space),
                      u32 first vertex, u32 vertices,
                      u32 first index[3], u32 indices[3]   (opaque, transparent, unlit)
vertices × 28 bytes:  float x, y, z, nx, ny, nz, palette
indices:              u16, relative to the group's first vertex (every group has < 65536 vertices)
```

Tracks (groups / vertices / triangles): Big Forest 24 / 18,868 / 9,609; Bay Bridge 23 / 21,418 / 11,232; Acropolis
25 / 24,329 / 11,724; Highland 21 / 19,773 / 11,056; Sand Park 38 / 19,320 / 9,262.

## Textures (.t3x)

devkitPro's `tex3ds`, without mipmaps and without compression. The format follows the PNG contents, without losing any
tone:

| Format | Which | Why |
|---|---|---|
| `rgba8` | every `Palette.png` (256 × 8) | the 0.5 alpha of the top half (transparent polygons) needs more than 1 bit |
| `rgba5551` | UI atlases and fonts with alpha 0/255 only | 32X colors have 5 bits per channel: the extractor writes `c × 255 / 31`, and the top 5 bits go back to `c` |
| `rgb565` | images without alpha (skies, backgrounds, logos) | same; the Mega Drive skies (3 bits) fit too |

`LoadTexture` sets nearest filtering and clamp; whatever repeats (sky, checkerboards) changes the wrap mode.

## Sounds (.vrs)

Sounds are stored as **DSP-ADPCM**, which the 3DS DSP plays directly:
- original rate, no resampling;
- effects, voices and engines in mono; music in stereo. WAV files keep their own channel count; MP3 files under
  `sound/Pitchables/` (the engines) are decoded as mono, all other MP3s as stereo.

Sources, in order:
1. `extracted/Sound`: the sounds recorded from your ROM by `tools/rom_sounds.py` (44.1 kHz WAV, with the music loop
   points in `loops.txt`; `06_Sound.md`);
2. your `sound/` folder, whose files replace the ROM ones with the same name (without the extension).

Without either, the converter warns and the game runs silent.

The encoder is `tools/dspadpcm/dspadpcm.cpp`. It comes prebuilt as `tools/bin/dspadpcm.exe`, with the SHA-256 of the
source it was compiled from in `tools/bin/dspadpcm.sha256`. `convert_sounds.py` uses `build/tools/dspadpcm.exe` if it
is newer than the source, else the prebuilt one if the hash matches, and only otherwise compiles the source with
`tools/build_tools.bat` (MSVC, into `build/tools`; see `02_Build.md`, "The sound encoder").
The algorithm is the standard DSPADPCM one: 8 coefficient pairs per channel and frames of 14 samples in 8 bytes. With
`--verify`, the script decodes each `.vrs` of up to 20 s back and measures the signal-to-noise ratio against the input
PCM (the check decoder is pure Python). Pure tones (such as the start lights) score low with any ADPCM.

Names: the path relative to the sound folder, with spaces replaced by `_` (make does not accept spaces), for example
`SFX/3 BRAKE.wav` → `sound/SFX/3_BRAKE.vrs`.

Format (little-endian):

```
header (24 bytes):     "VRSN", u16 version (1 or 2), u16 channels, u32 rate, u32 samples, u32 loop, u32 bytes per channel
2 channels × 40 bytes: s16 coefficients[16], u16 predictor/scale of the 1st frame, s16 history 0, s16 history 1, u16 0
(version 2) 2 × 6 bytes: the state at the loop point: u16 predictor/scale, s16 history 0, s16 history 1
data of each channel:  each one starting 32-byte aligned from the start of the file (same position in both versions)
```

- Version 1: loop is 0 and the player decides (the engines loop; menu music goes back to the start).
- Version 2 (the looping music recorded from the ROM): loop is the sample at the loop point, a multiple of 14 (the start
  of an ADPCM frame). `MusicStream` jumps back to it with the stored state.

`Sound::Load` accepts both versions. `dspadpcm` writes version 2 when it receives a loop point greater than 1 in place
of the 0/1 loop flag.

### MP3

MP3 files in `sound/` (for example a soundtrack or engine sounds) are decoded with ffmpeg: the one named by
the `ffmpeg` setting of `build.ini`, or `ffmpeg` from the PATH. Without it, the MP3s are left out with a warning. The
rate is the MP3's own.

A full MP3 soundtrack is large (a 6-minute stereo track takes about 18 MB as DSP-ADPCM), so music is never loaded whole:
`vraudio::MusicStream` reads it from the romfs in chunks (`06_Sound.md`).
