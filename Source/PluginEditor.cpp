#include "PluginEditor.h"
#include "BinaryData.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace
{
    const auto background = juce::Colour (0xff0b0b0d);
    constexpr int bezel = 10;   // dark frame around the visuals, matching the sidebar's device look

    const char* mimeTypeFor (const juce::String& file)
    {
        if (file.endsWithIgnoreCase (".html")) return "text/html";
        if (file.endsWithIgnoreCase (".css"))  return "text/css";
        if (file.endsWithIgnoreCase (".js"))   return "text/javascript";
        if (file.endsWithIgnoreCase (".svg"))  return "image/svg+xml";
        if (file.endsWithIgnoreCase (".png"))  return "image/png";
        if (file.endsWithIgnoreCase (".jpg"))  return "image/jpeg";
        return "application/octet-stream";
    }

    juce::String toHex (juce::Colour c)
    {
        return "#" + c.toDisplayString (false);
    }
}

//==============================================================================
class PopOutWindow : public juce::DocumentWindow
{
public:
    PopOutWindow (LumenProcessor& p, std::function<void()> onClose)
        : juce::DocumentWindow ("Lumen", juce::Colours::black, juce::DocumentWindow::allButtons),
          closeCallback (std::move (onClose))
    {
        setUsingNativeTitleBar (true);

        // A clean stage view: just the visuals, for a projector or second screen.
        auto* view = new VisualizerComponent (p, true);
        view->onDoubleClick = view->onToggleFullScreen = [this] { setFullScreen (! isFullScreen()); };
        view->onExitFullScreen = [this] { if (isFullScreen()) setFullScreen (false); };
        setContentOwned (view, false);

        setResizable (true, false);
        centreWithSize (1280, 720);
        setVisible (true);
        view->grabKeyboardFocus();
    }

    void closeButtonPressed() override { closeCallback(); }

private:
    std::function<void()> closeCallback;
};

//==============================================================================
LumenEditor::LumenEditor (LumenProcessor& p)
    : juce::AudioProcessorEditor (p), processor (p)
{
    visualizer = std::make_unique<VisualizerComponent> (p);
    visualizer->onDoubleClick = [this] { togglePopOut(); };
    addAndMakeVisible (*visualizer);

    // One relay per parameter, named by parameter ID, so the page can find it.
    std::vector<juce::RangedAudioParameter*> sliderParams, comboParams;

    for (auto* param : p.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param);
        if (ranged == nullptr)
            continue;

        if (dynamic_cast<juce::AudioParameterChoice*> (ranged) != nullptr)
        {
            comboParams.push_back (ranged);
            comboRelays.push_back (std::make_unique<juce::WebComboBoxRelay> (ranged->getParameterID()));
        }
        else
        {
            sliderParams.push_back (ranged);
            sliderRelays.push_back (std::make_unique<juce::WebSliderRelay> (ranged->getParameterID()));
        }
    }

    browser = std::make_unique<juce::WebBrowserComponent> (createWebOptions());
    addAndMakeVisible (*browser);

    for (size_t i = 0; i < sliderRelays.size(); ++i)
        sliderAttachments.push_back (std::make_unique<juce::WebSliderParameterAttachment> (*sliderParams[i], *sliderRelays[i], nullptr));

    for (size_t i = 0; i < comboRelays.size(); ++i)
        comboAttachments.push_back (std::make_unique<juce::WebComboBoxParameterAttachment> (*comboParams[i], *comboRelays[i], nullptr));

    browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

   #if JucePlugin_Build_Standalone
    // The standalone app mutes its input by default to stop feedback. Lumen never plays
    // its input back, so unmute it: the microphone is the whole point there.
    if (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            holder->getMuteInputValue().setValue (false);
   #endif

    // Drag the edge between the visuals and the sidebar to resize the sidebar.
    addAndMakeVisible (divider);
    divider.onDragStart = [this] { widthAtDragStart = processor.sidebarWidth.load(); };
    divider.onDrag = [this] (int moved) { setSidebarWidth (widthAtDragStart - moved); };
    divider.onReset = [this] { setSidebarWidth (LumenProcessor::defaultSidebarWidth); };

    setResizable (true, true);
    setResizeLimits (860, 600, 3200, 2000);
    setSize (1200, 740);

    startTimerHz (30);
}

LumenEditor::~LumenEditor()
{
    stopTimer();
    popOutWindow.reset();
}

