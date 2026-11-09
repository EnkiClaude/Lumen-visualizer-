#pragma once

#include "AudioAnalyzer.h"
#include "PresetManager.h"

// The A/B crossfader on the Perform tab: two decks, each holding a look (a preset, or the
// look grabbed from the screen), and a fader that morphs between them.
//
// Moving the fader sets every look setting that differs between the decks: continuous
// settings blend smoothly, while choices (scene, palette, shapes) switch at the halfway
// point, where the scene and palette transitions take over. Settings the decks agree on are
// left alone, and nothing is written while the fader is still, so you can keep tweaking.
//
// Go A / Go B glide the fader there over the Crossfade Time (instant, or a number of beats
// or bars at the current tempo). Moving the fader by hand stops a glide.
//
// Message thread only.
class Crossfader
{
public:
    Crossfader (juce::AudioProcessorValueTreeState&, PresetManager&, const AudioAnalyzer&);

    void setDeckPreset (int deck, const juce::String& presetName);
    void grabDeck (int deck);   // the current look
    void go (int deck);         // glide the fader to deck 0 (A) or 1 (B)

    void update();              // call often (the processor's timer)

    juce::String getDeckName (int deck) const;   // the preset's name, "Grabbed", or empty
    bool isGliding() const noexcept { return gliding; }

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);

    static inline const juce::Identifier treeType { "Crossfader" };
    static inline const juce::String grabbedName { "Grabbed" };

private:
    struct Deck
    {
        juce::String name;
        PresetManager::Values values;
        bool loaded = false;
    };

    // One setting the decks disagree on.
    struct Blend
    {
        juce::RangedAudioParameter* param = nullptr;
        float a = 0.0f, b = 0.0f;
        bool continuous = true;
    };

    void rebuild();
    void setFader (float position);

    juce::AudioProcessorValueTreeState& state;
    PresetManager& presets;
    const AudioAnalyzer& analyzer;
    juce::RangedAudioParameter* fader = nullptr;

    std::array<Deck, 2> decks;
    std::vector<Blend> blends;
    float appliedPosition = -1.0f;   // where the settings were last set from

    bool gliding = false;
    double glideStart = 0.0, glideLength = 0.0;
    float glideFrom = 0.0f, glideTo = 0.0f, glideLastSet = 0.0f;

    JUCE_DECLARE_NON_COPYABLE (Crossfader)
};
