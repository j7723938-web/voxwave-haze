# VoxWave Haze

Fills the quiet spots of a beat with living texture. Haze listens to your beat, finds the gaps and puts
grainy, irregular, moving sound into the background: vinyl, rain, tape, tiny pieces of the beat itself, or
your own sample. It steps back when the beat plays, gets out of the way of kick and snare and stays out of the
bass. One big knob does the job. VST3 and AU, for macOS and Windows. Part of the VoxWave plugin series.

![VoxWave Haze, dark mode](Assets/screenshot.png)

![VoxWave Haze, light mode](Assets/screenshot-light.png)

## Download

Get the latest build from **[GitHub Releases](https://github.com/j7723938-web/voxwave-haze/releases/latest)**.

| Platform | File | Copy to |
| --- | --- | --- |
| macOS (Intel and Apple Silicon) | `VoxWave-Haze-macOS.zip` | `.component` → `~/Library/Audio/Plug-Ins/Components`<br>`.vst3` → `~/Library/Audio/Plug-Ins/VST3` |
| Windows (64-bit) | `VoxWave-Haze-Windows.zip` | `.vst3` → `C:\Program Files\Common Files\VST3` |

In FL Studio, open *Options → Manage plugins* and click *Find installed plugins* after copying. Then load
VoxWave Haze on a mixer insert: the melody bus or the whole beat.

The builds are not signed or notarised yet. If macOS blocks the plugin, clear the quarantine flag once:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"VoxWave Haze.component"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"VoxWave Haze.vst3"
```

## Quick start

1. Put Haze on the melody bus or on the beat and press play. The texture needs a running transport.
2. Pick a preset and turn **FILL** until you miss the texture when it is gone, not until you notice it.
3. Press **SOLO** to hear what is being added. **BLEND** goes from your own beat (left) to the material (right).

## Signal flow

```
Input ─┬──────────────────────────────────────────── dry, untouched ──┐
       ├─ analysis: 4 band envelopes, onsets, loudness ──┐            │
       └─ ECHO grains ──┐                                │            │
          MATERIAL ─────┴ BLEND → SPACE → TONE + LOW CUT → WIDTH → gap gain → FILL → (+) → Output
```

The dry signal is never filtered, delayed or level-changed; with FILL at 0 % the output is bit-identical to the
input. The plugin has no latency.

## Controls

| Control | Range | Default | What it does |
| --- | --- | --- | --- |
| **FILL** | 0–100 % | 35 % | Level of the texture relative to the loudness of your beat: 35 % is about 30 dB below it, 100 % about 12 dB |
| **SOLO** | on/off | off | Texture only. Not part of presets |
| **BLEND** | 0–100 % | 50 % | ECHO (grains of your own beat) ↔ MATERIAL (synthesised noise and objects) |
| **DUCK** | 0–100 % | 60 % | How far the texture steps back while the beat plays, per band and on every kick and snare |
| **TONE** | −100…+100 | 0 | Dark ↔ bright |
| **SPACE** | 0–100 %, ON | 25 % | Tempo-synced delay and reverb, on the texture only |
| **WIDTH** | 0–150 % | 110 % | Stereo width of the texture; 0 % is mono |

The detail row shows four controls at a time. **DICE** rolls new settings for the open tab.

| Tab | Control | Range | Default | What it does |
| --- | --- | --- | --- | --- |
| ECHO | **SIZE** | 20–500 ms | 140 ms | Length of the grains |
| ECHO | **SCATTER** | 0–100 % | 50 % | Randomness of position, timing, pan and level; some grains play backwards |
| ECHO | **MEMORY** | 1 beat – 2 bars | 2 beats | How far back grains may come from |
| ECHO | **PITCH** | −12, 0, +12, MIX | 0 | Octave of the grains |
| MATERIAL | **TYPE** | see below | VINYL | The sound source |
| MATERIAL | **DENSITY** | 0–100 % | 50 % | How much is happening |
| MATERIAL | **MOVE** | 0–100 % | 40 % | Drift of level, tone and stereo position |
| MATERIAL | **AGE** | 0–100 % | 30 % | Clean to lo-fi: wow and flutter, softer highs, gentle saturation |
| SPACE | **MIX** | 0–100 % | 60 % | Delay ↔ reverb |
| SPACE | **SIZE** | 0–100 % | 45 % | Size and decay of the room |
| SPACE | **TIME** | 1/16 – 1/4D | 1/8D | Delay time, synced to the song |
| SPACE | **FEEDBACK** | 0–85 % | 35 % | Repeats of the delay |
| GAPS | **SENSE** | 0–100 % | 50 % | How easily a band counts as busy |
| GAPS | **RELEASE** | 50–800 ms | 220 ms | How quickly the texture comes back |
| GAPS | **LOW CUT** | 80–800 Hz | 220 Hz | Keeps the texture out of the bass |
| GAPS | **HOLD** | 1, 2, 4 bars, endless | 2 bars | How long the texture goes on after the beat has stopped |

**Materials:** VINYL, TAPE, RAIN, WIND, FIRE, ROOM, STATIC, CLOTH, SHAKER and METAL are synthesised live from random
events, so there are no recordings and no loops in the plugin. **USER** plays your own sample (WAV, AIFF, FLAC or
MP3, the first 60 seconds) in small pieces from random positions. Drop a file onto the window or use the button in
the MATERIAL tab. Samples are copied to the `Samples` folder next to the presets.

When you stop the transport, the texture fades out within 1.5 seconds, also in SOLO. Every instance keeps its own
random seed in the project, so exporting the same section twice gives the same texture.

## Presets

| Category | Presets |
| --- | --- |
| **Basics** | Clean Start, Barely There, Full Background, Own Echo, Only Material |
| **Trap & Drill** | Dark Trap, Drill Fog, 808 Breathing, Plug Sparkle, Rage Static, Night Drive |
| **Lo-Fi & Boom Bap** | Dusty Record, Worn Cassette, Rainy Window, Study Room, Campfire, Old Radio |
| **Melodic** | Behind the Keys, Guitar Dust, Octave Glitter, Backwards Memory, Soft R&B Air |
| **Movement** | Shaken Loose, Loose Change, Rustle, Echo Swarm, Dub Shadows |
| **Cinematic** | Empty Hall, Storm Outside, Deep Below, Broken Signal, Endless Haze |

Your own presets (SAVE and LOAD, `*.hazepreset`) are stored in `~/Library/Application Support/VoxWave/Haze/Presets` on
macOS and `%APPDATA%\VoxWave\Haze\Presets` on Windows.

## Building

Requires CMake 3.22+ and a C++17 compiler (Xcode on macOS, Visual Studio 2022 or later on Windows).
JUCE 8 is included as a submodule and is the only dependency.

```sh
git clone --recursive https://github.com/j7723938-web/voxwave-haze.git
cd voxwave-haze
cmake -B build
cmake --build build --config Release --parallel
```

The plugins end up in `build/VoxWaveHaze_artefacts/Release`. With `-DVOXWAVE_BUILD_TESTS=ON` you also get

- `VoxWaveHazeTests`, the automated tests (`--cpu` measures the load: about 3 % of one core on a 2019 MacBook Air at 48 kHz),
- `VoxWaveHazeRender <input.wav | beat> <preset | all> <directory>`, which writes the full mix, the texture alone and a
  picture with level curves and spectrograms.

`-DVOXWAVE_BUILD_SNAPSHOT=ON` builds `VoxWaveHazeSnapshot`, which renders the screenshots above.

## License

The source code in this repository is released under the [MIT License](LICENSE). JUCE is licensed
separately under the AGPLv3 or a commercial JUCE licence, which also applies to binaries built with it.

---

Made by VoxWave
