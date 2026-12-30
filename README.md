# Lumen

Audio-reactive visualizer for macOS. Ships as a **VST3**, an **AU** and a **standalone app**.
It passes audio through untouched. It analyses the sound and uses the results as cues
to drive GLSL visuals. Every parameter can be automated by the DAW, mapped to MIDI CCs,
or controlled over OSC.

![Lumen](docs/screenshot.png)

## Install (macOS)

1. Open the repository's **Releases** page on GitHub and the newest build (**Latest**), then
   download **Lumen-Installer.pkg**.
2. Double-click it and follow the installer (it asks for your Mac's password). It puts the
   VST3 and AU in `/Library/Audio/Plug-Ins` and the app in `/Applications`, and removes any
   older copies installed by hand in your own Library.
3. If macOS says it can't check the installer for malicious software, open **System Settings
   → Privacy & Security**, scroll down, click **Open Anyway** next to Lumen-Installer.pkg and
   enter your password. (Builds aren't signed by Apple yet; see the top of
   `.github/workflows/build-mac.yml` for what turns that on. Then this step goes away.)
4. In Ableton Live: **Settings → Plug-ins**, turn on **Use Audio Units v2** and/or **Use VST3
   Plug-in System Folders**, then **Rescan**. Lumen is under **Plug-ins → Lumen Audio**.

To update, install the newer package the same way. Each build stays on the Releases page
(the newest five are kept).

## Build (macOS)

Requirements: Xcode command line tools and CMake 3.22 or later (`brew install cmake`).

```sh
cmake -B build -G Xcode          # or: -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

If the visuals area shows "The visuals couldn't start on this computer", a shader didn't
compile on your Mac's graphics driver; the message underneath says why (please report it).
Developers can check every shader against the GLSL spec with `python3 tools/check_shaders.py`
(needs `brew install glslang`).

JUCE 8.0.10 is downloaded automatically. If you'd rather use a local copy, clone it into `./JUCE`.
[Syphon](https://github.com/Syphon/Syphon-Framework) is downloaded and compiled into the plugin too.
To build without it, add `-DLUMEN_SYPHON=OFF`. The `build-mac.command` script does this
automatically if Syphon fails to compile, and keeps the errors in `build-syphon.log`.
The build installs the plugins into `~/Library/Audio/Plug-Ins/{VST3,Components}`.
The standalone app is in `build/Lumen_artefacts/Release/Standalone/Lumen.app`.

> Logic Pro only loads AUs. Ableton, Bitwig, Reaper and others can use the VST3.

## How it works

```
audio thread ──► lock-free FIFO ──► analyser thread ──► audio cues (0..1) ──┐
                                                                           ├──► routes ──► OpenGL shader
                          LFOs, step sequencer, envelope, macros ──────────┘        ▲
                                                                                    │
MIDI CC (learned), OSC (UDP), DAW automation ──────────────► parameters ────────────┘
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
| Camera input (AVFoundation capture on macOS) | `Source/Camera_*` |
| Shared animation clock (preview and stage in step) | `Source/VisualClock.h` |
| 3D model loading (OBJ/STL, glTF via [cgltf](https://github.com/jkuhlmann/cgltf), USD via ModelIO) | `Source/ModelLoader*`, `Source/ThirdParty/cgltf.h` |
| Modulators: LFOs, step sequencer, envelope, macros | `Source/Modulators.*` |
| Particle Fluid simulation (GPU) | `Source/ParticleSystem.*` |
| Cymatics: standing-wave physics, and its height and reflection shaders | `Source/Cymatics.*`, `Source/CymaticsRenderer.*` |
| Cell Culture: the reaction-diffusion simulation and its microscope looks | `Source/CellCulture.*` |
| Presets (factory and user) | `Source/PresetManager.*` |
| Decoded-media cache for fast clip switching | `Source/MediaCache.*` |
| Syphon video output | `Source/SyphonOutput*` |
| Recording to movie files (AVAssetWriter on macOS) | `Source/VideoRecorder*` |
| Sending cues out over OSC | `Source/CueSender.*` |
| Editor: native visuals + web sidebar, pop-out window | `Source/PluginEditor.*` |
| Sidebar interface (HTML/CSS/JavaScript) | `Source/WebUI/` |

### The interface
The visuals on the left are native OpenGL. The sidebar on the right is a small web page
(JUCE 8's `WebBrowserComponent`, which uses Apple's WebKit on macOS) styled as a black "device" panel
on polished Black Tourmaline. Its sliders and menus are linked to the plugin's parameters through
JUCE's web relays, so they follow DAW automation, MIDI and OSC live. The stone is drawn in CSS
alone; `--stone` at the top of `Source/WebUI/style.css` sets how strongly it shows (0 is plain
black, 1 the strongest).

- **Search** (click the search slot or press `/`) finds any control by name, on any tab, and lets you adjust it right in the results. Press Esc to clear.
- **Scenes** are a deck of preview cards: click a card, use the arrows, or scroll over the deck to flip through. Below it, **all scenes** are shown as a grid (Patterns, 3D Worlds, Simulation): click any one to go straight to it. *Hide All Scenes* tucks the grid away. Keys **1-9** and **0** jump to the first ten scenes, in the sidebar, the visuals and the stage window.
- **Double-click a slider** to reset it to its default.
- **Modulation shows on the sliders.** When a modulator, an audio cue or a route is moving a setting, the groove of its slider lights up from where you set it to where it is right now, and a slim glowing marker rides the groove at the live value. The value readout turns blue while it's being moved. The knob stays where you put it.
- **Click a section heading** (Palettes, Shape, Colour, Echo...) to fold that section away, and again to bring it back. **Option-click** folds or unfolds every section on the tab.
- To restyle the interface, edit `Source/WebUI/style.css`, or `index.html` and `app.js`, then rebuild. The files are embedded into the plugin, so nothing extra needs installing.

### Scenes, palettes and trails (MilkDrop-style)
- **Scene**: the base pattern. Seven are flat, MilkDrop-style patterns: Kaleido Rings, Tunnel, Plasma, Starburst, Wave Ring, Scope (oscilloscope) and Julia (fractal). Six are real 3D worlds, lit and fogged, that the camera flies through, Particle Fluid is a live particle simulation, Cymatics is a dish of liquid on a speaker, and Cell Culture is living cells under a microscope (all below).
- **Palette**: the colour scheme. Spectrum, Fire, Ocean, Neon, Toxic, Vapor, Sunset, Ice, Lava, Gold, Forest, Acid or Mono. Pick one from the swatches on the Visuals tab.
- **Trails / Echo Zoom / Echo Twist**: each frame keeps a faded copy of the last one, slightly zoomed and rotated. This is the classic MilkDrop smear. Turn Trails to 0 to switch it off.
- **Colour Cycle** slowly rotates through the palette; **Wave** draws the live waveform as a ring over any scene.
- **Random** (or the R key) gives a MilkDrop-style random preset: a new scene and palette, with the shape knobs shuffled.
- **Auto Cycle** changes the look every 1–32 bars, in time with your DAW's tempo (or with *Free BPM* in the standalone app). You choose whether it changes scenes, palettes, both, or everything. **Transition** sets how long the crossfade takes.

**3D scenes.** These are raymarched: every pixel traces a ray into a 3D world, with lighting,
reflections and distance fog, all coloured by the current palette.

| Scene | What it is | What the music does |
|---|---|---|
| Orb Field | Flying through an endless lattice of glossy spheres | Bass swells the big orbs and lights some up; mids grow the rest |
| Metaballs | Liquid chrome blobs that merge and split, the camera circling them | Each blob follows a band: bass, mids, highs, level |
| Synth Terrain | Low over a neon-grid road between hills, toward a striped sun | Bass raises the hills and swells the sun |
| Gyroid Cave | Diving down a winding tunnel through an organic lattice, lit by a headlight | Bass thickens the walls and brightens the glowing veins |
| Fractal Sponge | Racing down an endless Menger-sponge corridor | Bass pulses the light |
| Equalizer City | Down a street between buildings with lit windows | Buildings rise with the bass (by the street), mids, then highs (further out); highs light more windows |

**Particle Fluid.** A particle simulation running on the graphics chip: 16 thousand to a
million particles that pull on each other, push apart where they crowd, and drift together
like a liquid. Its controls appear on the Visuals tab while it's the scene:

| Control | What it does |
|---|---|
| **Gravity** | How strongly the particles attract each other. Right of centre they gather into swirling blobs; left of centre they repel and spread into webs. |
| **Flow** | A swirling current that stirs them. Complexity sets how fine its swirls are. |
| **Viscosity** | How much each particle moves with its neighbours: high is thick and syrupy, low is loose sand. |
| **Size** | The glow of each particle. |
| **Audio Push** | How hard the music throws them: the bass breathes them outward, hits kick them, highs make them shimmer. |
| **Particles** | 16K, 65K, 262K or 1M. More looks richer but needs a faster Mac; lower it (or the render resolution) if it stutters. |

**Cymatics.** A thin layer of liquid (or a soap film) in a round, dark dish sitting on a
speaker. The sound sets its surface into standing waves whose shape follows the pitch, and
you see them the way you would in a real one: in how they bend the reflections of the lights
above. A flat, still surface shows each light as it is; waves ripple, split and kaleidoscope
it. Silence leaves the surface flat. Its controls appear on the Visuals tab while it's the
scene. The scene's Zoom and Rotation still apply, but the kaleidoscope and warp don't (a
dish doesn't fold).

- **Model:** *Membrane* rings like a drum skin, in rings and lobes (the circular membrane's Bessel modes: more rings and lobes for higher notes). *Faraday* is a shaken liquid, in a lattice of waves: **Symmetry** 2 gives squares, 3 hexagons, 4 and up quasicrystals. Its wavelength follows how real water waves behave at each pitch. *Blend* mixes the two by **Membrane / Faraday**.
- **Pitch from:** *Audio* follows the note playing into Lumen (one note at a time; chords and noise keep the last clear note), *MIDI* follows the last key held (and its velocity pushes the waves too, so it works without sound), *Manual* uses **Frequency**. The sidebar shows the pitch being read. Pitch changes morph: the new pattern builds over **Response Time** while the old one fades. 50 Hz to 2 kHz spans the simplest to the most detailed patterns; **Complexity** sets how detailed that is. **Harmonics** adds a pattern for each other note: with *MIDI*, the rest of a chord you hold; with *Audio*, the strongest notes and overtones in the sound (up to four). So a chord lays a second and third pattern over the first, and a rich sound makes a busier surface than a pure tone. At 0 only the main pitch counts.
- **Wave Height**, **Edge Damping** (calmer toward the rim), **Shimmer** (the surface breathing; the real thing moves too fast to see, so it's shown slowed down), **Rotation**, **Decay** (how long it takes to settle when the sound stops) and **Idle Motion** (a little movement in silence).
- **Surface:** **Reflectivity** (real water reflects only 2% looking straight down; raise it to see more of the lights), **Refraction** (the dish floor seen bent through the liquid), **Iridescence** (a soap film's rainbow colours, from the film's thickness), **Nodal Lines** (bright lines where the surface stays still, like sand on a Chladni plate), the liquid's colour, **Camera Tilt** (straight down to 40 degrees) and **Grain**. **Anti-aliasing** sends four rays through each pixel instead of one, which calms the shimmer of very busy patterns; it costs four times as much on the graphics chip, so leave it off if the picture stutters.
- **Lights:** up to four, each a Disc, Ring, Softbox, Strip, Window Grid, Polygon / Star, Concentric Rings or **Custom Image**, with its position, size, height, softness, colour (a hue, or white at a colour temperature) and intensity. A higher light warps more, as in a real dish: the same tilt of the surface swings its reflection further. **Motion** moves a light in a circle, a figure 8 or a wander, in time with the music; **Audio React** makes it brighten with the level and swell on hits. **Lighting** sets up all four at once: *Single Ring Light*, *Overhead Softbox*, *Window Grid*, *Twin Strips* or *RGB Trio*. **Blend** adds the lights together or screens them. A *Custom Image* light is a picture you choose (**Picture → Choose...**: a logo, text, a photo; bright on dark works best, and PNG transparency is kept): its brightness and colours are the light, tinted by the light's colour, fitted inside its Size, and read the right way round in the reflection. Softness blurs it. Every light set to Custom Image shows the same picture, which is saved with the project. Until you choose one (or after **×**), a built-in LUMEN wordmark stands in.
- **Light panel:** above the light tabs, the four lights seen from above, over the dish (the circle), each outlined in its own colour and shape, live: a light that's moving or pulsing moves and pulses there too. Drag a light to move it (hold Shift to snap), double-click one to centre it, and click one to show its settings below, which start with its shape, size, height, softness and intensity. The numbered dot is where a light is set; motion and routes carry it away from there. Lights that are off are drawn dashed.

Every Cymatics setting is a host parameter (automate it in Live, or map it), and the most
useful ones (Wave Height, the Membrane / Faraday mix, Refraction, Iridescence, Nodal Lines,
Camera Tilt, and each light's position, size and intensity) are route destinations too.
Four built-in presets start from it: *Faraday Dark Dish + Window Grid*, *Soap Film
Iridescent + Ring Light*, *Chladni Nodal Lines* and *Logo in the Ripples* (a Custom Image
light: sharp on a still surface, broken into ripples by the music; choose your own logo in
its Picture row).

**Cell Culture.** A living culture seen down a microscope. Cells grow, split in two when
they're big enough, crowd and push each other apart, and die back where the food runs out.
It's a real simulation of two chemicals reacting and spreading (the Gray-Scott
reaction-diffusion model), which behaves strikingly like cells. The music keeps it alive:
each hit drops new cells in, the bass feeds them and the level speeds them up. A spore lands
now and then on its own, so the dish never stays empty. Its controls appear on the Visuals
tab while it's the scene. Zoom, Rotation, the kaleidoscope and warp all apply: the dish
repeats seamlessly, so it fills the screen however it's turned.

| Control | What it does |
|---|---|
| **Behaviour** | What kind of life: *Dividing Cells* (round cells that split), *Coral* (branching growth), *Worms* (crawling strands), *Colonies* (dense crowds), *Pulses* (throbbing waves) or *Maze* (folding stripes). |
| **Microscope** | How it's seen: *Fluorescent* (glowing membranes and nuclei on black, in the palette's colours), *Relief* (grey and embossed, like a DIC microscope), *Stained Slide* (pink cells and purple nuclei, like a stained tissue slide) or *Palette* (the amount of life through the palette). |
| **Growth** | How fast life moves. |
| **Nutrients** | How much food: too little and the cells die back, too much and they fill the dish. |
| **Cell Size** | From about 25 cells across the screen to about 4. |
| **Drift** | A slow swirling current, like a cell's insides streaming. |
| **Sound** | How much the music joins in: new cells on hits, food from the bass, pace from the level. |
| **Glow** | Brightness. |
| **Eyepiece** | A round field of view, as down a real microscope. |
| **New Culture** | Starts a fresh dish. MIDI-learn *Cells New Culture* to put it on a pad. |

Growth, Nutrients, Cell Size, Drift, Sound and Glow are route destinations. Four built-in
presets start from it: *Living Cells*, *Stained Slide*, *Coral Mandala* and *Neon Worms*.

All five sliders can be routed from LFOs and audio cues: an LFO on Gravity makes the swarm
gather and burst in time with the music. Speed sets the pace; Kaleido, Zoom, Rotation and
Trails work as on any scene. Presets: Liquid Swarm, Particle Web, Particle Mandala.

The usual controls work in 3D: **Zoom** is the field of view, **Rotation** rolls the camera,
**Speed** is how fast you travel, **Complexity** adds detail (more blobs, hills, finer
lattices, deeper fractal), **Warp** twists space, and **Kaleido** folds the world itself
around the direction of travel, for a kaleidoscope with real depth (try it on Fractal Sponge).
Set Kaleido to 0 for the plain 3D view. The built-in presets Orb Flight, Liquid Chrome,
Outrun, Gyroid Dive, Menger Kaleido and Bass City show each one off.

3D scenes are much heavier on the graphics chip than the flat ones. If the frame rate drops,
lower the [render resolution](#stage-window-and-render-resolution) or Complexity.

**MilkDrop techniques.** Lumen borrows several of MilkDrop's signature behaviours, using the
same formulas as [projectM](https://github.com/projectM-visualizer/projectm), the open-source
reimplementation of MilkDrop (its warp mesh, video echo, filter and transition code):

- **Motion** (Visuals tab): MilkDrop's look comes from how each frame redraws the last one. *Zoom Curve* (MilkDrop's `zoomexp`) makes the middle and the edges zoom at different rates, for a fisheye tunnel. *Warp* adds MilkDrop's drifting warp field (four slowly changing sine waves) with its *Speed* and *Size*. *Stretch*, *Centre* (where zooming and turning pivot) and *Drift* (`dx`/`dy`) complete it. *Darken Centre* stamps a faint dark spot in the middle each frame so zooming doesn't burn a white hot-spot. The middle of each slider is neutral, so existing looks are unchanged until you use them.
- **Finish**: MilkDrop's composite stage, on the picture you see but not the trails. *Mirror Echo* blends in a zoomed copy, flipped horizontally, vertically or both (`video echo`). *Corner Tint* drifts the four corners through soft colours, exactly as MilkDrop shades its final image. The *Brighten* `1-(1-c)²`, *Darken* `c²`, *Solarize* `2c(1-c)` and *Invert* filters can be combined.
- **Transitions** (Auto Cycle): scene changes can *Crossfade*, grow as a *Circle*, *Sweep* across at a random angle, or dissolve through a fractal *Plasma* pattern; *Random* picks one each time. These are the patterns projectM uses between presets.
- **Big hits** (Auto Cycle, *Change every*): instead of every N bars, change on a strong bass hit, like the beat logic in classic presets (a fresh hit while the bass is near its recent peak, at most every two seconds).
- **Wave shape** (Echo): the waveform overlay can be a *Ring*, an oscilloscope *Line*, a *Double Line*, or a turning, petalled *Spiro*, after MilkDrop's wave modes.

Presets *Milk Flow*, *Mirror Burst* and *Solar Plasma* show these off.

**Keyboard shortcuts:** these work in the sidebar, the visuals and the pop-out window; in a DAW, the host may keep some keys for itself.

| Key | Action |
|---|---|
| Space / → | Next scene |
| ← | Previous scene |
| ↑ / P | Next palette |
| ↓ | Previous palette |
| R | Random preset |
| M | Mutate: a nearby variation of the current look |
| B | Blackout on / off |
| F | Full screen (pop-out window) |

**Adding your own palette:** open `Source/Palettes.h` and add a line with a name and six hex colours. Rebuild, and it appears in the menu.

### Media mode: pictures and video
![Media mode with a kaleidoscope layer over the Starburst scene](docs/media.png)

Drag an image or video (or a [3D model](#3d-models)) onto the visuals, or use **Choose File...** on the **Media** tab.

**Dragging from the Photos app** loads the original, not Photos' small preview. Lumen asks Photos to export it into `~/Library/Application Support/Lumen/Imports`; *Importing the original...* shows while that happens, which can take a moment if the file is in iCloud. You can delete old files from that folder whenever you like.

- **Images:** PNG, JPEG, GIF, HEIC, TIFF, WebP. Photos are turned the right way up automatically.
- **Video:** MOV, MP4, M4V. Video plays muted and loops. **Video Speed** sets the playback rate, and you can modulate it like any other setting. Videos bigger than 1440p (4K phone footage, say) are decoded at 1440p, which looks the same on screen and takes far less work each frame; the size shown on the Media tab is the decoded size.
- **Rotate** fixes a picture that comes in sideways.
- **Missing files:** if a project's picture, video, model, logo or shader has been moved, or is on a drive that isn't plugged in, Lumen says so and keeps its place in the project, even if you save again. Choose the file again to point to it, or put it back: pictures, videos, models and logos then load by themselves within a couple of seconds, and a shader the next time the project opens. **Remove** forgets it.
- **Mode:** *Media* shows the picture on its own. *Media + Scene* blends it over the current scene (see the media channel below).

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

Palette Map, Duotone and Edge Glow take their colours from the current palette.

**Media channel.** The media and the scene are separate channels: the Visuals tab's Zoom,
Rotation, Warp, Kaleido, Trails and colour controls only move the scene, and the media has
its own, on the Media tab:

| Control | What it does |
|---|---|
| **Blend over scene** | How the media sits on the scene in *Media + Scene* mode: Screen (the default; dark parts let the scene through), Add, Normal (covers it), Multiply, Difference or Lighten. |
| **Opacity** | How strongly it's blended. |
| **Zoom** | The middle fills the screen; left zooms out (to a quarter), right zooms in (to four times). |
| **Spin** | The middle is still (with a little leeway, so it can't creep); right turns clockwise, left anticlockwise, faster further out. Bringing it back to the middle stops the picture where it is. |
| **Recenter Picture** | Puts the picture back upright, centred and unzoomed (resets Zoom, Spin, Position and Warp). Also `/lumen/media/recenter` over OSC. |
| **Position X / Y** | Moves the picture around the screen. |
| **Warp, Trails** | The media's own wobble and smear, separate from the scene's. |
| **Brightness, Saturation** | The middle leaves the picture as it is. |
| **Scaling** | *Fill* covers the whole screen, cropping the picture's edges as needed (the default). *Fit* shows all of the picture. *Stretch* distorts it to the screen's shape. |
| **Around the picture** | What shows where the picture doesn't reach (with Fit, or when zoomed out or moved): the *Scene* (black in *Media* mode), *Mirror*ed or *Repeat*ed copies, or a *Blurred Copy*: the same picture enlarged, softened and dimmed behind it, the way TV shows vertical phone video. |
| **Auto-crop black bars** | On by default. Trims black bars baked into the file, such as a vertical phone video saved inside a landscape frame, so the real picture fills the screen. Lumen finds them from the video itself, and never crops further into a picture just because a scene goes dark. |

All of these can be routed from LFOs and audio cues on the Routes tab, like any setting.

The project stores the file's location, not the file itself. If you move or rename the file, load it again.

### Camera
The **Camera** menu on the **Media** tab puts a live camera on the media layer (or on
[Layer B](#layer-b)): the Mac's own camera, a USB camera, or an iPhone nearby through
Continuity Camera. The menu lists what's connected each time you open it. The camera goes
through the media channel like a video, so effect layers, trails, Luma Key and the rest all
apply. The project remembers which camera was on.

The first time, macOS asks whether the app Lumen runs in may use the camera. If you said no,
turn it on in **System Settings › Privacy & Security › Camera**, then choose the camera again.
A plug-in can only use the camera if its host app allows plug-ins to (by declaring what it's
for); if it doesn't, Lumen says so instead of trying, since macOS would otherwise quit the
host. The standalone Lumen app always can. One camera can be on one layer at a time.

### Layer B
**Layer B**, on the **Media** tab, mixes a second picture into the media: an image, a video or
a camera. *Choose File...*, pick a camera, or hold **Option** while dropping a file on the
visuals.

- **Blend:** *Normal* (with **Opacity** at half, a crossfade between A and B), *Add*, *Screen*, *Multiply*, *Overlay*, *Difference*, *Lighten*, *Darken*, or *Luma Key*, which shows only B's bright parts, such as a camera against a dark background.
- **Zoom** and **Position** move B within the picture. B fills the frame at Zoom 0.5, keeping its proportions.
- B is mixed in before the Media Channel's own Zoom, Spin, effect layers and trails, so those move both layers together.
- With only B loaded, B is the media picture. 3D models go on layer A.
- Opacity, Zoom and Position are settings like any other: route them, automate them, MIDI-learn them. B's file or camera is saved with the project, not in presets.

### 3D models
Drag a 3D model onto the visuals, or choose one on the **Media** tab.

- **Formats:** OBJ, STL, glTF and GLB, plus USD/USDZ (Apple's format, e.g. iPhone 3D scans) on macOS.
- **How it looks:** the model is drawn live in 3D. Pick a **Style**:
  - *Shaded*, *Wireframe*, *Points* and *X-Ray* colour it with the current palette.
  - *Original* uses the file's own colours: material colours, base-colour textures and vertex colours from OBJ (with its `.mtl` file and textures next to it), glTF/GLB and USDZ. Models that have their own colours switch to *Original* automatically when they load.
- **The model becomes the media picture,** so the effect layers, trails, Zoom/Rotation and *Media + Scene* blending all apply to it.
- **3D Model controls** appear on the Media tab while a model is loaded:
  - **Style:** Shaded, Wireframe, Points, X-Ray or Original.
  - **Spin** (0.5 = still), **Size**, **Tilt** and **Wobble**. Wobble ripples the surface, harder with the bass.
  - These four are also mod-matrix destinations. New instances route the bass to Model Size, so the model pulses with the kick.
- **Large models** load in the background, up to 4 million triangles. Draco-compressed glTF isn't supported; re-export without compression.

![A 3D model in X-Ray style with Kaleidoscope and Bloom layers over a scene](docs/model.png)

### Presets
The **Library** tab saves and recalls *looks*: the scene, palette, every slider, the
modulation routes, the effect layers and which custom shaders are loaded. Audio setup
(input gain, smoothing, onset sensitivity, Free BPM, sidechain) and clip playback aren't
part of a look, and neither is the media file; the clip list handles media.

The last five built-in presets are **starters** built on the custom shaders: *Glass Tunnel*,
*Spectrum Halo*, *Crystal Flight*, *Echo Bloom* and *Cell Glitch*. Presets saved before
shaders were kept in them leave the shader slots as they are. After them come four
[Cymatics](#scenes-palettes-and-trails-milkdrop-style) looks and four Cell Culture looks.

- Click a preset to load it, or step through with the arrows. **EDITED** means you've changed something since loading it.
- Type a name and press **Save**. Saving under an existing name of yours replaces it (the button says *Replace*). The built-in presets can't be overwritten.
- User presets are `.lumenpreset` files in `~/Library/Application Support/Lumen/Presets`, shared by every Lumen instance and DAW. **Show Folder** opens it in Finder; copy files in or out to share them.
- **MIDI Program Change** loads presets in list order (program 0 = the first preset).

### Clips
The clip list is a queue of images, videos and 3D models to switch between during a set.

- **Add Files...** (choose several at once), **Add Current** (the file showing on the Media tab), or drop several files onto the visuals at once.
- Click a clip to play it, drag clips to reorder them, use the arrows for next/previous.
- **Change every** switches to the next clip every 1–16 bars, in time with the DAW (or Free BPM). **Order** is *In Order* or *Random*.
- **MIDI notes** play clips: C1 (note 36) plays clip 1, C#1 clip 2, and so on.
- Images and models are decoded in advance and kept in memory, so switching between them is instant.
- The list is saved with the project, as file locations. A clip shows *Missing* if its file has moved.

### Logo and text overlays
For events and brands, the **Overlays** section on the **Output** tab puts a logo and a line
or two of text over the visuals. They're drawn into the picture itself, so they appear in the
stage window, Syphon and recordings, and only when you switch them on.

- **Logo:** *Choose...* a PNG (with a transparent background), SVG, JPEG, HEIC or TIFF. Choose its **Position** (any corner, edge or the centre), **Size**, **Opacity** and **Bass Pulse** (the logo swells with the kick).
- **Text:** type up to six lines, then pick a **Font** (any installed on your Mac), **Colour**, **Bold** and **Shadow** (keeps it readable over bright visuals), plus **Position**, **Size** and **Opacity**. Text on the left of the screen is left-aligned, on the right right-aligned.
- **Cues:** put a blank line between blocks of text (song titles, lyrics, shout-outs) and they show one at a time, each fading into the next. Step through them with **Prev** and **Next**, let **Next cue** move on every 1 to 16 bars, MIDI-learn the **Text Next Cue** setting to a pad, or send `/lumen/overlay/text/next` (also `/prev`, and `/cue 3` for the third).
- **Colour** can be the text's own, the palette's brightest colour (**Palette**), or a colour cycling through the palette (**Palette cycle**).
- **Motion** moves the text with the music, as far as **React** says: *Pulse* swells with the bass, *Bounce* jumps on each beat, *Wobble* sways, *Shake* jolts on hits, *Glitch* slices and splits on hits and snares, *Flicker* flickers with the highs.
- If the logo and text share a position, they stack neatly; if they'd overlap, the text moves clear of the logo.
- Each fades in and out over 0.4 seconds when switched.
- **Switching them during a show:** press **L** (logo) or **T** (text) on the visuals, MIDI-learn the switches and sliders like any other control, automate them in your DAW, or use OSC: `/lumen/logoShow 1`, `/lumen/textShow 0`, `/lumen/textSize 0.4`, and so on.
- Change the content over OSC too: `/lumen/overlay/text "Next: DJ Name"` (write `\n` for a new line) and `/lumen/overlay/logo "/path/to/logo.png"`.
- The overlay settings are saved with the project, not in presets, so changing looks never moves or hides a sponsor's logo.

### Recording
Click the red **record button** at the top of the sidebar, or **Record** on the **Output** tab,
to record the visuals to a movie. Click again to stop. Recordings go to `~/Movies/Lumen`;
**Show in Finder** opens the latest one.

- **What's recorded:** the visuals without the sidebar or on-screen messages, plus the audio passing through Lumen (in the standalone app, the microphone). Turn **Include audio** off for a silent movie.
- **Size:** *720p*, *1080p* or *4K* render the visuals at exactly that size (16:9), and the view shows them letterboxed while recording. *Window* records at the size of the visuals on screen; big windows are scaled down to fit 4K.
- **Format:** *H.264* (an `.mp4` that plays everywhere), *HEVC* (smaller files, same quality) or *ProRes 422* (a `.mov` for video editing; large files).
- **Keep the visuals on screen while recording.** Lumen records what it draws, and macOS stops drawing windows that are minimised or hidden. If the pop-out window is open, the recording comes from it.
- If your Mac can't keep up (4K on an older Mac, say), frames are skipped rather than slowing the visuals; the status says *dropping frames*. Try a smaller size or H.264.
- Over OSC: `/lumen/record/start`, `/lumen/record/stop` and `/lumen/record/toggle`.

### Sending cues to other apps
Lumen can send its audio analysis out over OSC, so Resolume, TouchDesigner, VDMX, Max or a
lighting controller can react to the same kick and snare. Turn on **Send over OSC** on the
**Output** tab and set the address and port the other app listens on (`127.0.0.1` means
this Mac; the default port is 9001). Lumen sends, 60 times a second:

```
/lumen/cue/level  /lumen/cue/low  /lumen/cue/mid  /lumen/cue/high
/lumen/cue/onset  /lumen/cue/brightness  /lumen/cue/beat  /lumen/cue/bar     float 0..1
/lumen/cues            all eight floats in one message, in that order
/lumen/trigger/onset   int 1, on each detected hit
/lumen/trigger/kick    int 1, on each kick (likewise /snare and /hat)
/lumen/trigger/beat    int, the beat in the bar (1, 2, 3, 4 in 4/4)
/lumen/trigger/bar     int, the bar number
```

In Resolume, use the OSC input's learn mode (Shortcuts → Edit OSC) and pick an address while
Lumen is sending. Don't point the cues at Lumen's own listening port (9000).

### Syphon video output
Lumen can send its visuals to other Mac apps as a [Syphon](https://syphon.info) source named
**Lumen**: Resolume, MadMapper, VDMX, Millumin, TouchDesigner, or OBS (with the Syphon plugin)
for streaming. The switch is on the **Output** tab and is on by default; the status shows
*Sending* when an app is receiving.

Frames are sent while the visuals are on screen, in the plugin window or the pop-out window,
so keep one of them open (it can be behind other windows). The pop-out window sends while
it's open. With several Lumen instances, each one is a separate Syphon source named Lumen.

### Cues
**Level, Low, Mid, High, Brightness** are smoothed by the Attack/Release settings.
**Onset** jumps to 1 on each transient and then decays; *Onset Sens* sets the threshold.
**Kick, Snare, Hat** do the same for each drum separately: the kick from the low thump
(40-130 Hz), the snare from its crack (1.5-6 kHz), the hat from its sizzle (7-16 kHz),
each weighed against the other bands so one drum doesn't set off another. When a hat and a
snare land together, the snare wins. *Onset Sens* sets their thresholds too. They have their
own meters on the right of the footer and work anywhere a source does: routes, effect
layers' *React to*, and the Envelope's trigger.
**Beat Ramp / Bar Ramp** are 0→1 sawtooth ramps locked to the host tempo. When the host
is stopped, or in the standalone app, they run at *Free BPM*. The input settings (gain,
attack/release, onset sensitivity, Free BPM, sidechain) are under **Audio Input** on the
**Control** tab.

### Modulators and routes
The **Routes** tab is the modulation matrix: 12 slots, each sending a *source* to a setting
by a positive or negative amount. Settings include every Visuals and 3D model control, plus
each effect layer's amount. The **Modulators** tab adds sources that move things on their own:

| Modulator | What it does |
|---|---|
| **LFO 1-3** | A repeating wave: Sine, Triangle, Saw Up, Saw Down, Square, Random (a new value each cycle) or Smooth Random (glides between random values). **Sync** locks it to the tempo (8 bars down to 1/16 notes); **Free** runs at 0.02-10 Hz. **Phase** offsets it, so two LFOs can move against each other. |
| **Steps** | A step sequencer: draw up to 16 values by clicking or dragging across the bars, choose the length and note value, and add **Glide** to slide between steps. |
| **Envelope** | Jumps up and fades away on each detected hit (onset), each kick, snare or hat, every beat, 2 beats, bar or 2 bars, with its own **Attack** and **Decay** times. |
| **Macro 1-2** | Plain knobs. Send one to several settings, then MIDI-learn it, and a single knob on your controller sweeps them all together. |

Each modulator shows its live output. Use **Send to...** on its card to route it to a
setting in the first free slot; the routes it drives are listed on the card, each with its
own amount slider (negative moves the setting the other way; x removes the route) and its
own **±** (both ways) switch. With ± on, that route swings the setting down as well as up
around where you've set it; off, it only pushes one way. So one LFO can wobble the zoom both
ways while it only brightens the picture. Routes added from an LFO start with ± on. The same
switch is on each row of the Routes tab. (Projects and presets from before this keep their
old behaviour: routes from an LFO that was set to both ways have ± on.)
**Depth** on each LFO, the step sequencer and the envelope scales everything that modulator
drives at once: turn it down to calm a busy modulator without touching each route, or
MIDI-learn it to fade a modulator in and out live. (On ± routes it shrinks the swing toward
the middle, so the setting moves less in both directions.) Modulators also appear in each effect layer's
**React to** menu. Their settings are saved in presets, and every one of them can be
automated, MIDI-learned or sent over OSC like any other control.

### Sidechain
Send a second track to Lumen's sidechain (in Live, the **Sidechain** menu at the top of Lumen's device; in Logic, the
sidechain menu on the plugin header). Lumen hears it at the same time as its main input, through its own analyser, as
the **SC** cues: **SC Level**, **SC Low**, **SC Mid**, **SC High**, **SC Hit**, **SC Kick**, **SC Snare** and **SC Hat**.
They're in every route's and effect layer's menu, so the kick track alone can drive Zoom while the whole mix drives
colour. **Audio Input** on the **Control** tab shows whether the sidechain is connected; its **Analyse** choice says what
the ordinary cues (Level, Low, Kick...) listen to: the main input, or the sidechain instead.

### Perform
The **Perform** tab is for playing the visuals live.

- **Blackout** fades the stage, Syphon and recordings to black (logo and text too) over the **Fade** time, and back again on the next press. Press **B** on the visuals, or MIDI-learn it to a pad or button.
- **Pads**, on while held: **Strobe** cuts to black in time with the beat (at the **Strobe rate**: 1/4 to 1/32 notes), **Invert** flips the colours, **Punch** pushes in quickly and eases back out when released, **Freeze** holds the picture (the other pads and Blackout still work over it), and **Flash** goes white and fades back. They act on the finished picture, so scene, media and trails all react. Shift-click a pad to latch it on. MIDI-learn them to a pad controller.
- **Limit flashing**: flashing lights can trigger seizures in people with photosensitive epilepsy. Lumen asks about this the first time it opens, and the switch is under the pads. It keeps Strobe, Invert, Flash and the Flash setting under three flashes a second between them, by slowing the strobe down and spacing the rest out. It can't slow down flashes inside clips, custom shaders or fast scenes. It's kept for the computer, not the project, so opening a project never turns it off.
- **Mutate** makes a nearby variation of the current look: it nudges the shape and colour settings a little and now and then picks a new palette, keeping the scene. Press **M** on the visuals, or send `/lumen/mutate` over OSC.

- **Crossfader**: put a preset on deck **A** and another on deck **B** (or **Grab** the look on screen into either), then move the fader to morph between them. Sliders blend smoothly; the scene, palette and other choices switch at the halfway point, where their own transitions take over. Settings both decks share are left alone, and nothing changes while the fader is still, so you can tweak freely between moves. **Go A** / **Go B** glide the fader there over the **Glide** time (instant, a beat, or 1 to 8 bars at the current tempo); moving the fader yourself stops a glide. MIDI-learn the fader to a knob or slider. The decks are saved with the project.

- **Macros**: eight knobs, each setting several settings at once over its own range, like the macro knobs on an Ableton rack. Pick a knob, **Add setting**, then give each setting a **From** (where it sits with the knob at 0) and a **To** (with the knob at full), as percentages; a range can run backwards. A setting driven by a macro follows it (its own slider is overridden, and shows the macro's name), and routes still add on top. Name a knob in the box above its settings. The knobs are parameters, so Live can automate them and MIDI Learn and OSC reach them (`/lumen/macro1` to `/lumen/macro8`); they're also sources on the Routes tab. The assignments and names are saved with the project.
- **Launch**: presets, clips, Mutate, Randomise and Go A / Go B **wait for** the next beat or bar (or 2 or 4 bars; Off to go at once), so changes land on the downbeat; a press just after the beat goes straight away, as if it were on time. With Live stopped there's no beat to wait for, so launches go straight away. They then change with the **Transition**: Cut, Fade, Wipe, Circle, Dissolve, Zoom, Glitch, Plasma or Random, over the **Length** (a quarter beat to 4 bars). The picture on screen is kept as the change is made, and the new look is revealed over it. Each clip can have its own transition (the menu on its row in the Library). While something waits, its row shows **Next** and the Launch card counts down. Pressing Next twice before the bar moves on two. With the editor closed, changes are made without a transition.

Pads, Blackout, the crossfader and the Launch settings belong to the performance, so presets, Randomise and Mutate leave them as they are.

### Custom shaders
The **Shaders** tab runs up to three **ISF** shaders over the scene and media, in order. ISF is
the shader format of VDMX, MadMapper and the library at isf.video, so effects made for those
load as they are: put **.fs** files (with any matching **.vs**) in the **Shaders** folder
(`~/Library/Application Support/Lumen/Shaders`; **Show Folder** opens it, **Rescan** picks up new
ones) or load one from anywhere with **File…**. Lumen comes with seven of its own:

| Shader | Kind | What it does |
|---|---|---|
| Liquid Glass | filter | the picture through flowing, rippled glass; ripples swell with the bass |
| Chroma Bloom | filter | a glow around bright parts with coloured fringes, harder on hits |
| Echo Feedback | filter | trails that zoom, turn and change colour (two passes, persistent) |
| Pixel Drift | filter | blocks slip and smear on each hit, like a corrupted video |
| Spectrum Halo | generator | a ring of bars from the music's spectrum, in the palette's colours |
| Voronoi Pulse | generator | living cells in the palette's colours, pulsing with the bass |
| Crystal Caverns | generator | a flight through glowing crystal caves, raymarched in 3D (heavy) |

A **filter** works on the picture; a **generator** draws its own, blended over the picture
(Screen to begin with; Normal replaces it). **Mix** fades a slot in and out (at 0 it costs
nothing). The shader's first four sliders become **A** to **D**, shown with its own names and
units; they're parameters, so they automate, MIDI-learn, take routes and go on macros. Its
other settings (switches, menus, colours, points) are set on the card. Shaders get the audio
too: ISF `audio` and `audioFFT` inputs receive the waveform and spectrum, and Lumen adds
`LUMEN_LOW`, `LUMEN_MID`, `LUMEN_HIGH`, `LUMEN_LEVEL`, `LUMEN_ONSET`, `LUMEN_BEAT`,
`LUMEN_QUALITY` and `lumen_palette (t)` (the current palette) for shaders written for Lumen.

**Quality.** **Auto** (the default) keeps shaders light enough for the computer: it times them
on the graphics chip and steps between **Low** (drawn at 50% resolution, least detail),
**Medium** (75%) and **High** (full resolution). Pick **High** or **Ultra** by hand on a more
powerful machine; Ultra adds detail to the built-in shaders (more raymarching steps, soft
shadows). Each slot shows what it costs per frame (Light, Medium or Heavy, in ms). A shader
that takes far longer than a frame for most of a second is **switched off** rather than
stalling the show; **Retry** turns it back on. A shader that doesn't compile shows the error.
Shaders compile when they're chosen, never in the middle of a launch.

Shader choices and their other settings are saved with the project, and presets keep which
shader each slot holds along with Mix and A to D.
Over OSC: `/lumen/shader/1/load "Liquid Glass"` (a built-in's name or a file's full path),
`/lumen/shader/1/clear`, `/lumen/shader/quality 0-4` (Auto, Low, Medium, High, Ultra).

### MIDI
1. Click the **MIDI Learn** button (top right of the sidebar) or *Start MIDI Learn* on the Control tab.
2. Click a slider (or a pad or the Blackout button on the Perform tab), then move a control or hit a pad on your controller. Its CC number or note appears next to the name. Pads follow your fingers (on while held); Blackout flips on each press; a slider mapped to a note takes the note's velocity.
3. Right-click a slider while in learn mode to remove its mapping. The Control tab also lists every mapping.

Mappings are saved with the project.
In the standalone app, choose your MIDI device under **Options → Audio/MIDI Settings**.
In a DAW, route MIDI to the plugin. In Ableton, send a MIDI track's output to the Lumen
device; in Logic, use the MIDI FX sidechain menu on the plugin header.

Notes from C1 up play clips, except while the Cymatics scene takes its pitch from MIDI:
then notes play the dish instead.

### Game controllers
Xbox and PlayStation controllers (DualShock 4 and DualSense), and other standard gamepads,
can play Lumen over USB or Bluetooth (macOS's own controller support). Connect one and it
shows under **Game controller** on the **Control** tab, with the buttons you press lit live.
The switch beside its name turns it off for this instance.

Every input is mapped to a setting or an action, and the mapping is yours to change:

- Click an input's name, then press the button or move the stick or trigger you want.
  **Add mapping** adds a row ready to learn. **x** removes one.
- Pick the target: an **action** (next/previous scene, palette, preset or clip, Randomise,
  Mutate, Blackout, crossfader Go A/B, Recenter, Record), or **any setting**.
- Buttons can **Hold** (High while held, Low when let go: good for the Perform pads), **Toggle**
  between Low and High, **Set** a value, or **Step** up or down through a menu (or nudge a slider).
- Sticks and triggers can set a value **Absolute**ly between Low and High (a trigger that rests at
  Low; a resting stick or trigger never takes over a setting until it's moved), or move it
  **Relative**ly: push to move it, faster the further you push, and let go to leave it there.
  **Invert** reverses the direction. They can also act as buttons.
- The sticks and triggers are also modulation **sources** (Stick L X ... Trigger R) on the
  Routes tab: with ± on, a route swings a setting around where it's set and springs back when
  you let go.

The built-in mapping: D-pad steps scenes and palettes, A holds Flash, X Strobe, B toggles
Blackout, Y Mutates, LB/RB step presets, LT holds Freeze, RT morphs the crossfader, R3 Punch,
View Invert, Menu Randomise; the sticks move Hue and Zoom (left) and Warp and Kaleido (right).
The mapping is saved with each project; **Save as default** makes yours the start for new ones,
and **Reset** goes back to it. Button names follow the controller (Cross, Circle... on a
PlayStation pad).

Steam controllers: macOS doesn't present the original Steam Controller as a gamepad by
itself, so it isn't seen directly yet.

### OSC
Lumen listens on UDP port **9000** by default; you can change this on the **Control** tab.

```
/lumen/<paramID>       float 0..1      e.g. /lumen/zoom 0.8
/lumen/<paramID>/raw   float           e.g. /lumen/fallbackBpm/raw 128
```

The Control tab's *Addresses* list shows every parameter ID. These addresses control media,
clips and presets:

```
/lumen/media/load     string   full path of an image, video or 3D model
/lumen/media/clear
/lumen/media/camera   string   part of a camera's name (or an int: its place in the Camera menu)
/lumen/media/b/load   string   full path of an image or video for Layer B
/lumen/media/b/clear
/lumen/media/b/camera string   a camera for Layer B
/lumen/overlay/text/next       the text's next cue (also /prev, and /cue with a number)
/lumen/cymatics/image string   full path of a picture for the Cymatics Custom Image light
/lumen/clip/add       string   full path; adds it to the clip list
/lumen/clip/load      int      clip number, starting at 1
/lumen/clip/next
/lumen/clip/prev
/lumen/preset/load    string   preset name, or an int (position in the list, starting at 1)
/lumen/preset/next
/lumen/preset/prev
/lumen/record/start
/lumen/record/stop
/lumen/record/toggle
/lumen/mutate
/lumen/randomise
/lumen/crossfade/a    glide the crossfader to deck A (or b), over the Glide time
/lumen/crossfade/grab/a   put the current look on deck A (or b)
/lumen/shader/1/load  string   a built-in shader's name, or a file's full path (slots 1-3)
/lumen/shader/1/clear
/lumen/shader/quality int      0 Auto, 1 Low, 2 Medium, 3 High, 4 Ultra
```

Clips, presets, Mutate, Randomise and the crossfader's a / b wait for the beat and use the
launch transition, as they do from the sidebar.

If you run more than one instance, give each one its own port.

### Standalone with a laptop mic
Open the app. Under **Options → Audio/MIDI Settings**, pick the built-in microphone as
the input. macOS will ask for microphone permission the first time. The app never plays
the mic back to the speakers, so it can't feed back.

### Stage window and render resolution
Double-click the visuals, click the pop-out button (top right of the sidebar), or use
**Open Stage Window** on the **Output** tab to open the **stage window**: the visuals and
nothing else, for a projector, LED wall or second screen.

- No scene names, messages, drop hints or recording badge are ever drawn on it, and the mouse pointer hides after two seconds without moving.
- Drag it to the other screen, then double-click it or press **F** for full screen. **Esc** leaves full screen.
- The keyboard shortcuts (next scene, palette, random) work in it.
- While it's open, Syphon and recordings come from the stage window.
- While it's open, the preview in the main window shows a small copy of the stage's picture instead of drawing the visuals a second time, so the two always match and the graphics chip is left to the stage. Projection mapping isn't shown in it.

**Pause the preview** with the eye button at the top of the sidebar. The main window then
stops drawing its own copy of the visuals, which frees the graphics chip for the stage
window. Click the paused area, or the eye again, to bring it back. Syphon and recording
come from the stage window while the preview is paused, so keep it open.

**Render resolution** (Output tab → Display) sets how many pixels Lumen draws, compared
with the window's own: 25%, 50%, 75%, 100%, 150% or 200%. The picture is then scaled to fit
the window. Lower it if the visuals stutter (the 3D scenes are the heaviest, especially full
screen on a big display); raise it above 100% for smoother edges on a fast Mac. The readout
below it shows the size being drawn and the frame rate. A recording at 720p, 1080p or 4K
always renders at exactly that size; Syphon sends the size being drawn.

**Auto** (the default for new projects) picks the resolution for you. Each view times how
long its frames take on the graphics chip and steps the resolution down, to as low as 35%,
when a frame uses more than about 70% of its time at the frame rate limit, leaving room for
the stage window, the sidebar and Live. When there's plenty of time spare it steps back up,
to the window's full size at most. The readout shows what Auto chose. Trails carry on through
each change instead of starting again. Pick a fixed percentage if you'd rather it stayed put.

Two scenes run a simulation, which costs the same at any resolution, so on those Auto can turn
the simulation down too: Cell Culture grows more slowly, and Particle Fluid draws fewer of its
particles. The readout then says, for example, *simulation 50%*.

**Frame rate limit** (Output tab → Display) caps how often the visuals are drawn: *60 fps*
(the default), *30 fps*, or *Every refresh* of the display. Between frames, Lumen shows the
last picture again, which costs next to nothing. On a 60 Hz screen 60 fps changes nothing; on
a 120 Hz screen it halves the work, and 30 fps halves it again, which helps when Live and Lumen
share a laptop. Recordings and Syphon follow the limit.

### Projection mapping
To project onto an angled screen, a wall, a box or a shaped surface, turn on **Corner pin**
under **Projection mapping** on the **Output** tab, then click **Edit corners**. The stage
window opens (if it isn't already) with a grid and a handle at each corner of the picture.
Drag each corner to where it should land on the surface. With just the corners, the picture is
reshaped with true perspective, so straight lines stay straight.

**Edge points** make other shapes. **Double-click an edge** on the stage to add a point there
(or click **Add edge points** for one more on every edge, up to 8 per edge), then drag it: the
edge bends through it and the picture follows smoothly inside. With **Curved edges** on, edges
pass through their points in smooth curves, for round, arched or organic surfaces; off, they
run straight from point to point, for polygons (a hexagon, a star-ish shape, a stage riser).
Edge points move with the corners. **Straighten edges** removes them all; **Reset shape** puts
everything back to the full window.

Click a handle to select it (it turns amber) and nudge it with the arrow keys, Shift for bigger
steps, Tab for the next handle; **Delete** removes a selected edge point. Press Return on the
stage, or click **Done**, to finish. Everything outside the shape is black. Handles may go a
little past the window's edges.

**Several surfaces.** Click **Add surface** for another shape on the stage, up to 8: separate
screens, boxes, panels, the faces of a cube. Each one is a full shape of its own, with its own
corners and edge points. New surfaces start as squares near the middle. On the stage, drag a
surface by its middle to move it, and drag its handles to shape it; clicking a surface (or its
name in the list) selects it, so its handles show, and the other surfaces' corners show small
and grey. With no handle selected, the arrow keys move the whole surface; Shift-Tab steps to
the next surface. Curved edges, Add edge points and Straighten edges apply to the selected one.

Each surface shows the **whole picture** or **its own part** of it: a half, a quarter, or a
custom area (left, top, width and height as percentages of the picture). **Split picture**
shares the picture across them, each taking the next slice from left to right. Switch a
surface **Off** to hide it without losing its shape (it shows dimmed while editing), and **x**
removes it. **Reset shape** goes back to a single surface filling the window.

**Masks.** **Add mask** adds a black shape drawn over all the picture surfaces, to keep light
off a door, a speaker, a screen's frame or a performer. It's shaped and moved like a surface
(corners, edge points, curved or straight edges) and shows see-through red while editing. Give
it a **Feather** for a soft border.

**Soft edges.** Select a surface and set **Soft edges**: the picture fades to black toward its
sides over that much of the surface. For two projectors whose pictures overlap, click **Each
side** and set only the overlapping side on each, so the overlap blends instead of doubling
up; raise **Curve** above 1 if the overlap still looks too bright (projectors usually blend
best around 1.5 to 2.2).

Only the stage window is reshaped: the preview, Syphon and recordings stay rectangular (other
mapping software expects a plain picture). The surfaces are saved with the project; projects
saved with a single shape open with it as surface 1.

### The sidebar
Drag the edge between the visuals and the sidebar to make the sidebar wider (the controls
spread out to fill it); double-click that edge for the usual width. **Size** under **Sidebar**
on the **Control** tab makes everything in it bigger or smaller, from 90% to 150%, as do
**Cmd +**, **Cmd −** and **Cmd 0** while the sidebar has focus. Both are remembered with the
project.

The first time Lumen opens, a short **tour** walks through the tabs. Take it again from
**Control › Sidebar › Take the tour**.

## Roadmap ideas
- Set lists: ordered cues of presets, clips and transitions
- A Metal renderer (Apple has deprecated OpenGL on macOS; it still works, including on Apple Silicon)
- 14-bit MIDI CC support