juce::WebBrowserComponent::Options LumenEditor::createWebOptions()
{
    using Options = juce::WebBrowserComponent::Options;
    using Completion = juce::WebBrowserComponent::NativeFunctionCompletion;

    auto options = Options{}
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withInitialisationData ("lumen", describeForPage())
        .withResourceProvider ([this] (const auto& url) { return getResource (url); });

    for (auto& relay : sliderRelays) options = options.withOptionsFrom (*relay);
    for (auto& relay : comboRelays)  options = options.withOptionsFrom (*relay);

    // Functions the page can call. All run on the message thread.
    auto add = [&options] (const char* name, std::function<juce::var (const juce::Array<juce::var>&)> fn)
    {
        options = options.withNativeFunction (name, [fn] (const juce::Array<juce::var>& args, Completion complete)
        {
            complete (fn (args));
        });
    };

    add ("stepChoice",    [this] (auto& a) { processor.stepChoice (a[0].toString(), (int) a[1]); return juce::var(); });
    add ("randomise",     [this] (auto&)   { processor.launchRandomise(); return juce::var(); });
    add ("mutate",        [this] (auto&)   { processor.launchMutate(); return juce::var(); });
    add ("deckSetPreset", [this] (auto& a) { processor.crossfader.setDeckPreset ((int) a[0], a[1].toString()); return statusState(); });
    add ("deckGrab",      [this] (auto& a) { processor.crossfader.grabDeck ((int) a[0]); return statusState(); });
    add ("crossfadeGo",   [this] (auto& a) { processor.launchCrossfade ((int) a[0]); return statusState(); });
    add ("togglePopOut",  [this] (auto&)   { togglePopOut(); return juce::var(); });
    add ("setOscPort",    [this] (auto& a) { processor.setOscPort ((int) a[0]); return statusState(); });
    add ("learnStart",    [this] (auto& a) { processor.midiLearn.startLearning (a[0].toString()); return juce::var(); });
    add ("learnCancel",   [this] (auto&)   { processor.midiLearn.cancelLearning(); return juce::var(); });
    add ("learnClear",    [this] (auto& a) { processor.midiLearn.clearMapping (a[0].toString()); return juce::var(); });
    add ("learnClearAll", [this] (auto&)   { processor.midiLearn.clearAll(); return juce::var(); });
    add ("chooseMedia",   [this] (auto&)   { chooseMediaFile(); return juce::var(); });
    add ("clearMedia",    [this] (auto&)   { processor.clearMedia(); return juce::var(); });
    add ("mediaRecenter", [this] (auto&)   { processor.recenterMedia(); return juce::var(); });
    // The tour, shown once: remembered with a small file next to the presets, so every copy
    // of Lumen (each DAW, the app) knows.
    add ("tourSeen", [] (auto&) { return juce::var (LumenEditor::tourFile().existsAsFile()); });
    add ("tourDone", [] (auto&)
    {
        const auto file = LumenEditor::tourFile();
        file.getParentDirectory().createDirectory();
        file.replaceWithText ("The tour has been shown.\n");
        return juce::var();
    });
    add ("flashingAsked",    [] (auto&)       { return juce::var (FlashSafety::hasBeenAsked()); });
    add ("setLimitFlashing", [this] (auto& a) { FlashSafety::setLimited ((bool) a[0]); return statusState(); });
    add ("cymLightPreset", [this] (auto& a) { processor.applyCymLightPreset ((int) a[0]); return juce::var(); });
    add ("textCue",       [this] (auto& a) { processor.overlays.stepCue ((int) a[0] < 0 ? -1 : 1); return juce::var(); });
    add ("chooseLayerB",  [this] (auto&)   { chooseLayerBFile(); return juce::var(); });
    add ("clearLayerB",   [this] (auto&)   { processor.clearLayerB(); return juce::var(); });

    // Cameras: the list, and putting one on layer A (0) or B (1). Returns any problem.
    add ("cameraList", [] (auto&)
    {
        juce::Array<juce::var> list;
        for (const auto& camera : listCameras())
        {
            auto* item = new juce::DynamicObject();
            item->setProperty ("id", camera.id);
            item->setProperty ("name", camera.name);
            list.add (juce::var (item));
        }
        return juce::var (list);
    });
    add ("useCamera", [this] (auto& a)
    {
        juce::String error;
        processor.useCamera ((int) a[0] == 1 ? 1 : 0, a[1].toString(), error);
        return juce::var (error);
    });

    // Custom shaders
    add ("shaderLoad", [this] (auto& a)
    {
        const auto slot = (int) a[0];
        juce::String error;
        if (juce::isPositiveAndBelow (slot, Params::numShaderSlots))
        {
            if (a[1].toString().isEmpty())
                processor.shaders.clear (slot);
            else
                processor.shaders.load (slot, a[1].toString(), error);
            shaderLoadErrors[(size_t) slot] = error;
        }
        return shaderState();
    });
    add ("shaderChoose",  [this] (auto& a) { chooseShaderFile ((int) a[0]); return juce::var(); });
    add ("shaderRetry",   [this] (auto& a) { processor.shaders.retry ((int) a[0]); return shaderState(); });
    add ("shaderQuality", [this] (auto& a)
    {
        processor.shaders.quality.store (juce::jlimit (0, CustomShaders::qualityNames.size() - 1, (int) a[0]));
        return shaderState();
    });
    add ("shaderSetInput", [this] (auto& a)
    {
        std::array<float, 4> value {};
        if (const auto* values = a[2].getArray())
            for (int k = 0; k < juce::jmin (4, values->size()); ++k)
                value[(size_t) k] = (float) (double) (*values)[k];
        processor.shaders.setInput ((int) a[0], a[1].toString(), value);
        return shaderState();
    });
    add ("shaderLibrary", [this] (auto&)   { processor.shaders.rescan(); return shaderLibrary(); });
    add ("shaderReveal",  [this] (auto&)
    {
        processor.shaders.getFolder().createDirectory();
        processor.shaders.getFolder().revealToUser();
        return juce::var();
    });

    // Presets
    add ("presetLoad",    [this] (auto& a) { processor.launchPreset (a[0].toString()); return juce::var(); });
    add ("presetStep",    [this] (auto& a) { processor.launchPresetStep ((int) a[0]); return juce::var(); });
    add ("presetDelete",  [this] (auto& a) { processor.presets.remove (a[0].toString()); return juce::var(); });
    add ("presetRefresh", [this] (auto&)   { processor.presets.rescan(); return juce::var(); });
    add ("presetReveal",  [this] (auto&)   { processor.presets.getFolder().createDirectory(); processor.presets.getFolder().revealToUser(); return juce::var(); });
    add ("presetSave",    [this] (auto& a)
    {
        juce::String error;
        auto* result = new juce::DynamicObject();
        result->setProperty ("ok", processor.presets.save (a[0].toString(), error));
        result->setProperty ("error", error);
        return juce::var (result);
    });

    // Clips
    add ("clipAdd",        [this] (auto&)   { chooseClips(); return juce::var(); });
    add ("clipAddCurrent", [this] (auto&)   { if (processor.media.hasMedia()) processor.addClips ({ processor.media.getFile() }); return juce::var(); });
    add ("clipPlay",       [this] (auto& a) { processor.launchClip ((int) a[0]); return juce::var(); });
    add ("clipStep",       [this] (auto& a) { processor.launchClipStep ((int) a[0]); return juce::var(); });
    add ("clipTransition", [this] (auto& a) { processor.setClipTransition ((int) a[0], (int) a[1]); return juce::var(); });
    add ("clipRemove",     [this] (auto& a) { processor.removeClip ((int) a[0]); return juce::var(); });
    add ("clipMove",       [this] (auto& a) { processor.moveClip ((int) a[0], (int) a[1]); return juce::var(); });
    add ("clipClear",      [this] (auto&)   { processor.clearClips(); return juce::var(); });

    add ("setSyphon",      [this] (auto& a) { processor.syphonEnabled.store ((bool) a[0]); return juce::var(); });
    add ("routeAdd",       [this] (auto& a) { return juce::var (processor.addRoute ((int) a[0], (int) a[1], (float) (double) a[2])); });
    add ("previewToggle",  [this] (auto&)   { processor.previewPaused.store (! processor.previewPaused.load()); return statusState(); });

    // Overlays
    add ("logoChoose",     [this] (auto&)   { chooseLogo(); return juce::var(); });
    add ("logoClear",      [this] (auto&)   { processor.overlays.clearLogo(); logoError.clear(); return statusState(); });
    add ("cymImageChoose", [this] (auto&)   { chooseCymImage(); return juce::var(); });
    add ("cymImageClear",  [this] (auto&)   { processor.overlays.clearLightImage(); cymImageError.clear(); return statusState(); });
    add ("overlaySetText", [this] (auto& a)
    {
        auto style = processor.overlays.getTextStyle();
        style.text   = a[0].toString();
        style.font   = a[1].toString();
        style.bold   = (bool) a[2];
        style.shadow = (bool) a[3];
        style.colour = juce::Colour::fromString ("ff" + a[4].toString().trimCharactersAtStart ("#"));
        processor.setOverlayText (style);
        return statusState();
    });

    add ("setRenderScale", [this] (auto& a)
    {
        processor.renderScaleIndex.store (juce::jlimit (0, LumenProcessor::renderScaleNames.size() - 1, (int) a[0]));
        return statusState();
    });

    add ("mapSetEnabled", [this] (auto& a)
    {
        processor.mapEnabled.store ((bool) a[0]);
        if (! (bool) a[0])
            processor.mapEditing.store (false);
        return statusState();
    });

    add ("mapEdit", [this] (auto& a)
    {
        const auto on = (bool) a[0];
        if (on)
        {
            processor.mapEnabled.store (true);
            if (popOutWindow == nullptr)   // corners are set on the stage window
                togglePopOut();
        }
        processor.mapEditing.store (on);
        return statusState();
    });

    add ("mapReset", [this] (auto&) { processor.resetMapCorners(); return statusState(); });

    // Edge points and curved or straight edges
    add ("setSidebarZoom", [this] (auto& a)
    {
        processor.sidebarZoom.store (juce::jlimit (80, 160, (int) a[0]));
        return juce::var (processor.sidebarZoom.load());
    });

    // Changes to the selected surface, or to the layout as a whole
    auto editSurface = [this] (std::function<void (ProjectionLayout::Surface&)> change)
    {
        auto layout = processor.getProjectionLayout();
        const auto index = juce::jlimit (0, (int) layout.surfaces.size() - 1, processor.mapSurface.load());
        change (layout.surfaces[(size_t) index]);
        processor.setProjectionLayout (layout);
        return statusState();
    };
    add ("mapSetCurved",   [editSurface] (auto& a) { return editSurface ([on = (bool) a[0]] (auto& s) { s.shape.curved = on; }); });
    add ("mapAddPoints",   [editSurface] (auto&)   { return editSurface ([] (auto& s) { s.shape.addPointToEachEdge(); }); });
    add ("mapClearPoints", [this, editSurface] (auto&)
    {
        processor.mapSelected.store (0);
        return editSurface ([] (auto& s) { s.shape.clearEdgePoints(); });
    });

    add ("mapSurfaceSelect", [this] (auto& a)
    {
        processor.mapSurface.store (juce::jlimit (0, (int) processor.getProjectionLayout().surfaces.size() - 1, (int) a[0]));
        processor.mapSelected.store (-1);
        ++processor.mapVersion;   // redraw the handles
        return statusState();
    });
    add ("mapSurfaceAdd", [this] (auto& a)
    {
        auto layout = processor.getProjectionLayout();
        if (const auto added = layout.addSurface (processor.stageAspect.load(), a.size() > 0 && (bool) a[0]); added >= 0)   // true: a mask
        {
            processor.setProjectionLayout (layout);
            processor.mapSurface.store (added);
            processor.mapSelected.store (-1);
        }
        return statusState();
    });
    add ("mapSurfaceRemove", [this] (auto& a)
    {
        auto layout = processor.getProjectionLayout();
        layout.removeSurface ((int) a[0]);
        processor.setProjectionLayout (layout);
        processor.mapSelected.store (-1);
        return statusState();
    });
    add ("mapSurfaceSet", [this] (auto& a)
    {
        auto layout = processor.getProjectionLayout();
        if (juce::isPositiveAndBelow ((int) a[0], (int) layout.surfaces.size()))
        {
            auto& surface = layout.surfaces[(size_t) (int) a[0]];
            const auto& v = a[1];
            if (v.hasProperty ("visible"))
                surface.visible = (bool) v["visible"];
            if (const auto* soft = v["soft"].getArray(); soft != nullptr && soft->size() == 4)
                for (int k = 0; k < 4; ++k)
                    surface.soft[(size_t) k] = juce::jlimit (0.0f, 0.5f, (float) (double) (*soft)[k]);
            if (v.hasProperty ("softCurve"))
                surface.softCurve = juce::jlimit (0.3f, 4.0f, (float) (double) v["softCurve"]);
            if (const auto* source = v["source"].getArray(); source != nullptr && source->size() == 4)
            {
                const juce::Rectangle<float> r ((float) (double) (*source)[0], (float) (double) (*source)[1],
                                                (float) (double) (*source)[2], (float) (double) (*source)[3]);
                const auto clipped = r.getIntersection ({ 0.0f, 0.0f, 1.0f, 1.0f });
                if (clipped.getWidth() > 0.001f && clipped.getHeight() > 0.001f)
                    surface.source = clipped;
            }
            processor.setProjectionLayout (layout);
        }
        return statusState();
    });
    add ("mapSplit", [this] (auto&)
    {
        auto layout = processor.getProjectionLayout();
        layout.splitPicture();
        processor.setProjectionLayout (layout);
        return statusState();
    });

    add ("setFrameRate", [this] (auto& a)
    {
        processor.frameRateIndex.store (juce::jlimit (0, LumenProcessor::frameRateNames.size() - 1, (int) a[0]));
        return statusState();
    });

    // OSC cue output
    add ("cueSetEnabled",  [this] (auto& a) { processor.cues.setEnabled ((bool) a[0]); return statusState(); });
    add ("cueSetTarget",   [this] (auto& a) { processor.cues.setTarget (a[0].toString(), (int) a[1]); return statusState(); });

    // Recording
    add ("recordToggle",   [this] (auto&)
    {
        auto& recorder = processor.recorder;
        if (recorder.isRecording())
            recorder.stop();
        else
            recorder.start();
        return statusState();
    });
    add ("recordSettings", [this] (auto& a)
    {
        VideoRecorder::Settings settings;
        settings.size  = juce::jlimit (0, VideoRecorder::sizeNames.size() - 1, (int) a[0]);
        settings.codec = juce::jlimit (0, VideoRecorder::numCodecs - 1, (int) a[1]);
        settings.audio = (bool) a[2];
        processor.recorder.setSettings (settings);
        return statusState();
    });
    add ("recordReveal",   [this] (auto&)
    {
        auto& recorder = processor.recorder;
        if (const auto file = recorder.getFile(); file.existsAsFile())
            file.revealToUser();
        else if (recorder.getFolder().createDirectory())
            recorder.getFolder().revealToUser();
        return juce::var();
    });
    add ("requestState",  [this] (auto&)
    {
        pageReady = true;   // the page has loaded and is listening for events
        auto* state = new juce::DynamicObject();
        state->setProperty ("learn",  learnState());
        state->setProperty ("status", statusState());
        state->setProperty ("gamepad", gamepadState());
        state->setProperty ("macros", macroState());
        state->setProperty ("shaders", shaderState());
        state->setProperty ("shaderLibrary", shaderLibrary());
        state->setProperty ("sidebarZoom", processor.sidebarZoom.load());
        return juce::var (state);
    });

    // Game controller mappings
    add ("gamepadEnable", [this] (auto& a) { processor.gamepad.enabled.store ((bool) a[0]); return gamepadState(); });
    add ("gamepadAdd",    [this] (auto&)   { processor.gamepad.addMapping(); return gamepadState(); });
    add ("gamepadRemove", [this] (auto& a) { processor.gamepad.removeMapping ((int) a[0]); return gamepadState(); });
    add ("gamepadLearn",  [this] (auto& a) { processor.gamepad.learn ((int) a[0]); return gamepadState(); });
    add ("gamepadReset",  [this] (auto&)   { processor.gamepad.resetToDefaults(); return gamepadState(); });

    // Macros: each knob's settings and ranges (Perform tab)
    add ("macroAssign", [this] (auto& a)
    {
        processor.macros.add ((int) a[0], (int) a[1], (float) (double) a[2], (float) (double) a[3]);
        return macroState();
    });
    add ("macroSet", [this] (auto& a)
    {
        const auto& v = a[1];
        processor.macros.set ((int) a[0], { (int) v["macro"], (int) v["destination"], (float) (double) v["from"], (float) (double) v["to"] });
        return macroState();
    });
    add ("macroRemove", [this] (auto& a) { processor.macros.remove ((int) a[0]); return macroState(); });
    add ("macroRename", [this] (auto& a) { processor.macros.setName ((int) a[0], a[1].toString()); return macroState(); });
    add ("gamepadSaveDefault", [this] (auto&)
    {
        juce::String error;
        processor.gamepad.saveAsUserDefault (error);
        return gamepadState (error.isEmpty() ? juce::String ("Saved: new projects start with this mapping") : error);
    });
    add ("gamepadSet", [this] (auto& a)
    {
        const auto& v = a[1];
        Gamepad::Mapping m;
        m.input  = juce::jlimit (0, Gamepad::numInputs - 1, (int) v["input"]);
        m.target = v["target"].toString();
        m.mode   = juce::jlimit (0, Gamepad::numModes - 1, (int) v["mode"]);
        m.amount = juce::jlimit (0.0f, 1.0f, (float) (double) v["amount"]);
        m.low    = juce::jlimit (0.0f, 1.0f, (float) (double) v["low"]);
        m.high   = juce::jlimit (0.0f, 1.0f, (float) (double) v["high"]);
        m.invert = (bool) v["invert"];
        processor.gamepad.setMapping ((int) a[0], m);
        return gamepadState();
    });

    return options;
}

