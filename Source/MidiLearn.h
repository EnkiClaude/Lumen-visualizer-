#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Maps MIDI CCs (any channel) to plugin parameters.
//
// Arm a parameter with startLearning(), then move a hardware control: the next CC
// that arrives is bound to it. Mappings are saved with the plugin state.
class MidiLearn
{
public:
    explicit MidiLearn (juce::AudioProcessor& processor);

    // Message thread
    void startLearning (const juce::String& paramID);
    void cancelLearning();
    juce::String getLearningTarget() const;
    void clearMapping (const juce::String& paramID);
    void clearAll();
    juce::String getMappingFor (const juce::String& paramID) const;   // e.g. "Ch1 CC74", or empty
    juce::StringArray describeMappings() const;
    int getChangeCount() const noexcept { return changeCount.load(); }

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);

    // Audio thread
    void processMidi (const juce::MidiBuffer&);

    static inline const juce::Identifier treeType { "MidiMappings" };

private:
    int indexOf (const juce::String& paramID) const;
    static juce::String describeKey (int key);

    static constexpr int numKeys = 16 * 128;   // channel * 128 + cc

    std::vector<juce::RangedAudioParameter*> params;
    std::array<std::atomic<int>, numKeys> map;
    std::atomic<int> learnTarget { -1 };
    std::atomic<int> changeCount { 0 };
};
