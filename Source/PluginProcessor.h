#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AudioAnalyzer.h"
#include "Crossfader.h"
#include "Gamepad.h"
#include "Launcher.h"
#include "VisualClock.h"
#include "Cymatics.h"
#include "Macros.h"
#include "CustomShaders.h"
#include "ProjectionMap.h"
#include "CueSender.h"
#include "MediaCache.h"
#include "MediaSource.h"
#include "MidiLearn.h"
#include "Modulators.h"
#include "OscController.h"
#include "Overlays.h"
#include "Parameters.h"
#include "StageMirror.h"
#include "PresetManager.h"
#include "VideoRecorder.h"

// Pass-through effect: audio is never changed. It's analysed and the results modulate
// visual parameters, which the editor's OpenGL view renders.
class LumenProcessor : public juce::AudioProcessor,
                       private juce::Timer,
                       private juce::AsyncUpdater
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

    // Any modulation source's current value, 0..1: audio cue or modulator. Safe from any thread.
    float getSourceValue (int source, bool bothWays = false) const;   // bothWays: -1..1

    // Message thread: routes a source to a destination in the first free slot (-1 if none).
    int addRoute (int source, int destination, float amount);

    // Effect layers with their audio reaction applied. Safe from any thread.
    struct EffectLayer { int type = 0; float amount = 0.0f; };
    std::array<EffectLayer, Params::numEffectLayers> getEffectLayers() const;

    juce::AudioProcessorValueTreeState state;
    AudioAnalyzer analyzer;
    AudioAnalyzer sideAnalyzer;   // the sidechain, always: its cues are the SC sources
    std::atomic<bool> sidechainConnected { false };
    Modulators modulators { state, analyzer };
    Macros macros { state };   // eight knobs, each setting several settings over a range
    CustomShaders shaders { state };   // ISF shaders in three slots
    MidiLearn midiLearn;
    OscController osc;
    MediaSource media;
    MediaCache cache;
    PresetManager presets { state };
    Crossfader crossfader { state, presets, analyzer };   // Perform tab: morph between two looks
    CueSender cues { analyzer };
    VisualClock visualClock;                  // the views' shared clocks, so the preview and stage match
    Cymatics cymatics;                        // the Cymatics scene's waves and lights, shared by the views

    // The Cymatics scene's MIDI pitch: the most recently pressed key still held, and its
    // velocity (0 once every key is up). Written by the audio thread.
    std::atomic<float> midiNoteHz { 220.0f }, midiNoteVelocity { 0.0f };
    // The other keys of a chord (the newest first after the lead), for Cymatics' Harmonics.
    std::array<std::atomic<float>, 4> midiChordHz {}, midiChordVelocity {};
    Launcher launcher { state, analyzer };   // presets, clips, Mutate...: on the beat, with a transition
    VideoRecorder recorder;
    Overlays overlays;

    // Message thread: sets up the Cymatics lights as one of Params::cymLightPresetNames.
    void applyCymLightPreset (int preset);

    // Message thread: overlay text and its style (the text follows its position's column).
    void setOverlayText (Overlays::TextStyle);

    // Stops the main window's own copy of the visuals drawing (the stage window keeps going).
    std::atomic<bool> previewPaused { false };

    // While the stage window is open, the preview shows a copy of its picture.
    StageMirror stageMirror;

    // Message thread. Loads an image, video or 3D model (models load in the background)
    // and, unless told otherwise, switches Media mode on if it was off.
    bool loadMedia (const juce::File&, bool switchMediaModeOn = true);
    void clearMedia();

    // Layer B: a second picture mixed into the media (see Params::layerBBlend). Images and
    // videos; images load in the background.
    MediaSource layerB;
    bool loadLayerB (const juce::File&);
    void clearLayerB();

    // Cameras, on layer A (0) or B (1). One camera can't be on both at once.
    bool useCamera (int layer, const juce::String& cameraId, juce::String& error);

    // The project's files (and cameras) that couldn't be loaded: moved, renamed, or on a drive
    // that isn't plugged in. They're remembered, so saving the project again keeps them and they
    // come back once the file does, until something else is loaded in their place or they're
    // cleared.
    enum FileSlot { mediaSlot, layerBSlot, logoSlot, lightImageSlot, numFileSlots };
    struct Unloaded
    {
        bool isSet = false;
        juce::String path, camera;
        bool failed = false;         // looked for and not found (rather than still loading)
        juce::uint32 changeId = 0;   // what the slot held then: once it changes, this is out of date
    };
    Unloaded getUnloaded (FileSlot) const;          // isSet is false if there's nothing waiting
    juce::String getMissingName (FileSlot) const;   // the file that wasn't found, or empty
    bool retryMissing (FileSlot);                   // message thread: true if it's back

    // Clip list (message thread): a queue of images, videos and models to switch between,
    // by clicking, every N bars, from MIDI notes (C1 = clip 1) or over OSC.
    const juce::Array<juce::File>& getClips() const noexcept { return clips; }
    int getCurrentClip() const noexcept                      { return currentClip; }
    void addClips (const juce::Array<juce::File>&);
    void removeClip (int index);
    void moveClip (int from, int to);
    void clearClips();
    bool playClip (int index);   // straight away (see launchClip)
    void stepClip (int delta);

    // Each clip's own launch transition (Params::launchTransitionNames), or -1: the Launch
    // Transition setting.
    int getClipTransition (int index) const   { return clipTransitions[index]; }
    void setClipTransition (int index, int style);

    // Launches (message thread): these wait for the beat or bar (Launch Quantize) and change
    // with the launch transition. Steps go on from a launch that's still waiting, so pressing
    // Next twice before the bar moves on two.
    void launchPreset (const juce::String& name);
    void launchPresetIndex (int index);
    void launchPresetStep (int delta);
    void launchClip (int index);
    void launchClipStep (int delta);
    void launchMutate();
    void launchRandomise();
    void launchCrossfade (int deck);

    // Syphon output (macOS): the setting and whether an app is receiving.
    std::atomic<bool> syphonEnabled { true }, syphonHasClients { false };

    // The view that sends Syphon and records: the first one to render, or a pop-out window,
    // which takes over from the editor's view while it's open.
    std::atomic<const void*> outputOwner { nullptr };
    std::atomic<bool> outputOwnerIsPreferred { false };

    // Projection mapping for the stage window: the surfaces its picture is drawn onto, each
    // with its own shape and part of the picture (see ProjectionLayout). Edited on the message
    // thread, read by the renderer, which rebuilds its meshes when the version changes.
    // Editing shows grids and handles: the selected surface's, and the others' corners.
    ProjectionLayout getProjectionLayout() const
    {
        const juce::SpinLock::ScopedLockType lock (projectionMapLock);
        return projectionLayout;
    }
    void setProjectionLayout (const ProjectionLayout& layout)
    {
        {
            const juce::SpinLock::ScopedLockType lock (projectionMapLock);
            projectionLayout = layout;
        }
        mapSurface.store (juce::jlimit (0, (int) layout.surfaces.size() - 1, mapSurface.load()));
        ++mapVersion;
    }
    void resetMapCorners()   { setProjectionLayout ({}); mapSurface.store (0); mapSelected.store (0); }

    // The selected surface, and the selected handle in it (ProjectionMap::getHandle; -1: none,
    // the whole surface is moved).
    std::atomic<int> mapVersion { 0 }, mapSurface { 0 }, mapSelected { 0 };
    std::atomic<bool> mapEnabled { false }, mapEditing { false };
    std::atomic<float> stageAspect { 16.0f / 9.0f };   // the stage window's width / height, for new surfaces

    // Render resolution, relative to the window's pixels: lower is faster, higher is sharper.
    // "Auto" lets each view find the resolution it can draw in time (see VisualizerComponent).
    static inline const juce::StringArray renderScaleNames { "25%", "50%", "75%", "100%", "150%", "200%", "Auto" };
    static constexpr float renderScales[] { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 1.0f };
    static constexpr int autoRenderScale = 6;
    static constexpr int defaultRenderScale = autoRenderScale;
    std::atomic<int> renderScaleIndex { defaultRenderScale };
    float getRenderScale() const noexcept { return renderScales[juce::jlimit (0, renderScaleNames.size() - 1, renderScaleIndex.load())]; }
    bool isAutoRenderScale() const noexcept { return renderScaleIndex.load() == autoRenderScale; }
    std::atomic<int> renderDetailPercent { 100 };   // and how much of a simulation it runs
    std::atomic<int> renderAutoPercent { 0 };   // what Auto chose, for the readout (0 when not on Auto)

    // Frame rate limit: the visuals are drawn at most this often (0: every refresh of the
    // display). Lower takes less of the graphics chip; recordings and Syphon follow it.
    static inline const juce::StringArray frameRateNames { "Every refresh", "60 fps", "30 fps" };
    static constexpr double frameRateLimits[] { 0.0, 60.0, 30.0 };
    static constexpr int defaultFrameRate = 1;
    std::atomic<int> frameRateIndex { defaultFrameRate };

    // The editor's sidebar: its width in pixels (drag its edge) and its size, as a percentage
    // (everything in it scaled up or down). Remembered with the project.
    static constexpr int defaultSidebarWidth = 420, minSidebarWidth = 340;
    std::atomic<int> sidebarWidth { defaultSidebarWidth }, sidebarZoom { 100 };
    double getFrameRateLimit() const noexcept { return frameRateLimits[juce::jlimit (0, frameRateNames.size() - 1, frameRateIndex.load())]; }

    // What the sending/recording view last rendered, for the sidebar's readout.
    std::atomic<int> renderWidth { 0 }, renderHeight { 0 };
    std::atomic<float> renderFps { 0.0f };

    static constexpr int defaultOscPort = 9000;
    void setOscPort (int port);

    // Scene/palette navigation (message thread). These behave like a user gesture,
    // so the host records them if it's writing automation.
    void stepChoice (const juce::String& paramID, int delta);
    void randomiseChoice (const juce::String& paramID);
    void randomiseLook();   // MilkDrop-style "random preset": scene, palette and shape controls
    void mutateLook();      // a nearby variation: nudges the shape and colour controls, sometimes the palette

    // Message thread: puts the media back upright, centred and unzoomed (its angle from Spin
    // lives in each view; they reset when this count changes).
    void recenterMedia();
    std::atomic<int> mediaRecenterCount { 0 };

    // Message thread: a named action, from a game controller mapping (see Gamepad::actions).
    void performAction (const juce::String& action);

    // Game controllers: a programmable mapping to settings and actions (Control tab).
    Gamepad gamepad { *this, [this] (const juce::String& action) { performAction (action); } };

