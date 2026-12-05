#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Palettes.h"

// Every parameter here is host-automatable, MIDI-learnable and addressable over OSC
// as /lumen/<id> (normalised 0..1) or /lumen/<id>/raw (real value).
namespace Params
{
    //==============================================================================
    // Visual parameters: the base values that modulation is added on top of.
    // New settings go on the end (see destination numbering below).
    enum Visual { zoom, rotation, warp, kaleido, hue, saturation, brightness, flash, speed, complexity,
                  trails, echoZoom, echoTwist, colourCycle, wave, videoSpeed,
                  modelSpin, modelSize, modelTilt, modelWobble,
                  particleGravity, particleFlow, particleViscosity, particleSize, particlePush,
                  mediaZoom, mediaSpin, mediaX, mediaY, mediaWarp, mediaTrails, mediaBrightness, mediaSaturation, mediaOpacity,
                  echoCurve, echoWarp, echoWarpSpeed, echoWarpSize, echoDriftX, echoDriftY, echoStretchX, echoStretchY,
                  echoCentreX, echoCentreY, videoEcho, videoEchoZoom, cornerTint,
                  shader1Mix, shader1A, shader1B, shader1C, shader1D,
                  shader2Mix, shader2A, shader2B, shader2C, shader2D,
                  shader3Mix, shader3A, shader3B, shader3C, shader3D,
                  layerBOpacity, layerBZoom, layerBX, layerBY,
                  // The Cymatics scene (see Cymatics.h): the settings worth routing and automating
                  // smoothly. Its other settings are in the "cymatics" group below.
                  cymHeight, cymMix, cymRefraction, cymIridescence, cymNodal, cymTilt,
                  cymL1X, cymL1Y, cymL1Size, cymL1Intensity,
                  cymL2X, cymL2Y, cymL2Size, cymL2Intensity,
                  cymL3X, cymL3Y, cymL3Size, cymL3Intensity,
                  cymL4X, cymL4Y, cymL4Size, cymL4Intensity,
                  // The Cell Culture scene (see CellCulture.h)
                  cellGrowth, cellNutrients, cellSize, cellDrift, cellAudio, cellGlow,
                  numVisuals };

    // A Cymatics light's routable settings: X, Y, Size, Intensity (k = 0..3).
    inline constexpr int cymLightVisual (int light, int k) { return cymL1X + light * 4 + k; }

    // Custom shaders (see CustomShaders): each slot's mix and its A to D sliders.
    inline constexpr int numShaderSlots = 3, shaderSlotSettings = 5;
    inline constexpr int shaderMix (int slot)          { return shader1Mix + slot * shaderSlotSettings; }
    inline constexpr int shaderInput (int slot, int k) { return shader1A + slot * shaderSlotSettings + k; }

    inline const juce::StringArray visualIds   { "zoom", "rotation", "warp", "kaleido", "hue",
                                                 "saturation", "brightness", "flash", "speed", "complexity",
                                                 "trails", "echoZoom", "echoTwist", "colourCycle", "wave", "videoSpeed",
                                                 "modelSpin", "modelSize", "modelTilt", "modelWobble",
                                                 "particleGravity", "particleFlow", "particleViscosity", "particleSize", "particlePush",
                                                 "mediaZoom", "mediaSpin", "mediaX", "mediaY", "mediaWarp", "mediaTrails",
                                                 "mediaBrightness", "mediaSaturation", "mediaOpacity",
                                                 "echoCurve", "echoWarp", "echoWarpSpeed", "echoWarpSize", "echoDriftX", "echoDriftY",
                                                 "echoStretchX", "echoStretchY", "echoCentreX", "echoCentreY",
                                                 "videoEcho", "videoEchoZoom", "cornerTint",
                                                 "shader1Mix", "shader1A", "shader1B", "shader1C", "shader1D",
                                                 "shader2Mix", "shader2A", "shader2B", "shader2C", "shader2D",
                                                 "shader3Mix", "shader3A", "shader3B", "shader3C", "shader3D",
                                                 "layerBOpacity", "layerBZoom", "layerBX", "layerBY",
                                                 "cymHeight", "cymMix", "cymRefraction", "cymIridescence", "cymNodal", "cymTilt",
                                                 "cymL1X", "cymL1Y", "cymL1Size", "cymL1Intensity",
                                                 "cymL2X", "cymL2Y", "cymL2Size", "cymL2Intensity",
                                                 "cymL3X", "cymL3Y", "cymL3Size", "cymL3Intensity",
                                                 "cymL4X", "cymL4Y", "cymL4Size", "cymL4Intensity",
                                                 "cellGrowth", "cellNutrients", "cellSize", "cellDrift", "cellAudio", "cellGlow" };
    inline const juce::StringArray visualNames { "Zoom", "Rotation", "Warp", "Kaleido", "Hue",
                                                 "Saturation", "Brightness", "Flash", "Speed", "Complexity",
                                                 "Trails", "Echo Zoom", "Echo Twist", "Colour Cycle", "Wave", "Video Speed",
                                                 "Model Spin", "Model Size", "Model Tilt", "Model Wobble",
                                                 "Particle Gravity", "Particle Flow", "Particle Viscosity", "Particle Size", "Particle Push",
                                                 "Media Zoom", "Media Spin", "Media Position X", "Media Position Y", "Media Warp",
                                                 "Media Trails", "Media Brightness", "Media Saturation", "Media Opacity",
                                                 "Echo Zoom Curve", "Echo Warp", "Echo Warp Speed", "Echo Warp Size", "Echo Drift X", "Echo Drift Y",
                                                 "Echo Stretch X", "Echo Stretch Y", "Echo Centre X", "Echo Centre Y",
                                                 "Video Echo", "Video Echo Zoom", "Corner Tint",
                                                 "Shader 1 Mix", "Shader 1 A", "Shader 1 B", "Shader 1 C", "Shader 1 D",
                                                 "Shader 2 Mix", "Shader 2 A", "Shader 2 B", "Shader 2 C", "Shader 2 D",
                                                 "Shader 3 Mix", "Shader 3 A", "Shader 3 B", "Shader 3 C", "Shader 3 D",
                                                 "Layer B Opacity", "Layer B Zoom", "Layer B Position X", "Layer B Position Y",
                                                 "Cymatics Wave Height", "Cymatics Membrane/Faraday", "Cymatics Refraction",
                                                 "Cymatics Iridescence", "Cymatics Nodal Lines", "Cymatics Camera Tilt",
                                                 "Light 1 Position X", "Light 1 Position Y", "Light 1 Size", "Light 1 Intensity",
                                                 "Light 2 Position X", "Light 2 Position Y", "Light 2 Size", "Light 2 Intensity",
                                                 "Light 3 Position X", "Light 3 Position Y", "Light 3 Size", "Light 3 Intensity",
                                                 "Light 4 Position X", "Light 4 Position Y", "Light 4 Size", "Light 4 Intensity",
                                                 "Cells Growth", "Cells Nutrients", "Cell Size", "Cells Drift", "Cells Sound", "Cells Glow" };
    inline constexpr float visualDefaults[numVisuals] { 0.5f, 0.5f, 0.2f, 0.3f, 0.0f,
                                                        0.7f, 0.6f, 0.0f, 0.3f, 0.5f,
                                                        0.6f, 0.6f, 0.5f, 0.15f, 0.3f, 0.5f,
                                                        0.62f, 0.5f, 0.6f, 0.2f,
                                                        0.7f, 0.4f, 0.45f, 0.35f, 0.5f,
                                                        0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 0.5f, 0.5f, 1.0f,
                                                        0.5f, 0.0f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
                                                        0.5f, 0.5f, 0.0f, 0.5f, 0.0f,
                                                        1.0f, 0.5f, 0.5f, 0.5f, 0.5f,
                                                        1.0f, 0.5f, 0.5f, 0.5f, 0.5f,
                                                        1.0f, 0.5f, 0.5f, 0.5f, 0.5f,
                                                        1.0f, 0.5f, 0.5f, 0.5f,
                                                        0.5f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f,
                                                        0.6f, 0.62f, 0.45f, 0.5f,    // light 1: the window, up and to the right
                                                        0.5f, 0.5f, 0.5f, 0.5f,
                                                        0.25f, 0.5f, 0.4f, 0.5f,
                                                        0.75f, 0.5f, 0.2f, 0.5f,
                                                        0.5f, 0.5f, 0.5f, 0.3f, 0.5f, 0.5f };