// Static information the page needs on startup: palette colours, parameter names/defaults.
juce::var LumenEditor::describeForPage() const
{
    juce::Array<juce::var> palettes;
    for (int i = 0; i < Palettes::numPalettes; ++i)
    {
        juce::Array<juce::var> stops;
        for (int s = 0; s < Palettes::numStops; ++s)
            stops.add (toHex (Palettes::stopColour (i, s)));

        auto* palette = new juce::DynamicObject();
        palette->setProperty ("name", Palettes::all[i].name);
        palette->setProperty ("stops", stops);
        palettes.add (juce::var (palette));
    }

    juce::Array<juce::var> params;
    for (auto* param : processor.getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            auto* info = new juce::DynamicObject();
            info->setProperty ("id", ranged->getParameterID());
            info->setProperty ("name", ranged->getName (64));
            info->setProperty ("default", ranged->getDefaultValue());
            params.add (juce::var (info));
        }
    }

    juce::Array<juce::var> sources;
    for (auto& name : Params::sourceNames)
        sources.add (name);

    auto* result = new juce::DynamicObject();
    result->setProperty ("palettes", palettes);
    result->setProperty ("params", params);
    result->setProperty ("sources", sources);
    result->setProperty ("numAudioSources", (int) Params::numAudioSources);
    result->setProperty ("firstDrumSource", (int) Params::srcKick);

    // Game controller: input names (Xbox and PlayStation labels), modes and actions
    juce::Array<juce::var> padInputs, padModes, padActions;
    for (int i = 0; i < Gamepad::numInputs; ++i)
    {
        auto* input = new juce::DynamicObject();
        input->setProperty ("xbox", Gamepad::inputNames[i].xbox);
        input->setProperty ("ps", Gamepad::inputNames[i].playStation);
        input->setProperty ("axis", Gamepad::isAxis (i));
        input->setProperty ("stick", Gamepad::isStick (i));
        padInputs.add (juce::var (input));
    }
    for (auto* mode : Gamepad::modeNames) padModes.add (mode);
    for (auto* action = Gamepad::actions; action->id != nullptr; ++action)
    {
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("id", action->id);
        entry->setProperty ("name", action->name);
        padActions.add (juce::var (entry));
    }
    result->setProperty ("gamepadInputs", padInputs);
    result->setProperty ("gamepadModes", padModes);
    result->setProperty ("gamepadActions", padActions);

    juce::Array<juce::var> launchTransitions;
    for (auto& name : Params::launchTransitionNames)
        launchTransitions.add (name);
    result->setProperty ("launchTransitions", launchTransitions);

    juce::Array<juce::var> modulatedIds;   // the order of the "modulation" event's values
    for (auto& id : Params::visualIds)
        modulatedIds.add (id);
    for (int l = 0; l < Params::numEffectLayers; ++l)
        modulatedIds.add (Params::layerAmount (l));
    result->setProperty ("modulatedIds", modulatedIds);
    result->setProperty ("numModSlots", Params::numModSlots);
    result->setProperty ("maxSteps", Params::maxSteps);

    juce::Array<juce::var> destinations;
    for (auto& name : Params::destinationNames())
        destinations.add (name);
    result->setProperty ("destinations", destinations);

    // The setting behind each destination, for showing where a macro's range starts
    juce::Array<juce::var> destinationParams { juce::var() };
    for (int d = 1; d < Params::destinationNames().size(); ++d)
    {
        const auto visual = Params::visualForDestination (d);
        destinationParams.add (visual >= 0 ? Params::visualIds[visual] : Params::layerAmount (d - 1 - Params::numClassicVisuals));
    }
    result->setProperty ("destinationParams", destinationParams);
    result->setProperty ("numMacros", Params::numMacros);

    juce::Array<juce::var> shaderMixIds, shaderInputIds, shaderBlendIds;
    for (int slot = 0; slot < Params::numShaderSlots; ++slot)
    {
        shaderMixIds.add (Params::visualIds[Params::shaderMix (slot)]);
        juce::Array<juce::var> ids;
        for (int k = 0; k < 4; ++k)
            ids.add (Params::visualIds[Params::shaderInput (slot, k)]);
        shaderInputIds.add (ids);
        shaderBlendIds.add (Params::shaderBlend (slot));
    }
    result->setProperty ("numShaderSlots", Params::numShaderSlots);
    result->setProperty ("shaderMixIds", shaderMixIds);
    result->setProperty ("shaderInputIds", shaderInputIds);
    result->setProperty ("shaderBlendIds", shaderBlendIds);

    juce::Array<juce::var> recordSizes, recordCodecs, cueNames;
    for (auto& name : VideoRecorder::sizeNames)  recordSizes.add (name);
    for (auto& name : VideoRecorder::codecNames) recordCodecs.add (name);
    for (auto* name : CueSender::cueNames)       cueNames.add (juce::String (name));
    result->setProperty ("recordSizes", recordSizes);

    juce::Array<juce::var> fonts;
    for (auto& name : juce::Font::findAllTypefaceNames()) fonts.add (name);
    result->setProperty ("fonts", fonts);

    juce::Array<juce::var> lightPresets;
    for (const auto& name : Params::cymLightPresetNames)
        lightPresets.add (name);
    result->setProperty ("cymLightPresets", lightPresets);

    juce::Array<juce::var> renderScales;
    for (auto& name : LumenProcessor::renderScaleNames) renderScales.add (name);
    result->setProperty ("renderScales", renderScales);

    juce::Array<juce::var> frameRates;
    for (auto& name : LumenProcessor::frameRateNames) frameRates.add (name);
    result->setProperty ("frameRates", frameRates);
    result->setProperty ("recordCodecs", recordCodecs);
    result->setProperty ("cueNames", cueNames);
    result->setProperty ("version", JucePlugin_VersionString);
    return juce::var (result);
}

