#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AudioAnalyzer.h"
#include "Parameters.h"

// Modulation sources that move settings on their own, alongside the audio cues:
//
//   LFO 1-3    a repeating wave (sine, triangle, saws, square, random steps or smooth
//              random), synced to the tempo or free-running in Hz
//   Steps      a step sequencer: up to 16 values played in time, with optional glide
//   Envelope   rises and falls on each hit, beat or bar
//   Macro 1-8  plain knobs, so one MIDI control can drive several routes at once
//
// Each is worked out from the clock and the analyser whenever it's asked for, so every
// thread (the renderer, the stage window, the sidebar) sees the same value without any
// shared state. Values are 0..1, or -1..1 for a route set to swing "both ways": up and down
// around where the setting is, rather than only up.
class Modulators
{
public:
    Modulators (juce::AudioProcessorValueTreeState&, const AudioAnalyzer&);

    // Any thread. `source` is a Params::Source at or after Params::srcLfo1. Depth is applied:
    // it scales 0..1 toward 0, and -1..1 (bothWays) toward the middle.
    float getValue (int source, bool bothWays = false) const;

private:
    float lfo (int index) const;
    float steps() const;
    float envelope() const;

    const AudioAnalyzer& analyzer;

    struct Lfo
    {
        std::atomic<float>* shape = nullptr;
        std::atomic<float>* timing = nullptr;
        std::atomic<float>* division = nullptr;
        std::atomic<float>* hz = nullptr;
        std::atomic<float>* phase = nullptr;
        std::atomic<float>* depth = nullptr;
    };
    std::array<Lfo, Params::numLfos> lfos;

    std::array<std::atomic<float>*, Params::maxSteps> stepValues {};
    std::atomic<float>* stepsLength = nullptr;
    std::atomic<float>* stepsRate = nullptr;
    std::atomic<float>* stepsGlide = nullptr;
    std::atomic<float>* stepsDepth = nullptr;

    std::atomic<float>* envTrigger = nullptr;
    std::atomic<float>* envAttack = nullptr;
    std::atomic<float>* envDecay = nullptr;
    std::atomic<float>* envDepth = nullptr;

    std::atomic<float>* macros[Params::numMacros] {};

    JUCE_DECLARE_NON_COPYABLE (Modulators)
};
