#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Every parameter here is host-automatable, MIDI-learnable and addressable over OSC
// as /lumen/<id> (normalised 0..1) or /lumen/<id>/raw (real value).
namespace Params
{
    //==============================================================================
    // Visual parameters: the base values that modulation is added on top of.
    enum Visual { zoom, rotation, warp, kaleido, hue, saturation, brightness, flash, speed, complexity, numVisuals };

    inline const juce::StringArray visualIds   { "zoom", "rotation", "warp", "kaleido", "hue",
                                                 "saturation", "brightness", "flash", "speed", "complexity" };
    inline const juce::StringArray visualNames { "Zoom", "Rotation", "Warp", "Kaleido", "Hue",
                                                 "Saturation", "Brightness", "Flash", "Speed", "Complexity" };
    inline constexpr float visualDefaults[numVisuals] { 0.5f, 0.5f, 0.2f, 0.3f, 0.0f,
                                                        0.7f, 0.6f, 0.0f, 0.3f, 0.5f };

    //==============================================================================
    // Audio cues produced by the analyser. All are 0..1.
    enum Source { srcNone, srcLevel, srcLow, srcMid, srcHigh, srcOnset, srcBrightness, srcBeat, srcBar, numSources };

    inline const juce::StringArray sourceNames { "None", "Level", "Low", "Mid", "High",
                                                 "Onset", "Brightness", "Beat Ramp", "Bar Ramp" };

    //==============================================================================
    // Analysis settings
    inline const juce::String inputGain   { "inputGain" };
    inline const juce::String attack      { "attack" };
    inline const juce::String release     { "release" };
    inline const juce::String sensitivity { "onsetSensitivity" };
    inline const juce::String fallbackBpm { "fallbackBpm" };
    inline const juce::String analyseBus  { "analyseBus" };

    //==============================================================================
    // Modulation matrix: each slot routes one source to one visual parameter.
    inline constexpr int numModSlots = 8;

    inline juce::String slotSource (int slot)      { return "mod" + juce::String (slot + 1) + "Src"; }
    inline juce::String slotDestination (int slot) { return "mod" + juce::String (slot + 1) + "Dst"; }
    inline juce::String slotAmount (int slot)      { return "mod" + juce::String (slot + 1) + "Amt"; }

    inline juce::StringArray destinationNames()
    {
        juce::StringArray names { "None" };
        names.addArray (visualNames);
        return names;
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
        { srcNone,       0,              0.0f  },
        { srcNone,       0,              0.0f  },
        { srcNone,       0,              0.0f  },
    };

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
        layout.add (std::move (group));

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
        layout.add (std::move (mod));

        return layout;
    }
}