juce::var LumenEditor::shaderLibrary() const
{
    juce::Array<juce::var> list;
    for (const auto& entry : processor.shaders.library())
    {
        auto* item = new juce::DynamicObject();
        item->setProperty ("id", entry.id);
        item->setProperty ("name", entry.name);
        item->setProperty ("builtIn", entry.builtIn);
        item->setProperty ("filter", entry.filter);
        item->setProperty ("description", entry.description);
        list.add (juce::var (item));
    }
    return list;
}

juce::var LumenEditor::shaderState() const
{
    using Type = IsfShader::Type;
    static const std::map<Type, const char*> typeNames { { Type::event, "event" }, { Type::boolean, "bool" }, { Type::longInt, "long" },
                                                         { Type::floatValue, "float" }, { Type::point2D, "point2D" }, { Type::colour, "color" },
                                                         { Type::image, "image" }, { Type::audio, "audio" }, { Type::audioFFT, "audioFFT" } };
    auto& shaders = processor.shaders;
    auto* state = new juce::DynamicObject();
    state->setProperty ("quality", shaders.quality.load());
    state->setProperty ("autoTier", shaders.autoTier.load());

    juce::Array<juce::var> slots;
    for (int s = 0; s < CustomShaders::numSlots; ++s)
    {
        const auto slot = shaders.getSlot (s);
        const auto status = shaders.getStatus (s);
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("id", slot.id);
        entry->setProperty ("name", slot.name);
        entry->setProperty ("missing", shaders.getMissingName (s));
        entry->setProperty ("loadError", shaderLoadErrors[(size_t) s]);
        entry->setProperty ("error", status.error);
        entry->setProperty ("tooHeavy", status.tooHeavy);
        entry->setProperty ("gpuMs", std::round (status.gpuMs * 10.0f) / 10.0f);

        if (slot.shader != nullptr)
        {
            entry->setProperty ("filter", slot.shader->isFilter);
            entry->setProperty ("description", slot.shader->description);
            entry->setProperty ("credit", slot.shader->credit);

            juce::Array<juce::var> sliders, inputs;
            for (auto index : slot.shader->sliderInputs())
            {
                const auto& input = slot.shader->inputs[(size_t) index];
                auto* slider = new juce::DynamicObject();
                slider->setProperty ("label", input.label);
                slider->setProperty ("min", input.minimum[0]);
                slider->setProperty ("max", input.maximum[0]);
                sliders.add (juce::var (slider));
            }

            const auto sliderIndices = slot.shader->sliderInputs();
            for (int i = 0; i < (int) slot.shader->inputs.size(); ++i)
            {
                const auto& input = slot.shader->inputs[(size_t) i];
                const auto isSlider = std::find (sliderIndices.begin(), sliderIndices.end(), i) != sliderIndices.end();
                if (isSlider || input.type == Type::image || input.type == Type::audio || input.type == Type::audioFFT)
                    continue;   // on the A to D sliders, or given by Lumen

                auto* item = new juce::DynamicObject();
                item->setProperty ("name", input.name);
                item->setProperty ("label", input.label);
                item->setProperty ("type", typeNames.at (input.type));
                const auto set = slot.values.find (input.name);
                const auto& value = set != slot.values.end() ? set->second : input.defaults;
                item->setProperty ("value", juce::Array<juce::var> { value[0], value[1], value[2], value[3] });
                item->setProperty ("min", juce::Array<juce::var> { input.minimum[0], input.minimum[1] });
                item->setProperty ("max", juce::Array<juce::var> { input.maximum[0], input.maximum[1] });
                juce::Array<juce::var> values, labels;
                for (auto v : input.values) values.add (v);
                for (auto& l : input.labels) labels.add (l);
                item->setProperty ("values", values);
                item->setProperty ("labels", labels);
                inputs.add (juce::var (item));
            }
            entry->setProperty ("sliders", sliders);
            entry->setProperty ("inputs", inputs);
        }
        slots.add (juce::var (entry));
    }
    state->setProperty ("slots", slots);
    return juce::var (state);
}

