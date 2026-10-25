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
| Image/video loading (AVFoundation and ImageIO on macOS) | `Source/MediaSource.*`, `Source/MediaDecoders_*` |
| 3D model loading (OBJ/STL, glTF via [cgltf](https://github.com/jkuhlmann/cgltf), USD via ModelIO) | `Source/ModelLoader*`, `Source/ThirdParty/cgltf.h` |
| Editor: native visuals + web sidebar, pop-out window | `Source/PluginEditor.*` |
| Sidebar interface (HTML/CSS/JavaScript) | `Source/WebUI/` |

### The interface
The visuals on the left are native OpenGL. The sidebar on the right is a small web page
(JUCE 8's `WebBrowserComponent`, which uses Apple's WebKit on macOS) styled as a matte black
"device" panel. Its sliders and menus are linked to the plugin's parameters through JUCE's web
relays, so they follow DAW automation, MIDI and OSC live.

- **Search** (click the search slot or press `/`) finds any control by name, on any tab, and lets you adjust it right in the results. Press Esc to clear.
- **Scenes** are a deck of preview cards: click a card, use the arrows, or scroll over the deck to flip through.
- **Double-click a slider** to reset it to its default.
- To restyle the interface, edit `Source/WebUI/style.css`, or `index.html` and `app.js`, then rebuild. The files are embedded into the plugin, so nothing extra needs installing.

### Scenes, palettes and trails (MilkDrop-style)
- **Scene**: the base pattern. Kaleido Rings, Tunnel, Plasma, Starburst, Wave Ring, Scope (oscilloscope) and Julia (fractal).
- **Palette**: the colour scheme. Spectrum, Fire, Ocean, Neon, Toxic, Vapor, Sunset, Ice, Lava, Gold, Forest, Acid or Mono. Pick one from the swatches on the Visuals tab.
- **Trails / Echo Zoom / Echo Twist**: each frame keeps a faded copy of the last one, slightly zoomed and rotated. This is the classic MilkDrop smear. Turn Trails to 0 to switch it off.
- **Colour Cycle** slowly rotates through the palette; **Wave** draws the live waveform as a ring over any scene.
- **Random** (or the R key) gives a MilkDrop-style random preset: a new scene and palette, with the shape knobs shuffled.
- **Auto Cycle** changes the look every 1–32 bars, in time with your DAW's tempo (or with *Free BPM* in the standalone app). You choose whether it changes scenes, palettes, both, or everything. **Transition** sets how long the crossfade takes.

**Keyboard shortcuts:** these work in the sidebar, the visuals and the pop-out window; in a DAW, the host may keep some keys for itself.

| Key | Action |
|---|---|
| Space / → | Next scene |
| ← | Previous scene |
| ↑ / P | Next palette |
| ↓ | Previous palette |
| R | Random preset |
| F | Full screen (pop-out window) |

**Adding your own palette:** open `Source/Palettes.h` and add a line with a name and six hex colours. Rebuild, and it appears in the menu.

### Media mode: pictures and video
![Media mode with a kaleidoscope layer over the Starburst scene](docs/media.png)

Drag an image or video (or a [3D model](#3d-models)) onto the visuals, or use **Choose File...** on the **Media** tab.

**Dragging from the Photos app** loads the original, not Photos' small preview. Lumen asks Photos to export it into `~/Library/Application Support/Lumen/Imports`; *Importing the original...* shows while that happens, which can take a moment if the file is in iCloud. You can delete old files from that folder whenever you like.

- **Images:** PNG, JPEG, GIF, HEIC, TIFF, WebP. Photos are turned the right way up automatically.
- **Video:** MOV, MP4, M4V. Video plays muted and loops. **Video Speed** sets the playback rate, and you can modulate it like any other setting.
- **Rotate** fixes a picture that comes in sideways.
- **Mode:** *Media* shows the picture on its own. *Media + Scene* blends it over the current scene.

**Effect layers:** six layers process the picture from top to bottom. Each layer has:
- an **Effect** and an **Amount**;
- **React to**, which picks an audio cue;
- **Reaction**, which sets how far that cue pushes the amount (negative pulls it back).

The effects menu is grouped:

| Group | Effects |
|---|---|
| Motion | Zoom Pulse, Ripple, Swirl, Kaleidoscope, Mirror, Tile, Pixelate, Glitch, Shake |
| Lens | RGB Split, Edge Glow, Zoom Blur, Bloom, VHS |
| Colour | Hue Shift, Palette Map, Duotone, Posterize, Threshold, Halftone, Invert |
| Overlay | Scanlines, Film Grain, Vignette, Strobe, Light Leak, Scope (the live waveform drawn across the picture) |

Palette Map, Duotone and Edge Glow take their colours from the current palette. The Visuals tab's Zoom, Rotation, Warp, Trails, Echo and colour controls apply to the media as well.

The project stores the file's location, not the file itself. If you move or rename the file, load it again.

### 3D models
Drag a 3D model onto the visuals, or choose one on the **Media** tab.

- **Formats:** OBJ, STL, glTF and GLB, plus USD/USDZ (Apple's format, e.g. iPhone 3D scans) on macOS.
- **How it looks:** the model is drawn live in 3D and shaded with the current palette. Materials and textures in the file aren't used.
- **The model becomes the media picture,** so the effect layers, trails, Zoom/Rotation and *Media + Scene* blending all apply to it.
- **3D Model controls** appear on the Media tab while a model is loaded:
  - **Style:** Shaded, Wireframe, Points or X-Ray.
  - **Spin** (0.5 = still), **Size**, **Tilt** and **Wobble**. Wobble ripples the surface, harder with the bass.
  - These four are also mod-matrix destinations. New instances route the bass to Model Size, so the model pulses with the kick.
- **Large models** load in the background, up to 4 million triangles. Draco-compressed glTF isn't supported; re-export without compression.

![A 3D model in X-Ray style with Kaleidoscope and Bloom layers over a scene](docs/model.png)

### Cues
**Level, Low, Mid, High, Brightness** are smoothed by the Attack/Release settings.
**Onset** jumps to 1 on each transient and then decays; *Onset Sens* sets the threshold.
**Beat Ramp / Bar Ramp** are 0→1 sawtooth ramps locked to the host tempo. When the host
is stopped, or in the standalone app, they run at *Free BPM*.

### Sidechain
Enable the sidechain input in your DAW and choose *Sidechain* on the **Audio** tab. The visuals
then follow, say, the kick drum, while Lumen sits on another track.

### MIDI
1. Click the **MIDI Learn** button (top right of the sidebar) or *Start MIDI Learn* on the Control tab.
2. Click a slider, then move a control on your controller. Its CC number appears next to the slider name.
3. Right-click a slider while in learn mode to remove its mapping. The Control tab also lists every mapping.

Mappings are saved with the project or preset.
In the standalone app, choose your MIDI device under **Options → Audio/MIDI Settings**.
In a DAW, route MIDI to the plugin. In Ableton, send a MIDI track's output to the Lumen
device; in Logic, use the MIDI FX sidechain menu on the plugin header.

### OSC
Lumen listens on UDP port **9000** by default; you can change this on the **Control** tab.

```
/lumen/<paramID>       float 0..1      e.g. /lumen/zoom 0.8
/lumen/<paramID>/raw   float           e.g. /lumen/fallbackBpm/raw 128
```

The Control tab's *Addresses* list shows every parameter ID. Two more addresses control media:

```
/lumen/media/load    string   full path of an image, video or 3D model
/lumen/media/clear
```

If you run more than one instance, give each one its own port.

### Standalone with a laptop mic
Open the app. Under **Options → Audio/MIDI Settings**, pick the built-in microphone as
the input. macOS will ask for microphone permission the first time. The app never plays
the mic back to the speakers, so it can't feed back.

### Visuals
Double-click the visuals, or click the pop-out button (top right of the sidebar), to open them in their own window.
Double-click that window to go full screen, for example on a projector or second display.

## Roadmap ideas
- User scenes loaded from `.frag` files at runtime
- Saveable presets (scene + palette + knobs) with a preset browser
- Send cues out over OSC, and video over Syphon, to Resolume, TouchDesigner or OBS
- A Metal renderer (Apple has deprecated OpenGL on macOS; it still works, including on Apple Silicon)
- MIDI notes as triggers, plus 14-bit CC support