private:
    mutable juce::SpinLock projectionMapLock;
    ProjectionLayout projectionLayout;

    void timerCallback() override;
    void handleAsyncUpdate() override;
    void handleOscCommand (const juce::String& command, const juce::OSCMessage&);
    void showMedia (const MediaCache::Item&, const juce::File&, bool switchMediaModeOn);
    void preloadClips();
    juce::uint32 slotChangeId (FileSlot) const;
    void remember (FileSlot, const juce::String& path, const juce::String& camera, bool failed);
    mutable juce::CriticalSection unloadedLock;
    std::array<Unloaded, numFileSlots> unloaded;
    int missingCheckTicks = 0;
    juce::int64 barCounter (int bars) const;
    void setChoice (const juce::String& paramID, int index);
    void setNormalised (const juce::String& paramID, float value);

    juce::Random random;
    juce::int64 lastCycleIndex = -1;
    float bassPeak = 0.0f, lastOnsetLevel = 0.0f;   // "Big hits" auto cycle
    double lastBigHitTime = 0.0;
    int mediaLoadGeneration = 0;   // so only the newest of several overlapping loads wins
    int layerBLoadGeneration = 0;
    bool textNextCueHeld = false;
    juce::int64 lastTextAdvanceIndex = -1;

    juce::Array<juce::File> clips;
    juce::Array<int> clipTransitions;   // alongside clips
    int currentClip = -1;
    juce::int64 lastClipCycleIndex = -1;

    // Set on the audio thread by MIDI notes / Program Change, handled on the message thread.
    std::atomic<int> pendingClip { -1 }, pendingProgram { -1 };

    std::array<std::atomic<float>*, Params::numVisuals> visualValues {};
    std::array<std::atomic<float>*, Params::numModSlots> slotSources {}, slotDestinations {}, slotAmounts {}, slotBothWays {};
    std::atomic<float>* analyseBusParam = nullptr;
    std::atomic<float>* sceneParam = nullptr;
    std::atomic<float>* cymPitchSourceParam = nullptr;

    // Audio thread: the keys held down, oldest first (for the Cymatics scene's MIDI pitch).
    std::array<int, 16> heldNotes {};
    std::array<float, 16> heldVelocities {};
    int numHeldNotes = 0;
    void noteChanged (int note, float velocity);   // velocity 0: released
    std::array<std::atomic<float>*, Params::numEffectLayers> layerTypes {}, layerAmounts {}, layerSources {}, layerDepths {};

    JUCE_DECLARE_WEAK_REFERENCEABLE (LumenProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LumenProcessor)
};