void LumenEditor::chooseShaderFile (int slot)
{
    if (! juce::isPositiveAndBelow (slot, Params::numShaderSlots))
        return;

    fileChooser = std::make_unique<juce::FileChooser> ("Choose an ISF shader (.fs)", processor.shaders.getFolder(), "*.fs;*.frag;*.glsl");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, slot] (const juce::FileChooser& chooser)
    {
        if (const auto file = chooser.getResult(); file.existsAsFile())
        {
            juce::String error;
            processor.shaders.load (slot, file.getFullPathName(), error);
            shaderLoadErrors[(size_t) slot] = error;
        }
    });
}

juce::var LumenEditor::macroState() const
{
    auto* state = new juce::DynamicObject();
    juce::Array<juce::var> names, assignments;
    for (int m = 0; m < Macros::numMacros; ++m)
        names.add (processor.macros.getName (m));

    for (const auto& [slot, a] : processor.macros.list())
    {
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("slot", slot);
        entry->setProperty ("macro", a.macro);
        entry->setProperty ("destination", a.destination);
        entry->setProperty ("from", a.from);
        entry->setProperty ("to", a.to);
        assignments.add (juce::var (entry));
    }

    state->setProperty ("names", names);
    state->setProperty ("assignments", assignments);
    state->setProperty ("max", Macros::maxAssignments);
    return juce::var (state);
}

juce::var LumenEditor::gamepadState (const juce::String& message) const
{
    const auto& pad = processor.gamepad;
    const auto state = pad.getState();

    auto* result = new juce::DynamicObject();
    result->setProperty ("enabled", pad.enabled.load());
    result->setProperty ("connected", state.connected);
    result->setProperty ("name", state.name);
    result->setProperty ("family", state.family == Gamepad::playStation ? "playStation"
                                 : state.family == Gamepad::xbox ? "xbox" : "other");
    result->setProperty ("learning", pad.getLearning());
    result->setProperty ("change", pad.getChangeCount());
    result->setProperty ("message", message);

    juce::Array<juce::var> mappings;
    for (const auto& m : pad.getMappings())
    {
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("input", m.input);
        entry->setProperty ("target", m.target);
        entry->setProperty ("mode", m.mode);
        entry->setProperty ("amount", m.amount);
        entry->setProperty ("low", m.low);
        entry->setProperty ("high", m.high);
        entry->setProperty ("invert", m.invert);
        mappings.add (juce::var (entry));
    }
    result->setProperty ("mappings", mappings);
    return juce::var (result);
}

