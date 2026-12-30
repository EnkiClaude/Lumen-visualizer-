#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "IsfShader.h"
#include "Parameters.h"

// Custom shaders: three slots, each holding an ISF shader (see IsfShader) that works on the
// picture (a filter) or draws its own over it (a generator), after the scene and media and
// before the finishing touches. Lumen comes with some; more go in the Shaders folder
// (~/Library/Application Support/Lumen/Shaders on a Mac), and any ISF file can be loaded.
//
// Each slot's Mix and its A to D sliders are parameters (Params::shaderMix, shaderInput),
// so they automate, MIDI-learn and take routes and macros like any setting; A to D drive the
// shader's first four float inputs over their ranges. Its other inputs are set in the sidebar.
//
// Quality: Low, Medium, High and Ultra draw custom shaders at 50%, 75%, 100% and 100% of the
// picture's resolution, and tell them the tier (LUMEN_QUALITY) so built-in ones take more or
// fewer steps. Auto picks a tier from how long the shaders take on the graphics chip, never
// going above High. A slot that takes far too long even at Low is switched off ("too heavy
// for this computer") rather than stalling the show; Retry switches it back on.
//
// The message thread edits the slots; the renderers read them (getSlot) and report back.
class CustomShaders
{
public:
    explicit CustomShaders (juce::AudioProcessorValueTreeState&);

    static constexpr int numSlots = Params::numShaderSlots;

    // The library: the built-in shaders, then the ones in the Shaders folder.
    struct Entry
    {
        juce::String id;     // "builtin:Name", or a file's full path
        juce::String name;
        bool builtIn = false, filter = false;
        juce::String description;
    };
    const std::vector<Entry>& library() const noexcept { return entries; }
    void rescan();
    juce::File getFolder() const;

    // Slots (message thread). Loading sets the A to D sliders to the shader's own defaults.
    bool load (int slot, const juce::String& id, juce::String& error);
    void clear (int slot);
    void retry (int slot);
    void setInput (int slot, const juce::String& name, std::array<float, 4> value);

    struct Slot
    {
        juce::String id, name;
        std::shared_ptr<const IsfShader> shader;
        std::map<juce::String, std::array<float, 4>> values;   // inputs set in the sidebar
        int version = 0;            // changes when the shader changes (recompile)
        int retries = 0;            // changes on Retry
        double loadedMs = 0.0;      // when it was loaded: its TIME counts from here, the same in every view
    };
    Slot getSlot (int slot) const;   // any thread: a copy

    // Renderers report each slot's state; the sidebar shows it.
    struct Status
    {
        float gpuMs = 0.0f;         // drawing time per frame, smoothed
        bool tooHeavy = false;      // switched off by the safety cut
        juce::String error;         // didn't compile on this computer
        int version = -1;
    };
    void report (int slot, const Status&);
    Status getStatus (int slot) const;

    // Quality: 0 Auto, then Low, Medium, High, Ultra. Auto's choice is in autoTier (0 Low .. 2 High).
    static inline const juce::StringArray qualityNames { "Auto", "Low", "Medium", "High", "Ultra" };
    static constexpr float tierScales[] { 0.5f, 0.75f, 1.0f, 1.0f };
    std::atomic<int> quality { 0 }, autoTier { 2 };

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);
    juce::String getMissingName (int slot) const;   // a project's shader that couldn't be loaded, or empty
    static inline const juce::Identifier treeType { "Shaders" };

    // A built-in shader's source (exposed for tests)
    static juce::String builtInSource (const juce::String& name);

private:
    bool readSource (const juce::String& id, juce::String& fragment, juce::String& vertex, juce::String& error) const;

    juce::AudioProcessorValueTreeState& state;
    std::vector<Entry> entries;

    // A project's shaders that couldn't be loaded, kept so that saving again doesn't lose them
    // (until something else goes in the slot). Under the lock.
    std::array<juce::ValueTree, numSlots> unloaded;

    mutable juce::SpinLock lock;
    std::array<Slot, numSlots> slots;
    std::array<Status, numSlots> statuses;
    int nextVersion = 1;

    JUCE_DECLARE_NON_COPYABLE (CustomShaders)
};
