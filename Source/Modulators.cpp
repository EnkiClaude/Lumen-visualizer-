#include "Modulators.h"

namespace
{
    // Repeatable "random" value for a whole number (a step of the random shapes).
    float hash (double x)
    {
        const auto v = std::sin (x * 12.9898 + 78.233) * 43758.5453;
        return (float) (v - std::floor (v));
    }

    float smoothstep (float t)
    {
        return t * t * (3.0f - 2.0f * t);
    }

    double secondsNow()
    {
        return juce::Time::getMillisecondCounterHiRes() * 0.001;
    }

    template <typename Array>
    int indexOf (const std::atomic<float>* param, const Array& array)
    {
        return juce::jlimit (0, (int) std::size (array) - 1, (int) param->load());
    }
}

Modulators::Modulators (juce::AudioProcessorValueTreeState& state, const AudioAnalyzer& a) : analyzer (a)
{
    for (int n = 0; n < Params::numLfos; ++n)
    {
        auto& l = lfos[(size_t) n];
        l.shape    = state.getRawParameterValue (Params::lfoId (n, "Shape"));
        l.timing   = state.getRawParameterValue (Params::lfoId (n, "Timing"));
        l.division = state.getRawParameterValue (Params::lfoId (n, "Div"));
        l.hz       = state.getRawParameterValue (Params::lfoId (n, "Hz"));
        l.phase    = state.getRawParameterValue (Params::lfoId (n, "Phase"));
        l.depth    = state.getRawParameterValue (Params::lfoId (n, "Depth"));
    }

    for (int i = 0; i < Params::maxSteps; ++i)
        stepValues[(size_t) i] = state.getRawParameterValue (Params::stepId (i));

    stepsLength = state.getRawParameterValue (Params::stepsLength);
    stepsRate   = state.getRawParameterValue (Params::stepsRate);
    stepsGlide  = state.getRawParameterValue (Params::stepsGlide);
    stepsDepth  = state.getRawParameterValue (Params::stepsDepth);
    envTrigger  = state.getRawParameterValue (Params::envTrigger);
    envAttack   = state.getRawParameterValue (Params::envAttack);
    envDecay    = state.getRawParameterValue (Params::envDecay);
    envDepth    = state.getRawParameterValue (Params::envDepth);
    for (int m = 0; m < Params::numMacros; ++m)
        macros[m] = state.getRawParameterValue (Params::macroId (m));
}

float Modulators::getValue (int source, bool bothWays) const
{
    // The raw 0..1 value and its depth.
    auto withDepth = [bothWays] (float value, float depth)
    {
        return bothWays ? (value * 2.0f - 1.0f) * depth : value * depth;
    };

    switch (source)
    {
        case Params::srcLfo1:     return withDepth (lfo (0), lfos[0].depth->load());
        case Params::srcLfo2:     return withDepth (lfo (1), lfos[1].depth->load());
        case Params::srcLfo3:     return withDepth (lfo (2), lfos[2].depth->load());
        case Params::srcSteps:    return withDepth (steps(), stepsDepth->load());
        case Params::srcEnvelope: return withDepth (envelope(), envDepth->load());
        case Params::srcMacro1: case Params::srcMacro2:
        case Params::srcMacro3: case Params::srcMacro4: case Params::srcMacro5:
        case Params::srcMacro6: case Params::srcMacro7: case Params::srcMacro8:
            return withDepth (macros[Params::sourceMacro (source)]->load(), 1.0f);
        default:                  return 0.0f;
    }
}

float Modulators::lfo (int index) const
{
    const auto& l = lfos[(size_t) index];

    // Cycles so far: in tempo divisions, or in seconds at the free rate.
    const auto cycles = l.timing->load() < 0.5f
                          ? analyzer.getBeatsNow() / Params::divisionBeats[indexOf (l.division, Params::divisionBeats)]
                          : secondsNow() * (double) l.hz->load();

    const auto position = cycles + (double) l.phase->load();
    const auto cycle = std::floor (position);
    const auto p = (float) (position - cycle);
    const auto seed = cycle + index * 101.0;

    switch ((int) l.shape->load())
    {
        case Params::shapeSine:         return 0.5f - 0.5f * std::cos (p * juce::MathConstants<float>::twoPi);
        case Params::shapeTriangle:     return 1.0f - std::abs (1.0f - 2.0f * p);
        case Params::shapeSawUp:        return p;
        case Params::shapeSawDown:      return 1.0f - p;
        case Params::shapeSquare:       return p < 0.5f ? 1.0f : 0.0f;
        case Params::shapeRandom:       return hash (seed);
        case Params::shapeSmoothRandom: return juce::jmap (smoothstep (p), hash (seed), hash (seed + 1.0));
        default:                        return 0.0f;
    }
}

float Modulators::steps() const
{
    const auto length = Params::stepsLengths[indexOf (stepsLength, Params::stepsLengths)];
    const auto position = analyzer.getBeatsNow() / Params::divisionBeats[indexOf (stepsRate, Params::divisionBeats)];
    const auto whole = (juce::int64) std::floor (position);
    const auto step = (int) (((whole % length) + length) % length);
    const auto f = (float) (position - std::floor (position));

    const auto value = stepValues[(size_t) step]->load();
    const auto glide = stepsGlide->load();

    // Glide: slide into the next step over the last part of this one.
    if (glide > 0.001f && f > 1.0f - glide)
    {
        const auto next = stepValues[(size_t) ((step + 1) % length)]->load();
        return juce::jmap (smoothstep ((f - (1.0f - glide)) / glide), value, next);
    }

    return value;
}

float Modulators::envelope() const
{
    // Seconds since the last trigger: a detected hit (any, or a kick, snare or hat), or the
    // start of each beat/bar.
    const auto trigger = indexOf (envTrigger, Params::envTriggerBeats);
    const auto beatsPerTrigger = Params::envTriggerBeats[trigger];
    double seconds;

    if (beatsPerTrigger <= 0.0)
    {
        const auto lastHit = trigger >= Params::envTriggerFirstDrum ? analyzer.getLastDrumTime (trigger - Params::envTriggerFirstDrum)
                                                                    : analyzer.getLastOnsetTime();
        seconds = (juce::Time::getMillisecondCounterHiRes() - lastHit) * 0.001;
    }
    else
    {
        const auto position = analyzer.getBeatsNow() / beatsPerTrigger;
        seconds = (position - std::floor (position)) * beatsPerTrigger * 60.0 / juce::jmax (1.0, analyzer.getBpm());
    }

    const auto attack = (double) envAttack->load();
    const auto decay = (double) juce::jmax (0.01f, envDecay->load());

    if (seconds < 0.0)
        return 0.0f;

    if (seconds < attack)
        return (float) (seconds / attack);

    return (float) std::exp (-4.0 * (seconds - attack) / decay);   // about 2% left after the decay time
}