juce::var LumenEditor::learnState() const
{
    auto* mappings = new juce::DynamicObject();
    for (auto* param : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (auto mapping = processor.midiLearn.getMappingFor (ranged->getParameterID()); mapping.isNotEmpty())
                mappings->setProperty (ranged->getParameterID(), mapping);

    auto* state = new juce::DynamicObject();
    state->setProperty ("target", processor.midiLearn.getLearningTarget());
    state->setProperty ("mappings", juce::var (mappings));
    return juce::var (state);
}

juce::var LumenEditor::statusState() const
{
    auto* state = new juce::DynamicObject();
    state->setProperty ("oscPort", processor.osc.getPort());
    state->setProperty ("oscConnected", processor.osc.isConnected());
    state->setProperty ("lastOsc", processor.osc.getLastMessage());
    state->setProperty ("popOut", popOutWindow != nullptr);
    state->setProperty ("sidechain", processor.sidechainConnected.load());

    // The Cymatics scene's pitch, as it's being read.
    {
        auto* cym = new juce::DynamicObject();
        const auto source = juce::roundToInt (processor.state.getRawParameterValue (Params::cymPitchSource)->load());
        const auto hz = source == Params::pitchMidi  ? processor.midiNoteHz.load()
                      : source == Params::pitchAudio ? processor.analyzer.getPitchHz()
                                                     : processor.state.getRawParameterValue (Params::cymManualHz)->load();
        cym->setProperty ("hz", hz);
        cym->setProperty ("note", juce::MidiMessage::getMidiNoteName (juce::roundToInt (12.0 * std::log2 (juce::jmax (1.0f, hz) / 440.0f) + 69.0), true, true, 4));
        cym->setProperty ("sure", source != Params::pitchAudio || processor.analyzer.getPitchConfidence() > 0.6f);
        cym->setProperty ("held", processor.midiNoteVelocity.load() > 0.0f);
        cym->setProperty ("image", processor.overlays.getLightImageFile().getFileName());
        if (const auto picture = processor.overlays.get().lightImage)
            cym->setProperty ("imageAspect", (double) picture->frame.width / juce::jmax (1, picture->frame.height));
        cym->setProperty ("imageError", cymImageError);
        cym->setProperty ("imageMissing", processor.getMissingName (LumenProcessor::lightImageSlot));
        state->setProperty ("cymatics", juce::var (cym));
    }

    auto& media = processor.media;
    auto* mediaInfo = new juce::DynamicObject();
    mediaInfo->setProperty ("loaded", media.hasMedia());
    mediaInfo->setProperty ("name",   media.hasMedia() ? media.getDisplayName() : juce::String());
    mediaInfo->setProperty ("kind",   media.isModel() ? "Model" : media.isCamera() ? "Camera" : media.isVideo() ? "Video" : "Image");
    mediaInfo->setProperty ("camera", media.getCamera().id);
    mediaInfo->setProperty ("loading", media.getLoadingName());
    if (auto model = media.getModel())
        mediaInfo->setProperty ("triangles", (int) model->getNumTriangles());
    mediaInfo->setProperty ("width",  media.getSize().x);
    mediaInfo->setProperty ("height", media.getSize().y);
    mediaInfo->setProperty ("error",  media.getLastError());
    mediaInfo->setProperty ("missing", processor.getMissingName (LumenProcessor::mediaSlot));
    state->setProperty ("media", juce::var (mediaInfo));

    auto& layerB = processor.layerB;
    auto* layerBInfo = new juce::DynamicObject();
    layerBInfo->setProperty ("loaded",  layerB.hasMedia());
    layerBInfo->setProperty ("name",    layerB.hasMedia() ? layerB.getDisplayName() : juce::String());
    layerBInfo->setProperty ("kind",    layerB.isCamera() ? "Camera" : layerB.isVideo() ? "Video" : "Image");
    layerBInfo->setProperty ("camera",  layerB.getCamera().id);
    layerBInfo->setProperty ("loading", layerB.getLoadingName());
    layerBInfo->setProperty ("width",   layerB.getSize().x);
    layerBInfo->setProperty ("height",  layerB.getSize().y);
    layerBInfo->setProperty ("error",   layerB.getLastError());
    layerBInfo->setProperty ("missing", processor.getMissingName (LumenProcessor::layerBSlot));
    state->setProperty ("layerB", juce::var (layerBInfo));

    // Presets
    auto* preset = new juce::DynamicObject();
    preset->setProperty ("name", processor.presets.getCurrentName());
    preset->setProperty ("modified", processor.presets.isModified());
    state->setProperty ("preset", juce::var (preset));

    juce::Array<juce::var> presetList;
    for (auto& entry : processor.presets.list())
    {
        auto* item = new juce::DynamicObject();
        item->setProperty ("name", entry.name);
        item->setProperty ("factory", entry.factory);
        presetList.add (juce::var (item));
    }
    state->setProperty ("presets", presetList);

    // Clips
    juce::Array<juce::var> clipList;
    for (int i = 0; i < processor.getClips().size(); ++i)
    {
        const auto& clip = processor.getClips().getReference (i);
        auto* item = new juce::DynamicObject();
        item->setProperty ("transition", processor.getClipTransition (i));
        item->setProperty ("name", clip.getFileName());
        item->setProperty ("kind", ModelLoader::isModelFile (clip) ? "Model"
                                 : MediaSource::videoExtensions().contains (clip.getFileExtension().trimCharactersAtStart (".").toLowerCase()) ? "Video" : "Image");
        item->setProperty ("missing", ! clip.existsAsFile());
        clipList.add (juce::var (item));
    }
    state->setProperty ("clips", clipList);
    state->setProperty ("clipIndex", processor.getCurrentClip());

    // Launches waiting for the beat (see Launcher)
    {
        auto& launcher = processor.launcher;
        auto* launch = new juce::DynamicObject();
        launch->setProperty ("preset", launcher.getWaitingTarget (Launcher::preset));
        launch->setProperty ("clip", launcher.isWaiting (Launcher::clip) ? launcher.getWaitingTarget (Launcher::clip) : juce::var (-1));
        launch->setProperty ("look", launcher.getWaitingTarget (Launcher::look));
        launch->setProperty ("crossfade", launcher.isWaiting (Launcher::crossfade) ? launcher.getWaitingTarget (Launcher::crossfade) : juce::var (-1));
        launch->setProperty ("beats", launcher.getBeatsToGo());
        state->setProperty ("launch", juce::var (launch));
    }

    // Syphon
    auto* syphon = new juce::DynamicObject();
    syphon->setProperty ("available", SyphonOutput::isAvailable());
    syphon->setProperty ("enabled", processor.syphonEnabled.load());
    syphon->setProperty ("clients", processor.syphonHasClients.load());
    state->setProperty ("syphon", juce::var (syphon));

    state->setProperty ("previewPaused", processor.previewPaused.load());
    state->setProperty ("limitFlashing", FlashSafety::isLimited());

    // Crossfader decks
    juce::Array<juce::var> decks;
    decks.add (processor.crossfader.getDeckName (0));
    decks.add (processor.crossfader.getDeckName (1));
    state->setProperty ("decks", decks);

    // Overlays
    const auto& textStyle = processor.overlays.getTextStyle();
    const auto logoSize = processor.overlays.getLogoSize();
    auto* overlay = new juce::DynamicObject();
    overlay->setProperty ("logo",       processor.overlays.getLogoFile().getFileName());
    overlay->setProperty ("logoWidth",  logoSize.x);
    overlay->setProperty ("logoHeight", logoSize.y);
    overlay->setProperty ("logoError",  logoError);
    overlay->setProperty ("logoMissing", processor.getMissingName (LumenProcessor::logoSlot));
    overlay->setProperty ("text",       textStyle.text);
    overlay->setProperty ("font",       textStyle.font.isNotEmpty() ? textStyle.font : Overlays::defaultFont());
    overlay->setProperty ("bold",       textStyle.bold);
    overlay->setProperty ("shadow",     textStyle.shadow);
    overlay->setProperty ("colour",     "#" + textStyle.colour.toDisplayString (false).toLowerCase());
    overlay->setProperty ("cue",        processor.overlays.getCue());
    overlay->setProperty ("cues",       processor.overlays.getNumCues());
    overlay->setProperty ("colourMode", (int) processor.state.getRawParameterValue (Params::textColour)->load());
    state->setProperty ("overlay", juce::var (overlay));

    // Rendering
    auto* render = new juce::DynamicObject();
    render->setProperty ("scale",  processor.renderScaleIndex.load());
    render->setProperty ("frameRate", processor.frameRateIndex.load());
    render->setProperty ("auto", processor.renderAutoPercent.load());
    render->setProperty ("detail", processor.renderDetailPercent.load());

    auto* mapping = new juce::DynamicObject();
    mapping->setProperty ("enabled", processor.mapEnabled.load());
    mapping->setProperty ("editing", processor.mapEditing.load());
    {
        const auto layout = processor.getProjectionLayout();
        const auto selected = juce::jlimit (0, (int) layout.surfaces.size() - 1, processor.mapSurface.load());
        juce::Array<juce::var> surfaces;
        for (const auto& s : layout.surfaces)
        {
            auto* entry = new juce::DynamicObject();
            entry->setProperty ("source", juce::Array<juce::var> { s.source.getX(), s.source.getY(), s.source.getWidth(), s.source.getHeight() });
            entry->setProperty ("visible", s.visible);
            entry->setProperty ("points", s.shape.numEdgePoints());
            entry->setProperty ("mask", s.mask);
            entry->setProperty ("name", layout.nameOf (surfaces.size()));
            entry->setProperty ("soft", juce::Array<juce::var> { s.soft[0], s.soft[1], s.soft[2], s.soft[3] });
            entry->setProperty ("softCurve", s.softCurve);
            surfaces.add (juce::var (entry));
        }
        mapping->setProperty ("surfaces", surfaces);
        mapping->setProperty ("selected", selected);
        mapping->setProperty ("curved", layout.surfaces[(size_t) selected].shape.curved);
        mapping->setProperty ("points", layout.surfaces[(size_t) selected].shape.numEdgePoints());
        mapping->setProperty ("max", ProjectionLayout::maxSurfaces);
    }
    state->setProperty ("mapping", juce::var (mapping));
    render->setProperty ("width",  processor.renderWidth.load());
    render->setProperty ("height", processor.renderHeight.load());
    render->setProperty ("fps",    juce::roundToInt (processor.renderFps.load()));
    state->setProperty ("render", juce::var (render));

    // OSC cue output
    auto* cues = new juce::DynamicObject();
    cues->setProperty ("enabled",   processor.cues.isEnabled());
    cues->setProperty ("host",      processor.cues.getHost());
    cues->setProperty ("port",      processor.cues.getPort());
    cues->setProperty ("connected", processor.cues.isConnected());
    state->setProperty ("cues", juce::var (cues));

    // Recording
    auto& recorder = processor.recorder;
    const auto settings = recorder.getSettings();
    auto* record = new juce::DynamicObject();
    record->setProperty ("available", VideoRecorder::isAvailable());
    record->setProperty ("recording", recorder.isRecording());
    record->setProperty ("finishing", recorder.isFinishing());
    record->setProperty ("seconds",   (int) recorder.getElapsedSeconds());
    record->setProperty ("file",      recorder.getFile().getFileName());
    record->setProperty ("saved",     ! recorder.isRecording() && ! recorder.isFinishing() && recorder.getFile().existsAsFile());
    record->setProperty ("error",     recorder.getLastError());
    record->setProperty ("dropped",   recorder.getDroppedFrames() / 30);   // coarse, so the status isn't resent every frame
    record->setProperty ("width",     recorder.getRecordedSize().x);
    record->setProperty ("height",    recorder.getRecordedSize().y);
    record->setProperty ("size",      settings.size);
    record->setProperty ("codec",     settings.codec);
    record->setProperty ("audio",     settings.audio);
    record->setProperty ("folder",    recorder.getFolder().getFullPathName().replace (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName(), "~"));
    record->setProperty ("waiting",   recorder.isRecording() && recorder.getRecordedSize().x == 0);
    state->setProperty ("record", juce::var (record));

    return juce::var (state);
}

// Serves the page's files (embedded at build time from Source/WebUI) to the web view.
std::optional<juce::WebBrowserComponent::Resource> LumenEditor::getResource (const juce::String& url) const
{
    auto file = url.fromLastOccurrenceOf ("/", false, false).upToFirstOccurrenceOf ("?", false, false);
    if (file.isEmpty())
        file = "index.html";

    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        if (file != BinaryData::originalFilenames[i])
            continue;

        int size = 0;
        if (auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
        {
            const auto* bytes = reinterpret_cast<const std::byte*> (data);
            return juce::WebBrowserComponent::Resource { { bytes, bytes + size }, mimeTypeFor (file) };
        }
    }

    return std::nullopt;
}

//==============================================================================
void LumenEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    // A recessed window for the visuals: dark rim, then a faint highlight on the lower edge.
    const auto frame = visualizer->getBounds().toFloat().expanded (1.5f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (frame, 6.0f, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (frame.expanded (1.5f), 7.0f, 1.0f);
}

void LumenEditor::setSidebarWidth (int width)
{
    processor.sidebarWidth.store (juce::jlimit (LumenProcessor::minSidebarWidth,
                                                juce::jmax (LumenProcessor::minSidebarWidth, getWidth() - 320), width));
    resized();
    repaint();
}

LumenEditor::SidebarDivider::SidebarDivider()
{
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    setRepaintsOnMouseActivity (true);
}

void LumenEditor::SidebarDivider::paint (juce::Graphics& g)
{
    // A slim grip in the middle, lit while you're on it.
    const auto active = isMouseOverOrDragging();
    const auto grip = getLocalBounds().toFloat().withSizeKeepingCentre (3.0f, active ? 64.0f : 36.0f);
    g.setColour (active ? juce::Colour (0xff3d8bff) : juce::Colours::white.withAlpha (0.12f));
    g.fillRoundedRectangle (grip, 1.5f);
}

void LumenEditor::SidebarDivider::mouseDown (const juce::MouseEvent&)
{
    if (onDragStart)
        onDragStart();
}

void LumenEditor::SidebarDivider::mouseDrag (const juce::MouseEvent& e)
{
    if (onDrag)
        onDrag (e.getDistanceFromDragStartX());
}

void LumenEditor::SidebarDivider::mouseDoubleClick (const juce::MouseEvent&)
{
    if (onReset)
        onReset();
}

void LumenEditor::resized()
{
    auto area = getLocalBounds();
    const auto sidebar = juce::jlimit (LumenProcessor::minSidebarWidth, juce::jmax (LumenProcessor::minSidebarWidth, getWidth() - 320),
                                       processor.sidebarWidth.load());
    browser->setBounds (area.removeFromRight (sidebar));
    divider.setBounds (area.getRight() - bezel, 0, bezel, getHeight());   // over the frame's edge, beside the sidebar
    visualizer->setBounds (area.reduced (bezel));
}

void LumenEditor::timerCallback()
{
    if (! pageReady)
        return;

    // Live cue levels for the page's meters
    juce::Array<juce::var> meters;
    for (int src = 1; src < Params::numSources; ++src)
        meters.add (processor.getSourceValue (src));   // audio cues, then modulators
    browser->emitEventIfBrowserIsVisible ("meters", meters);

    // Where modulation has actually put each setting (shown on the sliders): the visual
    // settings, then the effect layers' amounts.
    juce::Array<juce::var> modulated;
    for (auto value : processor.getModulatedVisuals())
        modulated.add (value);
    for (auto& layer : processor.getEffectLayers())
        modulated.add (layer.amount);
    browser->emitEventIfBrowserIsVisible ("modulation", modulated);

    // The Cymatics lights where they are right now (moving, pulsing), for the light panel:
    // x, y, width, height, rotation, on, red, green, blue for each.
    if (juce::roundToInt (processor.state.getRawParameterValue (Params::scene)->load()) == Params::cymaticsSceneIndex)
    {
        juce::Array<juce::var> lights;
        for (auto& light : processor.cymatics.getLastLights())
            for (auto value : { light.x, light.y, light.sizeX, light.sizeY, light.rotation, light.on ? 1.0f : 0.0f,
                                light.red, light.green, light.blue })
                lights.add (value);
        browser->emitEventIfBrowserIsVisible ("cymLights", lights);
    }

    // Game controller: the mapping when it changes, and which inputs are active right now.
    {
        auto& pad = processor.gamepad;
        const auto connected = pad.getState().connected;
        if (pad.getChangeCount() != lastGamepadChange || connected != lastGamepadConnected)
        {
            lastGamepadChange = pad.getChangeCount();
            lastGamepadConnected = connected;
            browser->emitEventIfBrowserIsVisible ("gamepad", gamepadState());
        }
        if (connected)
        {
            juce::Array<juce::var> active;
            for (auto input : pad.getActiveInputs())
                active.add (input);
            browser->emitEventIfBrowserIsVisible ("gamepadLive", active);
        }
    }

    if (const auto change = processor.midiLearn.getChangeCount(); change != lastLearnChange)
    {
        lastLearnChange = change;
        browser->emitEventIfBrowserIsVisible ("learn", learnState());
    }

    // The full status (presets, clips, outputs) is bigger and changes rarely: a few times a
    // second is plenty. Anything clicked in the sidebar gets its status back straight away.
    if (++statusTicks < 4)
        return;

    statusTicks = 0;

    // Custom shaders: what's loaded, and what each costs on the graphics chip
    {
        const auto shaders = shaderState();
        if (const auto json = juce::JSON::toString (shaders, true); json != lastShaderStatus)
        {
            lastShaderStatus = json;
            browser->emitEventIfBrowserIsVisible ("shaders", shaders);
        }
    }

    const auto status = statusState();
    if (const auto json = juce::JSON::toString (status, true); json != lastStatus)
    {
        lastStatus = json;
        browser->emitEventIfBrowserIsVisible ("status", status);
    }
}

void LumenEditor::chooseMediaFile()
{
    juce::StringArray patterns;
    for (auto& extension : MediaSource::imageExtensions()) patterns.add ("*." + extension);
    for (auto& extension : MediaSource::videoExtensions()) patterns.add ("*." + extension);
    for (auto& extension : ModelLoader::extensions())      patterns.add ("*." + extension);

    fileChooser = std::make_unique<juce::FileChooser> ("Choose an image, video or 3D model",
                                                       processor.media.getFile().getParentDirectory(),
                                                       patterns.joinIntoString (";"));

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
    {
        if (const auto file = chooser.getResult(); file.existsAsFile())
            processor.loadMedia (file);
    });
}

juce::File LumenEditor::tourFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
       #if JUCE_MAC
        .getChildFile ("Application Support")
       #endif
        .getChildFile ("Lumen").getChildFile ("tour-seen.txt");
}

