#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Maps MIDI CCs and notes (any channel) to plugin parameters.
//
// Arm a parameter with startLearning(), then move a hardware control or hit a pad: the next
// CC or note that arrives is bound to it. Mappings are saved with the plugin state.
//
// Switches (like the Perform pads) follow the control: on while a note or button is held.
// Toggles (Blackout) flip each time it's pressed instead. Other settings take a CC's value,
// or a note's velocity.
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
    juce::String getMappingFor (const juce::String& paramID) const;   // e.g. "Ch1 CC74", "Ch10 C1", or empty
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

    // Keys: channel * 128 + CC number, then noteKeys + channel * 128 + note number.
    static constexpr int noteKeys = 16 * 128;
    static constexpr int numKeys = 2 * noteKeys;

    void handle (int key, float value, bool pressed, bool released);
    std::vector<bool> isSwitch, isToggle;   // per parameter
    std::array<bool, numKeys> held {};      // audio thread: last press state, for toggles

    std::vector<juce::RangedAudioParameter*> params;
    std::array<std::atomic<int>, numKeys> map;
    std::atomic<int> learnTarget { -1 };
    std::atomic<int> changeCount { 0 };
};