    // The visual settings that existed before effect layers became route destinations. Routes
    // number their destinations: None, these, the six layer amounts, then later settings,
    // so projects saved earlier keep pointing at the same things.
    inline constexpr int numClassicVisuals = particleGravity;

    // Particles: how many are simulated (the Particle Fluid scene).
    inline const juce::String particleCount { "particleCount" };
    inline const juce::StringArray particleCountNames { "16K", "65K", "262K", "1M" };
    inline constexpr int particleTextureSizes[] { 128, 256, 512, 1024 };   // particles = size squared

    //==============================================================================
    // Scenes (the base pattern) and palettes (the colour scheme), MilkDrop-style.
    inline const juce::String scene   { "scene" };
    inline const juce::String palette { "palette" };

    // 2D scenes, then raymarched 3D ones. New scenes go on the end, so saved projects keep theirs.
    inline const juce::StringArray sceneNames { "Kaleido Rings", "Tunnel", "Plasma", "Starburst",
                                                "Wave Ring", "Scope", "Julia",
                                                "Orb Field", "Metaballs", "Synth Terrain", "Gyroid Cave",
                                                "Fractal Sponge", "Equalizer City", "Particle Fluid", "Cymatics", "Cell Culture" };
    inline constexpr int particleSceneIndex = 13, cymaticsSceneIndex = 14, cellSceneIndex = 15;

    // Cell Culture (see CellCulture.h): how the cells behave, the microscope's look, and a
    // switch that starts a fresh dish (on its way down to up, so it can be a MIDI pad).
    inline const juce::String cellBehaviour { "cellBehaviour" }, cellStain { "cellStain" }, cellEyepiece { "cellEyepiece" },
                              cellNewCulture { "cellNewCulture" };
    inline const juce::StringArray cellBehaviourNames { "Dividing Cells", "Coral", "Worms", "Colonies", "Pulses", "Maze" };
    inline const juce::StringArray cellStainNames { "Fluorescent", "Relief", "Stained Slide", "Palette" };

    //==============================================================================
    // Cymatics (see Cymatics.h): a liquid or soap film in a dark dish on a speaker, its
    // standing waves following the pitch, seen by the reflections of up to four lights.
    inline const juce::String cymMode { "cymMode" }, cymPitchSource { "cymPitchSource" }, cymManualHz { "cymManualHz" },
                              cymComplexity { "cymComplexity" }, cymSymmetry { "cymSymmetry" },
                              cymResponse { "cymResponse" }, cymDecay { "cymDecay" }, cymIdle { "cymIdle" },
                              cymDamping { "cymDamping" }, cymReflect { "cymReflect" },
                              cymLiquidHue { "cymLiquidHue" }, cymLiquidTone { "cymLiquidTone" },
                              cymSpin { "cymSpin" }, cymShimmer { "cymShimmer" }, cymGrain { "cymGrain" },
                              cymLightBlend { "cymLightBlend" },
                              cymHarmonics { "cymHarmonics" }, cymSmooth { "cymSmooth" };
    enum CymMode { cymMembrane, cymFaraday, cymBlend };
    inline const juce::StringArray cymModeNames { "Membrane", "Faraday", "Blend" };
    enum CymPitchSource { pitchMidi, pitchAudio, pitchManual };
    inline const juce::StringArray cymPitchSourceNames { "MIDI", "Audio", "Manual" };
    inline const juce::StringArray cymSymmetryNames { "2: Squares", "3: Hexagons", "4: Quasicrystal", "5", "6", "7", "8" };
    inline const juce::StringArray cymLightBlendNames { "Add", "Screen" };

    inline constexpr int numCymLights = 4;
    inline juce::String cymLightId (int light, const char* setting) { return "cymL" + juce::String (light + 1) + setting; }   // e.g. cymL1Shape
    enum CymShape { shapeDisc, shapeRing, shapeSoftbox, shapeStrip, shapeGrid, shapeStar, shapeRings, shapeImage };
    inline const juce::StringArray cymShapeNames { "Disc", "Ring", "Softbox", "Strip", "Window Grid", "Polygon / Star", "Concentric Rings",
                                                   "Custom Image" };
    enum CymMotion { motionNone, motionCircle, motionFigure8, motionWander };
    inline const juce::StringArray cymMotionNames { "Still", "Circle", "Figure 8", "Wander" };

    // Ready-made lighting for the four lights (LumenProcessor::applyCymLightPreset).
    inline const juce::StringArray cymLightPresetNames { "Single Ring Light", "Overhead Softbox", "Window Grid", "Twin Strips", "RGB Trio" };