void LumenEditor::chooseLayerBFile()
{
    juce::StringArray patterns;
    for (auto& extension : MediaSource::imageExtensions()) patterns.add ("*." + extension);
    for (auto& extension : MediaSource::videoExtensions()) patterns.add ("*." + extension);

    fileChooser = std::make_unique<juce::FileChooser> ("Choose an image or video for layer B",
                                                       processor.layerB.getFile().getParentDirectory(),
                                                       patterns.joinIntoString (";"));

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
    {
        if (const auto file = chooser.getResult(); file.existsAsFile())
            processor.loadLayerB (file);
    });
}

void LumenEditor::chooseClips()
{
    juce::StringArray patterns;
    for (auto& extension : MediaSource::imageExtensions()) patterns.add ("*." + extension);
    for (auto& extension : MediaSource::videoExtensions()) patterns.add ("*." + extension);
    for (auto& extension : ModelLoader::extensions())      patterns.add ("*." + extension);

    fileChooser = std::make_unique<juce::FileChooser> ("Add clips: images, videos or 3D models",
                                                       processor.media.getFile().getParentDirectory(),
                                                       patterns.joinIntoString (";"));

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& chooser)
    {
        processor.addClips (chooser.getResults());
    });
}

void LumenEditor::chooseLogo()
{
    juce::StringArray patterns;
    for (auto& extension : Overlays::logoExtensions()) patterns.add ("*." + extension);

    fileChooser = std::make_unique<juce::FileChooser> ("Choose a logo (PNG with transparency or SVG work best)",
                                                       processor.overlays.getLogoFile().getParentDirectory(),
                                                       patterns.joinIntoString (";"));

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (! file.existsAsFile())
            return;

        logoError.clear();
        if (! processor.overlays.loadLogo (file, logoError))
            return;

        // Choosing a logo is a clear sign it should show.
        if (auto* show = processor.state.getParameter (Params::logoShow); show != nullptr && show->getValue() < 0.5f)
        {
            show->beginChangeGesture();
            show->setValueNotifyingHost (1.0f);
            show->endChangeGesture();
        }
    });
}

void LumenEditor::chooseCymImage()
{
    juce::StringArray patterns;
    for (auto& extension : Overlays::logoExtensions()) patterns.add ("*." + extension);

    fileChooser = std::make_unique<juce::FileChooser> ("Choose a picture for the Custom Image light (bright on dark works best)",
                                                       processor.overlays.getLightImageFile().getParentDirectory(),
                                                       patterns.joinIntoString (";"));

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (! file.existsAsFile())
            return;

        cymImageError.clear();
        processor.overlays.loadLightImage (file, cymImageError);
    });
}

void LumenEditor::togglePopOut()
{
    if (popOutWindow != nullptr)
    {
        popOutWindow.reset();
        return;
    }

    popOutWindow = std::make_unique<PopOutWindow> (processor, [safe = juce::Component::SafePointer<LumenEditor> (this)]
    {
        // Defer: the window can't delete itself from inside its own callback.
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr && safe->popOutWindow != nullptr)
                safe->togglePopOut();
        });
    });
}
