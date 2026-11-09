#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Saves and recalls "looks": every parameter except the audio-analysis setup (input gain,
// smoothing, onset sensitivity, free BPM, analysed bus) and clip-list playback, which belong
// to the room and the set rather than the look. Media files aren't part of a preset; the
// clip list handles those.
//
// Factory presets are built in; user presets are XML files in
// ~/Library/Application Support/Lumen/Presets (or the platform equivalent), so every
// Lumen instance and DAW shares them.
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState&);

    struct Entry
    {
        juce::String name;
        bool factory = false;
    };

    // Message thread. list() is cached; rescan() re-reads the folder (done after save/remove).
    const std::vector<Entry>& list() const noexcept { return entries; }
    void rescan();
    bool load (const juce::String& name);
    bool loadIndex (int index);              // position in list(), e.g. from MIDI Program Change
    void step (int delta);
    bool save (const juce::String& name, juce::String& error);
    bool remove (const juce::String& name);

    juce::String getCurrentName() const      { return currentName; }
    bool isModified() const;                 // current values differ from the loaded preset
    juce::File getFolder() const;

    // Remembered with the plugin state so a project reopens showing its preset.
    void restoreCurrent (const juce::String& name);

    static bool isLookParameter (const juce::String& paramID);

    using Values = std::map<juce::String, float>;   // parameter ID -> real (not 0..1) value
    Values capture() const;                                             // the current look
    std::optional<Values> valuesFor (const juce::String& name) const;   // a preset's look

private:
    void apply (const Values&);
    juce::File fileFor (const juce::String& name) const;

    juce::AudioProcessorValueTreeState& state;
    juce::String currentName;
    Values currentValues;
    std::vector<Entry> entries;

    JUCE_DECLARE_NON_COPYABLE (PresetManager)
};
