#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AudioAnalyzer.h"
#include "MediaSource.h"
#include "MidiLearn.h"
#include "OscController.h"
#include "Parameters.h"

// Pass-through effect: audio is never changed. It's analysed and the results modulate
// visual parameters, which the editor's OpenGL view renders.
class LumenProcessor : public juce::AudioProcessor,
                       private juce::Timer
{
public:
    LumenProcessor();
    ~LumenProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override    { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Base visual values plus modulation, each clamped to 0..1. Safe from any thread.
    std::array<float, Params::numVisuals> getModulatedVisuals() const;

    // Effect layers with their audio reaction applied. Safe from any thread.
    struct EffectLayer { int type = 0; float amount = 0.0f; };
    std::array<EffectLayer, Params::numEffectLayers> getEffectLayers() const;

    juce::AudioProcessorValueTreeState state;
    AudioAnalyzer analyzer;
    MidiLearn midiLearn;
    OscController osc;
    MediaSource media;

    // Message thread. Loads an image, video or 3D model (models load in the background)
    // and, unless told otherwise, switches Media mode on if it was off.
    bool loadMedia (const juce::File&, bool switchMediaModeOn = true);
    void clearMedia();

    static constexpr int defaultOscPort = 9000;
    void setOscPort (int port);

    // Scene/palette navigation (message thread). These behave like a user gesture,
    // so the host records them if it's writing automation.
    void stepChoice (const juce::String& paramID, int delta);
    void randomiseChoice (const juce::String& paramID);
    void randomiseLook();   // MilkDrop-style "random preset": scene, palette and shape controls

private:
    void timerCallback() override;
    void setChoice (const juce::String& paramID, int index);
    void setNormalised (const juce::String& paramID, float value);

    juce::Random random;
    juce::int64 lastCycleIndex = -1;
    int mediaLoadGeneration = 0;   // so only the newest of several overlapping loads wins

    std::array<std::atomic<float>*, Params::numVisuals> visualValues {};
    std::array<std::atomic<float>*, Params::numModSlots> slotSources {}, slotDestinations {}, slotAmounts {};
    std::atomic<float>* analyseBusParam = nullptr;
    std::array<std::atomic<float>*, Params::numEffectLayers> layerTypes {}, layerAmounts {}, layerSources {}, layerDepths {};

    JUCE_DECLARE_WEAK_REFERENCEABLE (LumenProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LumenProcessor)
};