    struct DefaultLight { bool on; int shape; float height, aspect, rotation, detail; int count, rows; float softness, hue, saturation, kelvin; };
    inline constexpr DefaultLight defaultLights[numCymLights]
    {
        { true,  shapeGrid,  1.2f, 1.3f,  0.0f, 0.12f, 3, 2, 0.12f, 0.08f, 0.0f, 5600.0f },   // a window
        { false, shapeRing,  1.0f, 1.0f,  0.0f, 0.12f, 6, 3, 0.10f, 0.55f, 0.0f, 6500.0f },   // a ring light
        { false, shapeStrip, 1.0f, 1.0f, 90.0f, 0.06f, 5, 3, 0.10f, 0.00f, 0.0f, 4000.0f },   // an LED bar
        { false, shapeDisc,  1.5f, 1.0f,  0.0f, 0.30f, 5, 3, 0.20f, 0.00f, 0.0f, 3200.0f },   // a bulb
    };

    // MilkDrop-style finishing (see the README's "MilkDrop" notes): applied to the displayed
    // picture only, like MilkDrop's composite stage. Darken Centre works in the feedback.
    inline const juce::String darkenCentre { "darkenCentre" }, videoEchoOrient { "videoEchoOrient" },
                              filterBrighten { "filterBrighten" }, filterDarken { "filterDarken" },
                              filterSolarize { "filterSolarize" }, filterInvert { "filterInvert" },
                              transitionStyle { "transitionStyle" }, waveShape { "waveShape" };
    inline const juce::StringArray videoEchoOrientNames { "Normal", "Flip X", "Flip Y", "Flip Both" };
    inline const juce::StringArray transitionStyleNames { "Crossfade", "Circle", "Sweep", "Plasma", "Random" };
    inline const juce::StringArray waveShapeNames { "Ring", "Line", "Double Line", "Spiro" };

    // Auto-cycle: change scene and/or palette every N bars, with a crossfade.
    inline const juce::String cycleMode   { "cycleMode" };
    inline const juce::String cycleLength { "cycleLength" };
    inline const juce::String transition  { "transition" };

    enum CycleMode { cycleOff, cycleScenes, cyclePalettes, cycleBoth, cycleEverything };
    inline const juce::StringArray cycleModeNames { "Off", "Scenes", "Palettes", "Scenes + Palettes", "Everything" };
    inline const juce::StringArray cycleLengthNames { "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars", "Big hits" };
    inline constexpr int cycleLengthBars[] { 1, 2, 4, 8, 16, 32 };   // "Big hits" (after these) cuts on strong bass hits

    // Visual parameters that "Randomise" and the Everything cycle mode are allowed to change.
    inline constexpr Visual randomisable[] { zoom, warp, kaleido, complexity, trails, echoZoom, echoTwist, wave };

    //==============================================================================
    // Modulation sources, all 0..1: the analyser's audio cues, then the modulators (LFOs, a step
    // sequencer, an envelope and two macro knobs; see Modulators.h), then the analyser's drum
    // hits. Only ever append, so saved routes keep their sources.
    enum Source { srcNone, srcLevel, srcLow, srcMid, srcHigh, srcOnset, srcBrightness, srcBeat, srcBar,
                  numAudioSources,
                  srcLfo1 = numAudioSources, srcLfo2, srcLfo3, srcSteps, srcEnvelope, srcMacro1, srcMacro2,
                  srcKick, srcSnare, srcHat,
                  srcStickLX, srcStickLY, srcStickRX, srcStickRY, srcTriggerL, srcTriggerR,   // game controller
                  srcMacro3, srcMacro4, srcMacro5, srcMacro6, srcMacro7, srcMacro8,
                  // The sidechain, heard at the same time as the main input (its own analyser)
                  srcSideLevel, srcSideLow, srcSideMid, srcSideHigh, srcSideHit, srcSideKick, srcSideSnare, srcSideHat,
                  numSources };

    inline bool isDrumSource (int source)    { return source >= srcKick && source <= srcHat; }
    inline bool isGamepadSource (int source) { return source >= srcStickLX && source <= srcTriggerR; }
    inline bool isSideSource (int source)    { return source >= srcSideLevel && source <= srcSideHat; }

    inline const juce::StringArray sourceNames { "None", "Level", "Low", "Mid", "High",
                                                 "Onset", "Brightness", "Beat Ramp", "Bar Ramp",
                                                 "LFO 1", "LFO 2", "LFO 3", "Steps", "Envelope", "Macro 1", "Macro 2",
                                                 "Kick", "Snare", "Hat",
                                                 "Stick L X", "Stick L Y", "Stick R X", "Stick R Y", "Trigger L", "Trigger R",
                                                 "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8",
                                                 "SC Level", "SC Low", "SC Mid", "SC High", "SC Hit", "SC Kick", "SC Snare", "SC Hat" };

    // The source for a macro (0-based): Macro 1 and 2 came first, 3 to 8 were added later.
    inline int macroSource (int macro) { return macro < 2 ? srcMacro1 + macro : srcMacro3 + macro - 2; }
    inline int sourceMacro (int source)
    {
        if (source == srcMacro1 || source == srcMacro2) return source - srcMacro1;
        if (source >= srcMacro3 && source <= srcMacro8) return source - srcMacro3 + 2;
        return -1;
    }

    //==============================================================================
    // Modulators
    inline constexpr int numLfos = 3;
    inline juce::String lfoId (int lfo, const char* setting) { return "lfo" + juce::String (lfo + 1) + setting; }   // e.g. lfo1Shape

