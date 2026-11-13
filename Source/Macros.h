#pragma once

#include "Parameters.h"

// Macros: eight knobs on the Perform tab, each driving any number of settings over its own
// range, like the macro knobs on an Ableton rack. At 0 a setting sits at its From value, at 1
// at its To, in between in proportion. While a setting is assigned to a macro, the macro sets
// it (its own slider is overridden), and routes still add their modulation on top.
//
// The knobs are parameters (macro1..macro8), so Live can automate them and MIDI Learn and
// OSC reach them. The assignments and names belong to the project, not to presets.
//
// Assignments are edited on the message thread and read lock-free by the renderers.
class Macros
{
public:
    explicit Macros (juce::AudioProcessorValueTreeState&);

    static constexpr int numMacros = Params::numMacros;
    static constexpr int maxAssignments = 48;

    struct Assignment
    {
        int macro = -1;          // -1: an empty slot
        int destination = 0;     // a route destination (Params::destinationNames)
        float from = 0.0f, to = 1.0f;
    };

    // Message thread. Assigning a setting that's already assigned (to any macro) moves it.
    int add (int macro, int destination, float from, float to);   // its slot, or -1 if all are used
    void set (int slot, const Assignment&);
    void remove (int slot);
    void clear (int macro);
    std::vector<std::pair<int, Assignment>> list() const;          // the slots in use

    juce::String getName (int macro) const;
    void setName (int macro, const juce::String&);

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);
    static inline const juce::Identifier treeType { "Macros" };

    // Any thread
    float getValue (int macro) const noexcept;
    void apply (std::array<float, Params::numVisuals>& visuals) const noexcept;   // overrides assigned settings
    float applyToLayer (int layer, float amount) const noexcept;
    int macroFor (int destination) const noexcept;   // the macro driving a destination, or -1

private:
    Assignment get (int slot) const noexcept;

    std::array<std::atomic<int>, maxAssignments> macros, destinations;
    std::array<std::atomic<float>, maxAssignments> froms, tos;
    std::array<std::atomic<float>*, numMacros> values {};
    juce::StringArray names;

    JUCE_DECLARE_NON_COPYABLE (Macros)
};
