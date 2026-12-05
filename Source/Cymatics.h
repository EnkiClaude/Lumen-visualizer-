#pragma once

#include <juce_graphics/juce_graphics.h>
#include <array>
#include <vector>

// The Cymatics scene's physics, worked out on the CPU and drawn by CymaticsRenderer.
//
// A thin layer of liquid (or a soap film) sits in a round dish on a speaker. Driven at a
// pitch, its surface settles into a standing wave. Two models of that surface:
//
//  Membrane  The surface as a drum skin of radius R, fixed at the rim. Its standing waves
//            are the circular membrane's modes:
//                z(r, θ) = J_m (j_mn · r / R) · cos (m·θ + φ)
//            J_m is the Bessel function of order m and j_mn its n-th zero, so each mode is
//            still at the rim. m counts the lobes around, n the rings out. A mode rings at a
//            frequency proportional to j_mn, so higher notes pick modes with more rings and
//            lobes.
//
//  Faraday   A liquid shaken up and down makes waves at half the drive frequency (Faraday's
//            subharmonic). The pattern is a sum of N plane waves at evenly spaced angles:
//                z = Σ cos (k · (x·cos θ_i + y·sin θ_i))
//            N = 2 gives squares, 3 hexagons, 4 and up quasicrystals. The wavelength follows
//            the dispersion relation for deep water with surface tension,
//                ω² = g·k + (σ/ρ)·k³,
//            solved for k at ω = 2π·f/2, then scaled into what fits the dish on screen.
//
// Pitch picks the two nearest modes (or wavelengths) and blends them, so a glide morphs
// instead of jumping. Each mode's amplitude follows its target through a one-pole smoother:
// a new pattern builds up over the Response time while the old one dies away, and the whole
// surface settles flat over the Decay time when the sound stops.
//
// The motion is shown slowed down. Real waves at hundreds of Hz can't be drawn at 60 frames a
// second (they'd strobe), so pitch sets the pattern's shape and the surface "breathes" at a
// visible rate (Shimmer), the way it looks on camera.
//
// One copy is shared by the preview and the stage window, so both show the same surface:
// whichever draws first moves it on, as VisualClock does. Any thread but the audio thread.
class Cymatics
{
public:
    static constexpr int maxOrder = 12;   // m = 0..12
    static constexpr int maxRing = 8;     // n = 1..8
    static constexpr int numOrders = maxOrder + 1;
    static constexpr int maxVoices = 8;   // modes drawn at once, per model
    static constexpr int maxPartials = 4; // extra pitches (Harmonics): chord notes or overtones
    static constexpr int numLights = 4;

    // j_mn, the n-th positive zero of J_m (n from 1).
    static float besselZero (int m, int n);

    // J_m (x), sampled for the shader: numOrders rows of tableSize values over 0..tableRange.
    static constexpr int tableSize = 1024;
    static constexpr float tableRange = 48.0f;
    static const std::vector<float>& besselTable();

    struct LightInputs
    {
        bool on = false;
        int shape = 0;
        float x = 0.0f, y = 0.0f;         // dish radii from the centre
        float height = 1.0f, size = 0.3f, aspect = 1.0f, rotationDegrees = 0.0f;
        float detail = 0.2f, softness = 0.1f, intensity = 1.0f;
        int count = 4, rows = 3;
        float hue = 0.0f, saturation = 0.0f, kelvin = 6500.0f;
        int motion = 0;
        double motionBeats = 16.0;        // one trip round, in beats
        float travel = 0.3f, react = 0.0f;
    };

    struct Inputs
    {
        float pitchHz = 220.0f;
        float drive = 0.0f;               // 0..1: how hard the speaker is pushing

        // Harmonics: more pitches, each adding the mode nearest its own pitch, at partialAmp
        // (0..1, relative to the main pitch) times harmonics (0..1). From the other keys of a
        // chord, or the strongest peaks in the sound's spectrum (its overtones and chord notes).
        std::array<float, maxPartials> partialHz {}, partialAmp {};
        float harmonics = 0.0f;
        int mode = 1;                     // Params::CymMode
        float mix = 0.0f;                 // Membrane (0) to Faraday (1), in Blend mode
        float complexity = 0.6f;
        int symmetry = 3;                 // Faraday: plane waves, 2..8
        float responseMs = 150.0f, decayMs = 400.0f;
        float spin = 0.0f, shimmer = 0.4f;
        double beats = 0.0;               // for tempo-synced light motion
        float level = 0.0f, onset = 0.0f; // for the lights' audio reaction
        std::array<LightInputs, numLights> lights;
    };

    // One mode on its way to the shader.
    //  Membrane: a = m, b = j_mn, c = the scale that makes its peak 1, phase = φ.
    //  Faraday:  a = k (radians per dish radius), b and c unused.
    struct Voice { float a = 0.0f, b = 0.0f, c = 1.0f, phase = 0.0f, amp = 0.0f; };

    struct Light
    {
        bool on = false;
        int shape = 0;
        float x = 0.0f, y = 0.0f, height = 1.0f;
        float sizeX = 0.3f, sizeY = 0.3f, rotation = 0.0f;   // radians
        float detail = 0.2f, softness = 0.1f;
        float count = 4.0f, rows = 3.0f;
        float red = 1.0f, green = 1.0f, blue = 1.0f;          // colour times intensity
    };

    struct Frame
    {
        std::array<Voice, maxVoices> membrane, faraday;
        int numMembrane = 0, numFaraday = 0;
        float membraneWeight = 0.0f, faradayWeight = 1.0f;
        float energy = 0.0f;              // the summed amplitudes: 0 when the surface is still
        float rotation = 0.0f;            // the pattern's turn, radians
        float shimmerPhase = 0.0f, shimmer = 0.4f;
        int symmetry = 3;
        std::array<Light, numLights> lights;
    };

    Frame advance (double nowMs, const Inputs&);

    // The lights as last drawn (after motion and audio reaction), for the sidebar's light panel.
    std::array<Light, numLights> getLastLights() const;

private:
    struct Slot { int key = -1; float amp = 0.0f, target = 0.0f, phase = 0.0f; bool selected = false; };
    using Slots = std::array<Slot, 12>;   // room for the wanted modes and those fading out

    void setTargets (Slots&, const int* keys, const float* weights, int count, float drive);
    void smooth (Slots&, float dt, float responseMs, float decayMs);

    mutable juce::SpinLock lock;
    std::array<Light, numLights> lastLights;
    double lastMs = 0.0;
    Slots membraneSlots, faradaySlots;
    float membraneWeight = 0.0f, faradayWeight = 1.0f;
    float rotation = 0.0f, shimmerPhase = 0.0f;
    juce::Random random;
};
