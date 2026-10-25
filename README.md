# Lumen

Audio-reactive visualizer for macOS. Ships as a **VST3**, an **AU** and a **standalone app**.
It passes audio through untouched. It analyses the sound and uses the results as cues
to drive GLSL visuals. Every parameter can be automated by the DAW, mapped to MIDI CCs,
or controlled over OSC.

![Lumen](docs/screenshot.png)

## Build (macOS)

Requirements: Xcode command line tools and CMake 3.22 or later (`brew install cmake`).

```sh
cmake -B build -G Xcode          # or: -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

JUCE 8.0.10 is downloaded automatically. If you'd rather use a local copy, clone it into `./JUCE`.
The build installs the plugins into `~/Library/Audio/Plug-Ins/{VST3,Components}`.
The standalone app is in `build/Lumen_artefacts/Release/Standalone/Lumen.app`.

> Logic Pro only loads AUs. Ableton, Bitwig, Reaper and others can use the VST3.

## How it works

```
audio thread ──► lock-free FIFO ──► analyser thread ──► cues (0..1) ──► mod matrix ──► OpenGL shader
     │                                                                     ▲
     └─ MIDI CC (learned) ─────────────► parameters ◄── OSC (UDP) ◄────────┘ (also DAW automation)
```

| Part | File |
|---|---|
| Parameters (all automatable) | `Source/Parameters.h` |
| Analysis: level, low/mid/high bands, onsets, spectral brightness, beat and bar ramps | `Source/AudioAnalyzer.*` |
| Pass-through processor, sidechain, state | `Source/PluginProcessor.*` |
| MIDI learn | `Source/MidiLearn.*` |
| OSC receiver | `Source/OscController.*` |
| Shader renderer | `Source/VisualizerComponent.*` |
| UI: knobs, mod matrix, MIDI/OSC tab, meters, pop-out window | `Source/PluginEditor.*` |

### Scenes, palettes and trails (MilkDrop-style)
- **Scene**: the base pattern. Kaleido Rings, Tunnel, Plasma, Starburst, Wave Ring, Scope (oscilloscope) and Julia (fractal).
- **Palette**: the colour scheme. Spectrum, Fire, Ocean, Neon, Toxic, Vapor, Sunset, Ice, Lava, Gold, Forest, Acid or Mono. The colour strip in the header previews it; click the strip for the next palette.
- **Trails / Echo Zoom / Echo Twist**: each frame keeps a faded copy of the last one, slightly zoomed and rotated. This is the classic MilkDrop smear. Turn Trails to 0 to switch it off.
- **Colour Cycle** slowly rotates through the palette; **Wave** draws the live waveform as a ring over any scene.
- **Random** (or the R key) gives a MilkDrop-style random preset: a new scene and palette, with the shape knobs shuffled.
- **Auto Cycle** changes the look every 1–32 bars, in time with your DAW's tempo (or with *Free BPM* in the standalone app). You choose whether it changes scenes, palettes, both, or everything. **Transition** sets how long the crossfade takes.

**Keyboard shortcuts:** these work in the pop-out window and the standalone app; in a DAW, the host may keep some keys for itself.

| Key | Action |
|---|---|
| Space / → | Next scene |
| ← | Previous scene |
| ↑ / P | Next palette |
| ↓ | Previous palette |
| R | Random preset |
| F | Full screen (pop-out window) |

**Adding your own palette:** open `Source/Palettes.h` and add a line with a name and six hex colours. Rebuild, and it appears in the menu.

### Cues
**Level, Low, Mid, High, Brightness** are smoothed by the Attack/Release settings.
**Onset** jumps to 1 on each transient and then decays; *Onset Sens* sets the threshold.
**Beat Ramp / Bar Ramp** are 0→1 sawtooth ramps locked to the host tempo. When the host
is stopped, or in the standalone app, they run at *Free BPM*.

### Sidechain
Enable the sidechain input in your DAW and set **Analyse** to *Sidechain*. The visuals
then follow, say, the kick drum, while Lumen sits on another track.

### MIDI
1. Click **MIDI Learn**, click a knob, then move a control on your controller.
2. Right-click a knob while in learn mode to remove its mapping.

Mappings are saved with the project or preset.
In the standalone app, choose your MIDI device under **Options → Audio/MIDI Settings**.
In a DAW, route MIDI to the plugin. In Ableton, send a MIDI track's output to the Lumen
device; in Logic, use the MIDI FX sidechain menu on the plugin header.

### OSC
Lumen listens on UDP port **9000** by default; you can change this in the *MIDI / OSC* tab.

```
/lumen/<paramID>       float 0..1      e.g. /lumen/zoom 0.8
/lumen/<paramID>/raw   float           e.g. /lumen/fallbackBpm/raw 128
```

The *MIDI / OSC* tab lists every parameter ID. If you run more than one instance, give
each one its own port.

### Standalone with a laptop mic
Open the app. Under **Options → Audio/MIDI Settings**, pick the built-in microphone as
the input. macOS will ask for microphone permission the first time. The app never plays
the mic back to the speakers, so it can't feed back.

### Visuals
Double-click the view, or press **Pop Out**, to open the visuals in their own window.
Double-click that window to go full screen, for example on a projector or second display.

## Roadmap ideas
- User scenes loaded from `.frag` files at runtime
- Saveable presets (scene + palette + knobs) with a preset browser
- Send cues out over OSC, and video over Syphon, to Resolume, TouchDesigner or OBS
- A Metal renderer (Apple has deprecated OpenGL on macOS; it still works, including on Apple Silicon)
- MIDI notes as triggers, plus 14-bit CC support