    enum LfoShape { shapeSine, shapeTriangle, shapeSawUp, shapeSawDown, shapeSquare, shapeRandom, shapeSmoothRandom };
    inline const juce::StringArray lfoShapeNames { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random", "Smooth Random" };
    inline const juce::StringArray lfoTimingNames { "Sync", "Free" };

    // Tempo divisions, as beats per cycle (4/4).
    inline const juce::StringArray divisionNames { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16" };
    inline constexpr double divisionBeats[] { 32.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25 };

    inline constexpr int maxSteps = 16;
    inline juce::String stepId (int step) { return "step" + juce::String (step + 1); }
    inline const juce::String stepsLength { "stepsLength" }, stepsRate { "stepsRate" }, stepsGlide { "stepsGlide" },
                              stepsDepth { "stepsDepth" };
    inline const juce::StringArray stepsLengthNames { "2", "3", "4", "5", "6", "7", "8", "12", "16" };
    inline constexpr int stepsLengths[] { 2, 3, 4, 5, 6, 7, 8, 12, 16 };
    inline constexpr float defaultSteps[maxSteps] { 1.0f, 0.2f, 0.6f, 0.1f, 0.85f, 0.3f, 0.5f, 0.0f,
                                                     1.0f, 0.4f, 0.7f, 0.2f, 0.9f, 0.1f, 0.6f, 0.3f };

    inline const juce::String envTrigger { "envTrigger" }, envAttack { "envAttack" }, envDecay { "envDecay" },
                              envDepth { "envDepth" };

    // Each modulator's Depth scales everything it drives: 1 = full, 0 = off. On a route set to
    // swing both ways, it shrinks the swing toward the middle.
    inline const juce::StringArray envTriggerNames { "Each hit (onset)", "Every beat", "Every 2 beats", "Every bar", "Every 2 bars",
                                                     "Each kick", "Each snare", "Each hat" };
    inline constexpr double envTriggerBeats[] { 0.0, 1.0, 2.0, 4.0, 8.0, 0.0, 0.0, 0.0 };   // 0: on a detected hit
    inline constexpr int envTriggerFirstDrum = 5;   // Each kick, snare, hat

    inline const juce::String macro1 { "macro1" }, macro2 { "macro2" };
    inline constexpr int numMacros = 8;
    inline juce::String macroId (int macro) { return "macro" + juce::String (macro + 1); }

    //==============================================================================
    // Media mode: an image or video, processed by a stack of audio-reactive effect layers.
    inline const juce::String mediaMode   { "mediaMode" };
    inline const juce::String mediaRotate { "mediaRotate" };
    inline const juce::String modelStyle  { "modelStyle" };

    // Clip list: switch to the next clip every N bars, in order or at random.
    inline const juce::String clipCycle { "clipCycle" };
    inline const juce::String clipOrder { "clipOrder" };
    inline const juce::StringArray clipCycleNames { "Off", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" };
    inline constexpr int clipCycleBars[] { 0, 1, 2, 4, 8, 16 };
    inline const juce::StringArray clipOrderNames { "In Order", "Random" };
    inline constexpr int firstClipNote = 36;   // MIDI C1 plays clip 1, C#1 clip 2, ...

    // Overlays: a logo and a line or two of text drawn over the final picture, so they reach
    // the stage window, Syphon and recordings. Shown only when switched on, with a fade.
    // They belong to the event rather than the look, so presets leave them alone.
    inline const juce::String logoShow { "logoShow" }, logoPosition { "logoPosition" }, logoSize { "logoSize" },
                              logoOpacity { "logoOpacity" }, logoPulse { "logoPulse" },
                              textShow { "textShow" }, textPosition { "textPosition" }, textSize { "textSize" },
                              textOpacity { "textOpacity" };

    // The text's lines can be cues: a blank line between them, one shown at a time, stepped
    // through by hand, a MIDI-learned button (Next Cue), OSC, or every few bars. It can move
    // with the music (Motion, by React) and take its colour from the palette.
    inline const juce::String textMotion { "textMotion" }, textReact { "textReact" }, textColour { "textColour" },
                              textAdvance { "textAdvance" }, textNextCue { "textNextCue" };
    enum TextMotion { motionStill, motionPulse, motionBounce, motionWobble, motionShake, motionGlitch, motionFlicker };
    inline const juce::StringArray textMotionNames { "Still", "Pulse", "Bounce", "Wobble", "Shake", "Glitch", "Flicker" };
    inline const juce::StringArray textColourNames { "Own colour", "Palette", "Palette cycle" };
    inline const juce::StringArray textAdvanceNames { "By hand", "Every bar", "Every 2 bars", "Every 4 bars", "Every 8 bars", "Every 16 bars" };
    inline constexpr int textAdvanceBars[] { 0, 1, 2, 4, 8, 16 };
    inline const juce::StringArray overlayPositionNames { "Top Left", "Top", "Top Right", "Left", "Centre", "Right",
                                                          "Bottom Left", "Bottom", "Bottom Right" };
    inline const juce::StringArray modelStyleNames { "Shaded", "Wireframe", "Points", "X-Ray", "Original" };
    enum ModelStyle { styleShaded, styleWireframe, stylePoints, styleXRay, styleOriginal };

    enum MediaMode { mediaOff, mediaOnly, mediaOverScene };

    // The media has its own channel: its own zoom, spin, position, warp, trails and colour
    // (the Media* visual settings above), and is then blended over the scene.
    inline const juce::String mediaBlend { "mediaBlend" };
    inline const juce::String mediaTile { "mediaTile" };   // no longer used (replaced by mediaEdges); kept so old projects load
    inline const juce::StringArray mediaBlendNames { "Screen", "Add", "Normal", "Multiply", "Difference", "Lighten" };

    // Layer B: a second picture (image, video or camera) mixed into the media picture with
    // its own blend, opacity, zoom and position (the layerB* visual settings), before the
    // media channel's own zoom, spin, effects and trails, which then move both together.
    inline const juce::String layerBBlend { "layerBBlend" };
    inline const juce::StringArray layerBBlendNames { "Normal", "Add", "Screen", "Multiply", "Overlay", "Difference",
                                                      "Lighten", "Darken", "Luma Key" };

    // How a custom shader's picture goes over what's below it (same order as the media's).
    inline juce::String shaderBlend (int slot) { return "shader" + juce::String (slot + 1) + "Blend"; }

    // How the picture fits the screen, what fills the space around it, and whether black bars
    // baked into the file (vertical video in a landscape frame) are trimmed off.
    inline const juce::String mediaFit { "mediaFit" }, mediaEdges { "mediaEdges" }, mediaAutoCrop { "mediaAutoCrop" };
    inline const juce::StringArray mediaFitNames { "Fill", "Fit", "Stretch" };
    inline const juce::StringArray mediaEdgeNames { "Scene", "Mirror", "Repeat", "Blurred Copy" };
    enum MediaEdges { edgesScene, edgesMirror, edgesRepeat, edgesBlurred };
    inline const juce::StringArray mediaModeNames   { "Off", "Media", "Media + Scene" };
    inline const juce::StringArray mediaRotateNames { "None", "90 CW", "180", "90 CCW" };

    // Effects, in shader order: shape effects move the image, colour effects recolour it.
    // The index is what the shader receives, so only ever append to this list.
    inline const juce::StringArray effectNames { "None", "Zoom Pulse", "Ripple", "Swirl", "Kaleidoscope", "Mirror",
                                                 "Tile", "Pixelate", "Glitch", "Shake", "RGB Split", "Edge Glow",
                                                 "Hue Shift", "Palette Map", "Posterize", "Invert",
                                                 "Zoom Blur", "Bloom", "Halftone", "Scanlines", "Film Grain", "VHS",
                                                 "Vignette", "Duotone", "Threshold", "Strobe", "Light Leak", "Scope" };

    inline constexpr int numEffectLayers = 6;

    inline juce::String layerType (int layer)   { return "fx" + juce::String (layer + 1) + "Type"; }
    inline juce::String layerAmount (int layer) { return "fx" + juce::String (layer + 1) + "Amt"; }
    inline juce::String layerSource (int layer) { return "fx" + juce::String (layer + 1) + "Src"; }
    inline juce::String layerDepth (int layer)  { return "fx" + juce::String (layer + 1) + "Depth"; }

    struct DefaultLayer { int type; float amount; Source source; float depth; };
    inline constexpr DefaultLayer defaultLayers[numEffectLayers]
    {
        { 1,  0.0f, srcLow,   0.3f },   // Zoom Pulse on the bass
        { 10, 0.1f, srcOnset, 0.8f },   // RGB Split on hits
        { 0,  0.5f, srcNone,  0.5f },
        { 0,  0.5f, srcNone,  0.5f },
        { 0,  0.5f, srcNone,  0.5f },
        { 0,  0.5f, srcNone,  0.5f },
    };

    //==============================================================================
    // Analysis settings
    inline const juce::String inputGain   { "inputGain" };
    inline const juce::String attack      { "attack" };
    inline const juce::String release     { "release" };
    inline const juce::String sensitivity { "onsetSensitivity" };
    inline const juce::String fallbackBpm { "fallbackBpm" };
    inline const juce::String analyseBus  { "analyseBus" };

    //==============================================================================
    // Perform: momentary pads, blackout and the A/B crossfader. These belong to the
    // performance, not to a look, so presets, Randomise and Mutate leave them alone.
    inline const juce::String perfStrobe { "perfStrobe" }, perfInvert { "perfInvert" }, perfPunch { "perfPunch" },
                              perfFreeze { "perfFreeze" }, perfFlash { "perfFlash" };
    inline const juce::String strobeRate { "strobeRate" }, blackout { "blackout" }, blackoutFade { "blackoutFade" },
                              crossfade { "crossfade" }, crossfadeTime { "crossfadeTime" };
    inline const juce::StringArray crossfadeTimeNames { "Instant", "1 beat", "1 bar", "2 bars", "4 bars", "8 bars" };
    inline constexpr double crossfadeTimeBeats[] { 0.0, 1.0, -1.0, -2.0, -4.0, -8.0 };   // negative: bars
    inline const juce::StringArray strobeRateNames { "1/4", "1/8", "1/16", "1/32" };
    inline constexpr double strobeRatePerBeat[] { 1.0, 2.0, 4.0, 8.0 };

    //==============================================================================
    // Launching (see Launcher): presets, clips, Mutate and Randomise wait for the next beat or
    // bar, then change with a transition from the picture on screen. Clips can each have
    // their own transition.
    inline const juce::String launchQuantize { "launchQuantize" }, launchTransition { "launchTransition" },
                              launchLength { "launchLength" };
    inline const juce::StringArray launchQuantizeNames { "Off", "1 beat", "1 bar", "2 bars", "4 bars" };
    inline constexpr double launchQuantizeBeats[] { 0.0, 1.0, -1.0, -2.0, -4.0 };   // negative: bars
    inline const juce::StringArray launchTransitionNames { "Cut", "Fade", "Wipe", "Circle", "Dissolve", "Zoom", "Glitch", "Plasma", "Random" };
    inline constexpr int launchRandom = 8;   // the last one
    inline const juce::StringArray launchLengthNames { "1/4 beat", "1/2 beat", "1 beat", "2 beats", "1 bar", "2 bars", "4 bars" };
    inline constexpr double launchLengthBeats[] { 0.25, 0.5, 1.0, 2.0, -1.0, -2.0, -4.0 };   // negative: bars

    inline bool isPerformParameter (const juce::String& id)
    {
        return id.startsWith ("perf") || id == strobeRate || id == blackout || id == blackoutFade || id.startsWith ("crossfade")
            || id.startsWith ("launch");
    }

    //==============================================================================
    // Modulation matrix: each slot routes one source to one visual parameter.
    inline constexpr int numModSlots = 12;

    inline juce::String slotSource (int slot)      { return "mod" + juce::String (slot + 1) + "Src"; }
    inline juce::String slotDestination (int slot) { return "mod" + juce::String (slot + 1) + "Dst"; }
    inline juce::String slotAmount (int slot)      { return "mod" + juce::String (slot + 1) + "Amt"; }
    inline juce::String slotBothWays (int slot)    { return "mod" + juce::String (slot + 1) + "Both"; }   // swing down as well as up

    // Destinations: "None", the classic visual settings, each effect layer's amount, then the
    // visual settings added since (so saved routes keep their targets).
    inline juce::StringArray destinationNames()
    {
        juce::StringArray names { "None" };
        for (int v = 0; v < numClassicVisuals; ++v)
            names.add (visualNames[v]);
        for (int l = 0; l < numEffectLayers; ++l)
            names.add ("Layer " + juce::String (l + 1) + " Amount");
        for (int v = numClassicVisuals; v < numVisuals; ++v)
            names.add (visualNames[v]);
        return names;
    }

    inline int destinationForVisual (int visual) { return visual < numClassicVisuals ? visual + 1 : visual + 1 + numEffectLayers; }
    inline int destinationForLayer (int layer)   { return numClassicVisuals + 1 + layer; }

    // The visual setting a destination index refers to, or -1 (None, or a layer).
    inline int visualForDestination (int destination)
    {
        if (destination >= 1 && destination <= numClassicVisuals)
            return destination - 1;
        const auto later = destination - 1 - numEffectLayers;
        return later >= numClassicVisuals && later < numVisuals ? later : -1;
    }

    // A starting patch so the plugin reacts out of the box.
    struct DefaultRoute { Source source; int destination; float amount; };
    inline constexpr DefaultRoute defaultRoutes[numModSlots]
    {
        { srcLow,        zoom + 1,       0.35f },
        { srcOnset,      flash + 1,      0.6f  },
        { srcBrightness, hue + 1,        0.3f  },
        { srcHigh,       warp + 1,       0.4f  },
        { srcLevel,      brightness + 1, 0.3f  },
        { srcLow,        modelSize + 1,  0.25f },   // 3D models pulse with the bass
        { srcNone,       0,              0.0f  },
        { srcNone,       0,              0.0f  },
        { srcNone,       0,              0.0f  },
        { srcNone,       0,              0.0f  },
        { srcNone,       0,              0.0f  },
        { srcNone,       0,              0.0f  },
    };

    // Projects and presets from before each route had its own "both ways" switch: a route from
    // an LFO swung both ways when that LFO did (on by default). `value (id, fallback)` reads a
    // saved setting in its plain units, or returns the fallback if it wasn't saved.
    template <typename Value>
    std::array<bool, numModSlots> legacyBothWays (Value&& value)
    {
        std::array<bool, numModSlots> bothWays {};
        for (int s = 0; s < numModSlots; ++s)
        {
            const auto lfo = juce::roundToInt (value (slotSource (s), (float) defaultRoutes[s].source)) - srcLfo1;
            bothWays[(size_t) s] = juce::isPositiveAndBelow (lfo, numLfos) && value (lfoId (lfo, "Bipolar"), 1.0f) > 0.5f;
        }
        return bothWays;
    }

    //==============================================================================
    inline juce::AudioParameterFloatAttributes twoDecimals()
    {
        return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2); });
    }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("visual", "Visual", "|");
        for (int i = 0; i < numVisuals; ++i)
            group->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { visualIds[i], 1 },
                                                                          visualNames[i],
                                                                          juce::NormalisableRange<float> (0.0f, 1.0f),
                                                                          visualDefaults[i], twoDecimals()));

        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { scene, 1 }, "Scene", sceneNames, 0));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { palette, 1 }, "Palette", Palettes::names(), 0));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { particleCount, 1 }, "Particle Count", particleCountNames, 1));
        group->addChild (std::make_unique<juce::AudioParameterBool>   (juce::ParameterID { darkenCentre, 1 }, "Darken Centre", false));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { videoEchoOrient, 1 }, "Video Echo Orientation", videoEchoOrientNames, 0));
        group->addChild (std::make_unique<juce::AudioParameterBool>   (juce::ParameterID { filterBrighten, 1 }, "Filter Brighten", false));
        group->addChild (std::make_unique<juce::AudioParameterBool>   (juce::ParameterID { filterDarken, 1 }, "Filter Darken", false));
        group->addChild (std::make_unique<juce::AudioParameterBool>   (juce::ParameterID { filterSolarize, 1 }, "Filter Solarize", false));
        group->addChild (std::make_unique<juce::AudioParameterBool>   (juce::ParameterID { filterInvert, 1 }, "Filter Invert", false));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { waveShape, 1 }, "Wave Shape", waveShapeNames, 0));
        layout.add (std::move (group));

        auto cym = std::make_unique<juce::AudioProcessorParameterGroup> ("cymatics", "Cymatics", "|");
        {
            using Range = juce::NormalisableRange<float>;
            auto unit = [] (const char* label, int decimals)
            {
                return juce::AudioParameterFloatAttributes().withLabel (label)
                           .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); });
            };
            auto addFloat = [&] (const juce::String& id, const juce::String& name, Range range, float value,
                                 juce::AudioParameterFloatAttributes attributes = twoDecimals())
            {
                cym->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, value, attributes));
            };
            auto addChoice = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& names, int value)
            {
                cym->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, names, value));
            };

            addChoice (cymMode, "Cymatics Mode", cymModeNames, cymFaraday);
            addChoice (cymPitchSource, "Cymatics Pitch Source", cymPitchSourceNames, pitchAudio);
            addFloat (cymManualHz, "Cymatics Manual Frequency", Range (20.0f, 2000.0f, 0.0f, 0.3f), 220.0f, unit ("Hz", 0));
            addFloat (cymComplexity, "Cymatics Complexity", Range (0.0f, 1.0f), 0.6f);
            addChoice (cymSymmetry, "Cymatics Symmetry", cymSymmetryNames, 1);
            addFloat (cymResponse, "Cymatics Response Time", Range (10.0f, 1000.0f, 0.0f, 0.4f), 150.0f, unit ("ms", 0));
            addFloat (cymDecay, "Cymatics Decay", Range (50.0f, 4000.0f, 0.0f, 0.4f), 400.0f, unit ("ms", 0));
            addFloat (cymIdle, "Cymatics Idle Motion", Range (0.0f, 1.0f), 0.0f);
            addFloat (cymDamping, "Cymatics Edge Damping", Range (0.0f, 1.0f), 0.4f);
            addFloat (cymReflect, "Cymatics Reflectivity", Range (0.0f, 1.0f), 0.5f);
            addFloat (cymLiquidHue, "Cymatics Liquid Hue", Range (0.0f, 1.0f), 0.6f);
            addFloat (cymLiquidTone, "Cymatics Liquid Brightness", Range (0.0f, 1.0f), 0.15f);
            addFloat (cymSpin, "Cymatics Rotation Speed", Range (-1.0f, 1.0f), 0.0f);
            addFloat (cymShimmer, "Cymatics Shimmer", Range (0.0f, 1.0f), 0.4f);
            addFloat (cymGrain, "Cymatics Grain", Range (0.0f, 1.0f), 0.15f);
            addChoice (cymLightBlend, "Cymatics Light Blend", cymLightBlendNames, 0);
            addFloat (cymHarmonics, "Cymatics Harmonics", Range (0.0f, 1.0f), 0.0f);
            cym->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { cymSmooth, 1 }, "Cymatics Anti-aliasing", false));

            for (int l = 0; l < numCymLights; ++l)
            {
                const auto& d = defaultLights[l];
                const auto prefix = "Light " + juce::String (l + 1) + " ";
                Range aspect (0.2f, 5.0f);
                aspect.setSkewForCentre (1.0f);
                cym->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { cymLightId (l, "On"), 1 }, prefix + "On", d.on));
                addChoice (cymLightId (l, "Shape"), prefix + "Shape", cymShapeNames, d.shape);
                addFloat (cymLightId (l, "Height"), prefix + "Height", Range (0.1f, 3.0f), d.height);
                addFloat (cymLightId (l, "Aspect"), prefix + "Aspect", aspect, d.aspect);
                addFloat (cymLightId (l, "Rotation"), prefix + "Rotation", Range (-180.0f, 180.0f), d.rotation, unit ("deg", 0));
                addFloat (cymLightId (l, "Detail"), prefix + "Thickness", Range (0.0f, 1.0f), d.detail);
                cym->addChild (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { cymLightId (l, "Count"), 1 }, prefix + "Sides / Columns", 2, 12, d.count));
                cym->addChild (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { cymLightId (l, "Rows"), 1 }, prefix + "Rows", 1, 12, d.rows));
                addFloat (cymLightId (l, "Softness"), prefix + "Softness", Range (0.0f, 1.0f), d.softness);
                addFloat (cymLightId (l, "Hue"), prefix + "Hue", Range (0.0f, 1.0f), d.hue);
                addFloat (cymLightId (l, "Sat"), prefix + "Saturation", Range (0.0f, 1.0f), d.saturation);
                addFloat (cymLightId (l, "Kelvin"), prefix + "Temperature", Range (1500.0f, 12000.0f, 0.0f, 0.5f), d.kelvin, unit ("K", 0));
                addChoice (cymLightId (l, "Motion"), prefix + "Motion", cymMotionNames, motionNone);
                addChoice (cymLightId (l, "Rate"), prefix + "Motion Rate", divisionNames, 1);
                addFloat (cymLightId (l, "Travel"), prefix + "Motion Size", Range (0.0f, 1.0f), 0.3f);
                addFloat (cymLightId (l, "React"), prefix + "Audio React", Range (0.0f, 1.0f), 0.0f);
            }
        }
        layout.add (std::move (cym));

        auto cells = std::make_unique<juce::AudioProcessorParameterGroup> ("cells", "Cell Culture", "|");
        cells->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { cellBehaviour, 1 }, "Cells Behaviour", cellBehaviourNames, 0));
        cells->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { cellStain, 1 }, "Cells Microscope", cellStainNames, 0));
        cells->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { cellEyepiece, 1 }, "Cells Eyepiece", false));
        cells->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { cellNewCulture, 1 }, "Cells New Culture", false));
        layout.add (std::move (cells));

        auto cycle = std::make_unique<juce::AudioProcessorParameterGroup> ("cycle", "Auto Cycle", "|");
        cycle->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { cycleMode, 1 }, "Auto Cycle", cycleModeNames, 0));
        cycle->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { cycleLength, 1 }, "Cycle Every", cycleLengthNames, 3));
        cycle->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { transition, 1 }, "Transition",
                                                                      juce::NormalisableRange<float> (0.0f, 10.0f, 0.1f), 2.0f,
                                                                      juce::AudioParameterFloatAttributes().withLabel ("s")));
        cycle->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { transitionStyle, 1 }, "Transition Style", transitionStyleNames, 0));
        layout.add (std::move (cycle));

        auto media = std::make_unique<juce::AudioProcessorParameterGroup> ("media", "Media", "|");
        media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { mediaMode, 1 }, "Media Mode", mediaModeNames, 0));
        media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { mediaBlend, 1 }, "Media Blend", mediaBlendNames, 0));
        media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { layerBBlend, 1 }, "Layer B Blend", layerBBlendNames, 0));
        media->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { mediaTile, 1 }, "Media Tile", false));
        media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { mediaFit, 1 }, "Media Scaling", mediaFitNames, 0));
        media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { mediaEdges, 1 }, "Media Edges", mediaEdgeNames, 0));
        media->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { mediaAutoCrop, 1 }, "Media Auto-Crop Bars", true));
        media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { mediaRotate, 1 }, "Media Rotate", mediaRotateNames, 0));
        media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { modelStyle, 1 }, "Model Style", modelStyleNames, 0));

        for (int l = 0; l < numEffectLayers; ++l)
        {
            const auto prefix = "Layer " + juce::String (l + 1) + " ";
            const auto& d = defaultLayers[l];
            media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { layerType (l), 1 }, prefix + "Effect", effectNames, d.type));
            media->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { layerAmount (l), 1 }, prefix + "Amount",
                                                                          juce::NormalisableRange<float> (0.0f, 1.0f), d.amount, twoDecimals()));
            media->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { layerSource (l), 1 }, prefix + "React To", sourceNames, (int) d.source));
            media->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { layerDepth (l), 1 }, prefix + "Reaction",
                                                                          juce::NormalisableRange<float> (-1.0f, 1.0f), d.depth, twoDecimals()));
        }
        layout.add (std::move (media));

        auto shaders = std::make_unique<juce::AudioProcessorParameterGroup> ("shaders", "Shaders", "|");
        for (int slot = 0; slot < numShaderSlots; ++slot)
            shaders->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { shaderBlend (slot), 1 },
                                                                             "Shader " + juce::String (slot + 1) + " Blend", mediaBlendNames, 2));
        layout.add (std::move (shaders));

        auto clips = std::make_unique<juce::AudioProcessorParameterGroup> ("clips", "Clips", "|");
        clips->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { clipCycle, 1 }, "Clip Change", clipCycleNames, 0));
        clips->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { clipOrder, 1 }, "Clip Order", clipOrderNames, 0));
        layout.add (std::move (clips));

        auto overlay = std::make_unique<juce::AudioProcessorParameterGroup> ("overlay", "Overlay", "|");
        overlay->addChild (std::make_unique<juce::AudioParameterBool>   (juce::ParameterID { logoShow, 1 }, "Logo Show", false));
        overlay->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { logoPosition, 1 }, "Logo Position", overlayPositionNames, 8));
        overlay->addChild (std::make_unique<juce::AudioParameterFloat>  (juce::ParameterID { logoSize, 1 }, "Logo Size",
                                                                          juce::NormalisableRange<float> (0.0f, 1.0f), 0.25f, twoDecimals()));
        overlay->addChild (std::make_unique<juce::AudioParameterFloat>  (juce::ParameterID { logoOpacity, 1 }, "Logo Opacity",
                                                                          juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, twoDecimals()));
        overlay->addChild (std::make_unique<juce::AudioParameterFloat>  (juce::ParameterID { logoPulse, 1 }, "Logo Pulse",
                                                                          juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, twoDecimals()));
        overlay->addChild (std::make_unique<juce::AudioParameterBool>   (juce::ParameterID { textShow, 1 }, "Text Show", false));
        overlay->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { textPosition, 1 }, "Text Position", overlayPositionNames, 7));
        overlay->addChild (std::make_unique<juce::AudioParameterFloat>  (juce::ParameterID { textSize, 1 }, "Text Size",
                                                                          juce::NormalisableRange<float> (0.0f, 1.0f), 0.3f, twoDecimals()));
        overlay->addChild (std::make_unique<juce::AudioParameterFloat>  (juce::ParameterID { textOpacity, 1 }, "Text Opacity",
                                                                          juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, twoDecimals()));
        overlay->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { textMotion, 1 }, "Text Motion", textMotionNames, 0));
        overlay->addChild (std::make_unique<juce::AudioParameterFloat>  (juce::ParameterID { textReact, 1 }, "Text React",
                                                                          juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, twoDecimals()));
        overlay->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { textColour, 1 }, "Text Colour", textColourNames, 0));
        overlay->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { textAdvance, 1 }, "Text Cue Advance", textAdvanceNames, 0));
        overlay->addChild (std::make_unique<juce::AudioParameterBool>   (juce::ParameterID { textNextCue, 1 }, "Text Next Cue", false));
        layout.add (std::move (overlay));

        auto analysis = std::make_unique<juce::AudioProcessorParameterGroup> ("analysis", "Analysis", "|");
        analysis->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { inputGain, 1 }, "Input Gain",
                                                                         juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                                                                         juce::AudioParameterFloatAttributes().withLabel ("dB")));
        analysis->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { attack, 1 }, "Attack",
                                                                         juce::NormalisableRange<float> (1.0f, 500.0f, 0.1f, 0.4f), 10.0f,
                                                                         juce::AudioParameterFloatAttributes().withLabel ("ms")));
        analysis->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { release, 1 }, "Release",
                                                                         juce::NormalisableRange<float> (10.0f, 2000.0f, 0.1f, 0.4f), 250.0f,
                                                                         juce::AudioParameterFloatAttributes().withLabel ("ms")));
        analysis->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { sensitivity, 1 }, "Onset Sensitivity",
                                                                         juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f, twoDecimals()));
        analysis->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { fallbackBpm, 1 }, "Fallback BPM",
                                                                         juce::NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f));
        analysis->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { analyseBus, 1 }, "Analyse",
                                                                          juce::StringArray { "Main Input", "Sidechain" }, 0));
        layout.add (std::move (analysis));

        auto modulators = std::make_unique<juce::AudioProcessorParameterGroup> ("modulators", "Modulators", "|");
        for (int n = 0; n < numLfos; ++n)
        {
            const auto prefix = "LFO " + juce::String (n + 1) + " ";
            modulators->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { lfoId (n, "Shape"), 1 }, prefix + "Shape",
                                                                                lfoShapeNames, n == 1 ? shapeTriangle : (n == 2 ? shapeSmoothRandom : shapeSine)));
            modulators->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { lfoId (n, "Timing"), 1 }, prefix + "Timing",
                                                                                lfoTimingNames, 0));
            modulators->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { lfoId (n, "Div"), 1 }, prefix + "Rate (Sync)",
                                                                                divisionNames, n == 0 ? 3 : (n == 1 ? 2 : 4)));
            modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { lfoId (n, "Hz"), 1 }, prefix + "Rate (Free)",
                                                                               juce::NormalisableRange<float> (0.02f, 10.0f, 0.0f, 0.3f), 0.25f,
                                                                               juce::AudioParameterFloatAttributes().withLabel ("Hz")
                                                                                   .withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 1.0f ? 2 : 1); })));
            modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { lfoId (n, "Phase"), 1 }, prefix + "Phase",
                                                                               juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, twoDecimals()));
            // "Both ways" used to belong to each LFO; each route has it now. Kept, hidden from
            // automation, so older projects and presets can still be read (see legacyBothWays).
            modulators->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { lfoId (n, "Bipolar"), 1 }, prefix + "Both Ways (old)", true,
                                                                              juce::AudioParameterBoolAttributes().withAutomatable (false)));
            modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { lfoId (n, "Depth"), 1 }, prefix + "Depth",
                                                                               juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, twoDecimals()));
        }

        modulators->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { stepsLength, 1 }, "Steps Length", stepsLengthNames, 6));
        modulators->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { stepsRate, 1 }, "Steps Rate", divisionNames, 5));
        modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { stepsGlide, 1 }, "Steps Glide",
                                                                           juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, twoDecimals()));
        modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { stepsDepth, 1 }, "Steps Depth",
                                                                           juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, twoDecimals()));
        for (int i = 0; i < maxSteps; ++i)
            modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { stepId (i), 1 }, "Step " + juce::String (i + 1),
                                                                               juce::NormalisableRange<float> (0.0f, 1.0f), defaultSteps[i], twoDecimals()));

        modulators->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { envTrigger, 1 }, "Envelope Trigger", envTriggerNames, 0));
        modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { envDepth, 1 }, "Envelope Depth",
                                                                           juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, twoDecimals()));
        modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { envAttack, 1 }, "Envelope Attack",
                                                                           juce::NormalisableRange<float> (0.0f, 2.0f, 0.0f, 0.4f), 0.01f,
                                                                           juce::AudioParameterFloatAttributes().withLabel ("s")
                                                                               .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2); })));
        modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { envDecay, 1 }, "Envelope Decay",
                                                                           juce::NormalisableRange<float> (0.02f, 4.0f, 0.0f, 0.4f), 0.4f,
                                                                           juce::AudioParameterFloatAttributes().withLabel ("s")
                                                                               .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2); })));
        modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { macro1, 1 }, "Macro 1",
                                                                           juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, twoDecimals()));
        modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { macro2, 1 }, "Macro 2",
                                                                           juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, twoDecimals()));
        for (int m = 2; m < numMacros; ++m)
            modulators->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { macroId (m), 1 }, "Macro " + juce::String (m + 1),
                                                                               juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, twoDecimals()));
        layout.add (std::move (modulators));

        auto mod = std::make_unique<juce::AudioProcessorParameterGroup> ("mod", "Modulation", "|");
        for (int s = 0; s < numModSlots; ++s)
        {
            auto prefix = "Mod " + juce::String (s + 1) + " ";
            mod->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { slotSource (s), 1 }, prefix + "Source",
                                                                         sourceNames, (int) defaultRoutes[s].source));
            mod->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { slotDestination (s), 1 }, prefix + "Destination",
                                                                         destinationNames(), defaultRoutes[s].destination));
            mod->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { slotAmount (s), 1 }, prefix + "Amount",
                                                                        juce::NormalisableRange<float> (-1.0f, 1.0f), defaultRoutes[s].amount, twoDecimals()));
        }
        for (int s = 0; s < numModSlots; ++s)   // added later, so after the others
            mod->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { slotBothWays (s), 1 },
                                                                       "Mod " + juce::String (s + 1) + " Both Ways", false));
        layout.add (std::move (mod));

        auto perform = std::make_unique<juce::AudioProcessorParameterGroup> ("perform", "Perform", "|");
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { perfStrobe, 1 }, "Strobe", false));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { perfInvert, 1 }, "Invert", false));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { perfPunch, 1 }, "Zoom Punch", false));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { perfFreeze, 1 }, "Freeze", false));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { perfFlash, 1 }, "White Flash", false));
        perform->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { strobeRate, 1 }, "Strobe Rate", strobeRateNames, 2));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { blackout, 1 }, "Blackout", false));
        perform->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { blackoutFade, 1 }, "Blackout Fade",
                                                                        juce::NormalisableRange<float> (0.0f, 4.0f, 0.0f, 0.6f), 1.0f,
                                                                        juce::AudioParameterFloatAttributes().withLabel ("s")
                                                                            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " s"; })));
        perform->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { crossfade, 1 }, "Crossfade",
                                                                        juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, twoDecimals()));
        perform->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { crossfadeTime, 1 }, "Crossfade Time", crossfadeTimeNames, 2));
        perform->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { launchQuantize, 1 }, "Launch Quantize", launchQuantizeNames, 1));
        perform->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { launchTransition, 1 }, "Launch Transition", launchTransitionNames, 1));
        perform->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { launchLength, 1 }, "Launch Transition Length", launchLengthNames, 2));
        layout.add (std::move (perform));

        return layout;
    }
}
