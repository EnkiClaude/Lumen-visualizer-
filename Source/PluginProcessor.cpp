#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FlashSafety.h"

LumenProcessor::LumenProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      state (*this, nullptr, "Lumen", Params::createLayout()),
      analyzer ({ state.getRawParameterValue (Params::inputGain),
                  state.getRawParameterValue (Params::attack),
                  state.getRawParameterValue (Params::release),
                  state.getRawParameterValue (Params::sensitivity),
                  state.getRawParameterValue (Params::fallbackBpm) }),
      sideAnalyzer ({ state.getRawParameterValue (Params::inputGain),
                      state.getRawParameterValue (Params::attack),
                      state.getRawParameterValue (Params::release),
                      state.getRawParameterValue (Params::sensitivity),
                      state.getRawParameterValue (Params::fallbackBpm) }),
      midiLearn (*this),
      osc (state)
{
    resetMapCorners();
    for (int i = 0; i < Params::numVisuals; ++i)
        visualValues[(size_t) i] = state.getRawParameterValue (Params::visualIds[i]);

    for (int s = 0; s < Params::numModSlots; ++s)
    {
        slotSources[(size_t) s]      = state.getRawParameterValue (Params::slotSource (s));
        slotDestinations[(size_t) s] = state.getRawParameterValue (Params::slotDestination (s));
        slotAmounts[(size_t) s]      = state.getRawParameterValue (Params::slotAmount (s));
        slotBothWays[(size_t) s]     = state.getRawParameterValue (Params::slotBothWays (s));
    }

    analyseBusParam = state.getRawParameterValue (Params::analyseBus);
    sceneParam = state.getRawParameterValue (Params::scene);
    cymPitchSourceParam = state.getRawParameterValue (Params::cymPitchSource);

    for (int l = 0; l < Params::numEffectLayers; ++l)
    {
        layerTypes[(size_t) l]   = state.getRawParameterValue (Params::layerType (l));
        layerAmounts[(size_t) l] = state.getRawParameterValue (Params::layerAmount (l));
        layerSources[(size_t) l] = state.getRawParameterValue (Params::layerSource (l));
        layerDepths[(size_t) l]  = state.getRawParameterValue (Params::layerDepth (l));
    }

    // A look includes which custom shader each slot holds.
    presets.getShaders = [this]
    {
        PresetManager::ShaderIds ids;
        for (int slot = 0; slot < (int) ids.size(); ++slot)
            ids[(size_t) slot] = shaders.getSlot (slot).id;
        return ids;
    };
    presets.setShaders = [this] (const PresetManager::ShaderIds& ids)
    {
        for (int slot = 0; slot < (int) ids.size(); ++slot)
        {
            juce::String error;
            if (ids[(size_t) slot].isEmpty() || ! shaders.load (slot, ids[(size_t) slot], error))
                shaders.clear (slot);
        }
    };

    setOscPort (defaultOscPort);
    osc.onCommand = [this] (const juce::String& command, const juce::OSCMessage& message) { handleOscCommand (command, message); };
    FlashSafety::load();

    startTimerHz (30);   // smooth enough for crossfader glides
}

LumenProcessor::~LumenProcessor()
{
    stopTimer();
    cancelPendingUpdate();
}

bool LumenProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainIn  = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainIn != mainOut)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sidechain = layouts.getChannelSet (true, 1);
        if (! sidechain.isDisabled() && sidechain != juce::AudioChannelSet::mono() && sidechain != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

void LumenProcessor::prepareToPlay (double sampleRate, int)
{
    analyzer.prepare (sampleRate);
    sideAnalyzer.prepare (sampleRate);
    recorder.prepareAudio (sampleRate);
}

void LumenProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    midiLearn.processMidi (midi);

    // MIDI notes from C1 play clips; Program Change recalls presets (in list order). While the
    // Cymatics scene takes its pitch from MIDI, notes play it instead.
    const auto notesToCymatics = juce::roundToInt (sceneParam->load()) == Params::cymaticsSceneIndex
                              && juce::roundToInt (cymPitchSourceParam->load()) == Params::pitchMidi;

    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();

        if (message.isNoteOn())
            noteChanged (message.getNoteNumber(), message.getFloatVelocity());
        else if (message.isNoteOff())
            noteChanged (message.getNoteNumber(), 0.0f);
        else if (message.isAllNotesOff() || message.isAllSoundOff())
        {
            numHeldNotes = 0;
            midiNoteVelocity.store (0.0f);
            for (auto& v : midiChordVelocity) v.store (0.0f);
        }

        if (message.isNoteOn() && message.getNoteNumber() >= Params::firstClipNote && ! notesToCymatics)
        {
            pendingClip.store (message.getNoteNumber() - Params::firstClipNote);
            triggerAsyncUpdate();
        }
        else if (message.isProgramChange())
        {
            pendingProgram.store (message.getProgramChangeNumber());
            triggerAsyncUpdate();
        }
    }

    // Host transport drives the beat/bar ramps.
    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            const auto timeSig = position->getTimeSignature().orFallback (juce::AudioPlayHead::TimeSignature {});
            analyzer.setTransport (position->getIsPlaying(),
                                   position->getPpqPosition().orFallback (0.0),
                                   position->getBpm().orFallback (120.0),
                                   timeSig.numerator);
        }
        else
        {
            analyzer.clearTransport();
        }
    }
    else
    {
        analyzer.clearTransport();
    }

    // Choose what to analyse: main input, or the sidechain if it's selected and connected.
    // A connected sidechain is also always heard by its own analyser, for the SC cues, so one
    // track (say the kick) can drive some settings while the whole mix drives the rest.
    const auto sidechain = getBusCount (true) > 1 && getBus (true, 1)->isEnabled()
                        && getBus (true, 1)->getNumberOfChannels() > 0;
    sidechainConnected.store (sidechain);
    const auto useSidechain = sidechain && analyseBusParam->load() > 0.5f;

    analyzer.pushSamples (useSidechain ? getBusBuffer (buffer, true, 1)
                                       : getBusBuffer (buffer, true, 0));
    if (sidechain)
        sideAnalyzer.pushSamples (getBusBuffer (buffer, true, 1));

    // Recordings get the audio passing through (or the mic, in the standalone app).
    recorder.pushAudio (getBusBuffer (buffer, true, 0));

    // The plugin is a pass-through, so the main bus is left untouched. In the standalone
    // app there's nothing to pass through to, and playing the mic back would feed back.
    if (wrapperType == wrapperType_Standalone)
        buffer.clear();
    else
        for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
            buffer.clear (ch, 0, buffer.getNumSamples());
}

void LumenProcessor::applyCymLightPreset (int preset)
{
    using namespace Params;

    auto set = [this] (const juce::String& id, float plain)
    {
        if (auto* param = state.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (plain));
            param->endChangeGesture();
        }
    };

    // x and y in dish radii (-1.5..1.5); size and intensity as their sliders (0..1).
    struct Light { int shape; float x, y, size, intensity, height, aspect, rotation, thickness; int count, rows; float softness, hue, saturation, kelvin; };
    std::vector<Light> lights;

    switch (preset)
    {
        case 0:   // a ring light straight overhead, as for a phone video
            lights = { { shapeRing, 0.0f, 0.0f, 0.55f, 0.5f, 1.2f, 1.0f, 0.0f, 0.15f, 4, 3, 0.1f, 0.0f, 0.0f, 6500.0f } };
            break;
        case 1:   // a big diffused softbox above
            lights = { { shapeSoftbox, 0.0f, 0.15f, 0.6f, 0.45f, 1.5f, 1.4f, 0.0f, 0.3f, 4, 3, 0.4f, 0.0f, 0.0f, 5000.0f } };
            break;
        case 2:   // a window to one side, its panes split by bars
            lights = { { shapeGrid, 0.3f, 0.36f, 0.45f, 0.5f, 1.2f, 1.3f, 0.0f, 0.12f, 3, 2, 0.12f, 0.08f, 0.0f, 5600.0f } };
            break;
        case 3:   // two upright LED bars either side
            lights = { { shapeStrip, -0.45f, 0.0f, 0.5f, 0.55f, 1.0f, 1.0f, 90.0f, 0.06f, 4, 3, 0.08f, 0.0f, 0.0f, 6500.0f },
                       { shapeStrip,  0.45f, 0.0f, 0.5f, 0.55f, 1.0f, 1.0f, 90.0f, 0.06f, 4, 3, 0.08f, 0.0f, 0.0f, 6500.0f } };
            break;
        case 4:   // red, green and blue bulbs in a triangle: colour where their reflections cross
            lights = { { shapeDisc,  0.0f,   0.45f, 0.28f, 0.6f, 1.4f, 1.0f, 0.0f, 0.2f, 4, 3, 0.35f, 0.0f,  1.0f, 6500.0f },
                       { shapeDisc, -0.39f, -0.22f, 0.28f, 0.6f, 1.4f, 1.0f, 0.0f, 0.2f, 4, 3, 0.35f, 0.33f, 1.0f, 6500.0f },
                       { shapeDisc,  0.39f, -0.22f, 0.28f, 0.6f, 1.4f, 1.0f, 0.0f, 0.2f, 4, 3, 0.35f, 0.66f, 1.0f, 6500.0f } };
            break;
        default:
            return;
    }

    for (int l = 0; l < numCymLights; ++l)
    {
        set (cymLightId (l, "On"), l < (int) lights.size() ? 1.0f : 0.0f);
        if (l >= (int) lights.size())
            continue;

        const auto& light = lights[(size_t) l];
        set (visualIds[cymLightVisual (l, 0)], light.x / 3.0f + 0.5f);
        set (visualIds[cymLightVisual (l, 1)], light.y / 3.0f + 0.5f);
        set (visualIds[cymLightVisual (l, 2)], light.size);
        set (visualIds[cymLightVisual (l, 3)], light.intensity);
        set (cymLightId (l, "Shape"), (float) light.shape);
        set (cymLightId (l, "Height"), light.height);
        set (cymLightId (l, "Aspect"), light.aspect);
        set (cymLightId (l, "Rotation"), light.rotation);
        set (cymLightId (l, "Detail"), light.thickness);
        set (cymLightId (l, "Count"), (float) light.count);
        set (cymLightId (l, "Rows"), (float) light.rows);
        set (cymLightId (l, "Softness"), light.softness);
        set (cymLightId (l, "Hue"), light.hue);
        set (cymLightId (l, "Sat"), light.saturation);
        set (cymLightId (l, "Kelvin"), light.kelvin);
        set (cymLightId (l, "Motion"), (float) motionNone);
        set (cymLightId (l, "React"), 0.0f);
    }
}

void LumenProcessor::noteChanged (int note, float velocity)
{
    // Take the key out of the held list, then (when pressed) put it at the end: the newest.
    int kept = 0;
    for (int i = 0; i < numHeldNotes; ++i)
        if (heldNotes[(size_t) i] != note)
        {
            heldNotes[(size_t) kept] = heldNotes[(size_t) i];
            heldVelocities[(size_t) kept++] = heldVelocities[(size_t) i];
        }
    numHeldNotes = kept;

    if (velocity > 0.0f)
    {
        if (numHeldNotes == (int) heldNotes.size())   // full: forget the oldest
        {
            std::move (heldNotes.begin() + 1, heldNotes.end(), heldNotes.begin());
            std::move (heldVelocities.begin() + 1, heldVelocities.end(), heldVelocities.begin());
            --numHeldNotes;
        }
        heldNotes[(size_t) numHeldNotes] = note;
        heldVelocities[(size_t) numHeldNotes++] = velocity;
    }

    if (numHeldNotes > 0)   // the newest key still down sets the pitch
    {
        midiNoteHz.store ((float) juce::MidiMessage::getMidiNoteInHertz (heldNotes[(size_t) numHeldNotes - 1]));
        midiNoteVelocity.store (heldVelocities[(size_t) numHeldNotes - 1]);
    }
    else
    {
        midiNoteVelocity.store (0.0f);   // the pitch stays, for the pattern to fade out on
    }

    // The rest of a chord, newest first
    for (int i = 0; i < (int) midiChordHz.size(); ++i)
    {
        const auto held = numHeldNotes - 2 - i;
        if (held >= 0)
            midiChordHz[(size_t) i].store ((float) juce::MidiMessage::getMidiNoteInHertz (heldNotes[(size_t) held]));
        midiChordVelocity[(size_t) i].store (held >= 0 ? heldVelocities[(size_t) held] : 0.0f);
    }
}

float LumenProcessor::getSourceValue (int source, bool bothWays) const
{
    if (Params::isGamepadSource (source))   // sticks rest in the middle: "both ways" swings around it
    {
        const auto value = gamepad.getAxisSource (source - Params::srcStickLX);
        return bothWays ? value * 2.0f - 1.0f : value;
    }

    if (Params::isSideSource (source))
    {
        const auto value = ! sidechainConnected.load() ? 0.0f
                         : source >= Params::srcSideKick ? sideAnalyzer.getDrum (source - Params::srcSideKick)
                         : sideAnalyzer.getSource (source == Params::srcSideHit ? Params::srcOnset
                                                                                : Params::srcLevel + (source - Params::srcSideLevel));
        return bothWays ? value * 2.0f - 1.0f : value;
    }

    if (source >= Params::numAudioSources && ! Params::isDrumSource (source))
        return modulators.getValue (source, bothWays);

    const auto value = Params::isDrumSource (source) ? analyzer.getDrum (source - Params::srcKick)
                                                     : analyzer.getSource (source);
    return bothWays ? value * 2.0f - 1.0f : value;
}

namespace
{
    // What a source adds at a given amount. Routes set to "both ways" swing the setting down
    // as well as up: -amount .. +amount instead of 0 .. amount.
    float contribution (const LumenProcessor& p, int source, float amount, bool bothWays = false)
    {
        return amount * p.getSourceValue (source, bothWays);
    }
}

std::array<float, Params::numVisuals> LumenProcessor::getModulatedVisuals() const
{
    std::array<float, Params::numVisuals> values {};

    for (size_t i = 0; i < values.size(); ++i)
        values[i] = visualValues[i]->load();

    macros.apply (values);   // settings assigned to a macro follow it

    for (size_t s = 0; s < (size_t) Params::numModSlots; ++s)
    {
        const auto source      = (int) slotSources[s]->load();
        const auto destination = Params::visualForDestination ((int) slotDestinations[s]->load());

        if (source == Params::srcNone || destination < 0)
            continue;

        values[(size_t) destination] += contribution (*this, source, slotAmounts[s]->load(), slotBothWays[s]->load() > 0.5f);
    }

    for (auto& v : values)
        v = juce::jlimit (0.0f, 1.0f, v);

    return values;
}

std::array<LumenProcessor::EffectLayer, Params::numEffectLayers> LumenProcessor::getEffectLayers() const
{
    std::array<EffectLayer, Params::numEffectLayers> layers;

    for (size_t l = 0; l < layers.size(); ++l)
    {
        auto amount = macros.applyToLayer ((int) l, layerAmounts[l]->load())
                    + contribution (*this, (int) layerSources[l]->load(), layerDepths[l]->load());

        // Routes can drive a layer's amount too (destinations after the visual settings).
        for (size_t s = 0; s < (size_t) Params::numModSlots; ++s)
        {
            const auto source = (int) slotSources[s]->load();
            if (source != Params::srcNone && (int) slotDestinations[s]->load() == Params::destinationForLayer ((int) l))
                amount += contribution (*this, source, slotAmounts[s]->load(), slotBothWays[s]->load() > 0.5f);
        }

        layers[l].type   = (int) layerTypes[l]->load();
        layers[l].amount = juce::jlimit (0.0f, 1.0f, amount);
    }

    return layers;
}

int LumenProcessor::addRoute (int source, int destination, float amount)
{
    for (int s = 0; s < Params::numModSlots; ++s)
    {
        if ((int) slotSources[(size_t) s]->load() != Params::srcNone && (int) slotDestinations[(size_t) s]->load() != 0)
            continue;

        setChoice (Params::slotSource (s), source);
        setChoice (Params::slotDestination (s), destination);
        if (auto* param = state.getParameter (Params::slotAmount (s)))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (amount));
            param->endChangeGesture();
        }

        // A new route from an LFO swings both ways to begin with; anything else goes up only.
        if (auto* param = state.getParameter (Params::slotBothWays (s)))
        {
            const auto isLfo = juce::isPositiveAndBelow (source - Params::srcLfo1, Params::numLfos);
            param->beginChangeGesture();
            param->setValueNotifyingHost (isLfo ? 1.0f : 0.0f);
            param->endChangeGesture();
        }
        return s;
    }

    return -1;
}

bool LumenProcessor::loadMedia (const juce::File& file, bool switchMediaModeOn)
{
    const auto generation = ++mediaLoadGeneration;

    // Videos stream from disk and open quickly: no cache.
    if (! MediaCache::isCacheable (file))
    {
        juce::String error;
        if (! media.load (file, error))
            return false;

        showMedia ({}, file, switchMediaModeOn);
        return true;
    }

    // Images and models: instant if cached (e.g. preloaded clips), otherwise decoded off the
    // message thread, since big ones take a while.
    if (auto item = cache.find (file))
    {
        showMedia (*item, file, switchMediaModeOn);
        return true;
    }

    if (! file.existsAsFile())
    {
        media.setLoadError (file.getFileName() + ": File not found");
        return false;
    }

    media.setLoading (file.getFileName());

    juce::Thread::launch ([weak = juce::WeakReference<LumenProcessor> (this), file, generation, switchMediaModeOn]
    {
        juce::String error;
        auto item = MediaCache::decode (file, error);

        juce::MessageManager::callAsync ([weak, file, generation, switchMediaModeOn, item, error]
        {
            if (weak == nullptr)
                return;

            if (item.has_value())
                weak->cache.insert (file, *item);

            if (weak->mediaLoadGeneration != generation)
                return;   // something newer was requested meanwhile

            if (! item.has_value())
                weak->media.setLoadError (file.getFileName() + ": " + error);   // the previous media stays up
            else
                weak->showMedia (*item, file, switchMediaModeOn);
        });
    });

    return true;
}

void LumenProcessor::showMedia (const MediaCache::Item& item, const juce::File& file, bool switchMediaModeOn)
{
    if (item.model != nullptr)
    {
        media.setModel (item.model, file);

        // A model with its own colours or textures starts in the Original style.
        if (item.model->hasOwnColours && (int) state.getRawParameterValue (Params::modelStyle)->load() == Params::styleShaded)
            setChoice (Params::modelStyle, Params::styleOriginal);
    }
    else if (item.image != nullptr)
    {
        media.setImage (item.image, file);
    }

    if (switchMediaModeOn && (int) state.getRawParameterValue (Params::mediaMode)->load() == Params::mediaOff)
        setChoice (Params::mediaMode, Params::mediaOnly);
}

//==============================================================================
void LumenProcessor::addClips (const juce::Array<juce::File>& files)
{
    for (auto& file : files)
    {
        if (MediaSource::isSupported (file) && ! clips.contains (file))
        {
            clips.add (file);
            clipTransitions.add (-1);
        }
    }

    preloadClips();
}

void LumenProcessor::removeClip (int index)
{
    if (! juce::isPositiveAndBelow (index, clips.size()))
        return;

    clips.remove (index);
    clipTransitions.remove (index);
    launcher.cancel (Launcher::clip);

    if (currentClip == index)
        currentClip = -1;
    else if (currentClip > index)
        --currentClip;
}

void LumenProcessor::moveClip (int from, int to)
{
    if (! juce::isPositiveAndBelow (from, clips.size()) || ! juce::isPositiveAndBelow (to, clips.size()) || from == to)
        return;

    clips.move (from, to);
    clipTransitions.move (from, to);
    launcher.cancel (Launcher::clip);

    if (currentClip == from)
        currentClip = to;
    else if (from < currentClip && to >= currentClip)
        --currentClip;
    else if (from > currentClip && to <= currentClip)
        ++currentClip;
}

void LumenProcessor::clearClips()
{
    clips.clear();
    clipTransitions.clear();
    currentClip = -1;
    launcher.cancel (Launcher::clip);
}

void LumenProcessor::setClipTransition (int index, int style)
{
    if (juce::isPositiveAndBelow (index, clipTransitions.size()))
        clipTransitions.set (index, juce::jlimit (-1, Params::launchTransitionNames.size() - 1, style));
}

//==============================================================================
void LumenProcessor::launchPreset (const juce::String& name)
{
    launcher.launch (Launcher::preset, [this, name] { presets.load (name); }, name);
}

void LumenProcessor::launchPresetIndex (int index)
{
    const auto& list = presets.list();
    if (juce::isPositiveAndBelow (index, (int) list.size()))
        launchPreset (list[(size_t) index].name);
}

void LumenProcessor::launchPresetStep (int delta)
{
    const auto& list = presets.list();
    const auto count = (int) list.size();
    if (count == 0)
        return;

    const auto from = launcher.isWaiting (Launcher::preset) ? launcher.getWaitingTarget (Launcher::preset).toString()
                                                            : presets.getCurrentName();
    auto index = 0;
    for (int i = 0; i < count; ++i)
        if (list[(size_t) i].name == from)
            index = i;

    launchPresetIndex (((index + delta) % count + count) % count);
}

void LumenProcessor::launchClip (int index)
{
    if (! juce::isPositiveAndBelow (index, clips.size()))
        return;

    launcher.launch (Launcher::clip, [this, file = clips[index]]
    {
        // The list may have changed while it waited: find the clip again.
        if (const auto now = clips.indexOf (file); now >= 0)
            playClip (now);
    }, index, clipTransitions[index]);
}

void LumenProcessor::launchClipStep (int delta)
{
    const auto count = clips.size();
    if (count == 0)
        return;

    const auto from = launcher.isWaiting (Launcher::clip) ? (int) launcher.getWaitingTarget (Launcher::clip) : currentClip;

    if ((int) state.getRawParameterValue (Params::clipOrder)->load() == 1 && count > 1)   // random, never the same twice
        launchClip ((juce::jmax (0, from) + 1 + random.nextInt (count - 1)) % count);
    else
        launchClip (((from + delta) % count + count) % count);
}

void LumenProcessor::launchMutate()
{
    launcher.launch (Launcher::look, [this] { mutateLook(); }, "Mutate");
}

void LumenProcessor::launchRandomise()
{
    launcher.launch (Launcher::look, [this] { randomiseLook(); }, "Randomise");
}

void LumenProcessor::launchCrossfade (int deck)
{
    launcher.launch (Launcher::crossfade, [this, deck] { crossfader.go (deck); }, deck);
}

bool LumenProcessor::playClip (int index)
{
    if (! juce::isPositiveAndBelow (index, clips.size()))
        return false;

    currentClip = index;
    loadMedia (clips[index]);
    preloadClips();
    return true;
}

void LumenProcessor::stepClip (int delta)
{
    const auto count = clips.size();
    if (count == 0)
        return;

    if ((int) state.getRawParameterValue (Params::clipOrder)->load() == 1 && count > 1)   // random, never the same twice
        playClip ((juce::jmax (0, currentClip) + 1 + random.nextInt (count - 1)) % count);
    else
        playClip (((currentClip + delta) % count + count) % count);
}

// Decode the clips that are likely to play next, starting after the current one.
void LumenProcessor::preloadClips()
{
    juce::Array<juce::File> order;
    for (int i = 1; i <= clips.size(); ++i)
        order.add (clips[(juce::jmax (0, currentClip) + i) % clips.size()]);

    cache.preload (order);
}

void LumenProcessor::handleAsyncUpdate()
{
    if (const auto clip = pendingClip.exchange (-1); clip >= 0)
        launchClip (clip);

    if (const auto program = pendingProgram.exchange (-1); program >= 0)
        launchPresetIndex (program);
}

// OSC addresses other than parameters: /lumen/media/..., /lumen/clip/..., /lumen/preset/...
void LumenProcessor::handleOscCommand (const juce::String& command, const juce::OSCMessage& message)
{
    const auto hasString = ! message.isEmpty() && message[0].isString();
    const auto number = message.isEmpty() ? 0 : message[0].isInt32()   ? message[0].getInt32()
                                              : message[0].isFloat32() ? juce::roundToInt (message[0].getFloat32()) : 0;

    // A camera by part of its name, or its number in the list (from 1).
    auto cameraCommand = [&] (int layer)
    {
        const auto cameras = listCameras();
        juce::String id;
        for (size_t i = 0; i < cameras.size(); ++i)
            if (hasString ? cameras[i].name.containsIgnoreCase (message[0].getString()) : (int) i == number - 1)
                id = cameras[i].id;
        juce::String error;
        if (id.isEmpty())
            (layer == 0 ? media : layerB).setLoadError ("No camera like that");
        else
            useCamera (layer, id, error);
    };

    if      (command == "media/load" && hasString)  loadMedia (juce::File (message[0].getString()));
    else if (command == "media/clear")              clearMedia();
    else if (command == "media/camera")             cameraCommand (0);
    else if (command == "media/b/load" && hasString) loadLayerB (juce::File (message[0].getString()));
    else if (command == "media/b/clear")            clearLayerB();
    else if (command == "media/b/camera")           cameraCommand (1);
    else if (command == "media/recenter")           recenterMedia();
    else if (command == "clip/load")                launchClip (number - 1);   // clips are numbered from 1
    else if (command == "clip/next")                launchClipStep (1);
    else if (command == "clip/prev")                launchClipStep (-1);
    else if (command == "clip/add" && hasString)    addClips ({ juce::File (message[0].getString()) });
    else if (command == "preset/load" && hasString) launchPreset (message[0].getString());
    else if (command == "preset/load")              launchPresetIndex (number - 1);
    else if (command == "mutate")                   launchMutate();
    else if (command == "randomise")                launchRandomise();
    else if (command == "crossfade/a")              launchCrossfade (0);
    else if (command == "crossfade/b")              launchCrossfade (1);
    else if (command == "crossfade/grab/a")         crossfader.grabDeck (0);
    else if (command == "crossfade/grab/b")         crossfader.grabDeck (1);
    else if (command == "preset/next")              launchPresetStep (1);
    else if (command == "preset/prev")              launchPresetStep (-1);
    else if (command == "overlay/text" && hasString)
    {
        auto style = overlays.getTextStyle();
        style.text = message[0].getString().replace ("\\n", "\n");   // "\n" in the string starts a new line
        setOverlayText (style);
    }
    else if (command == "overlay/text/next")        overlays.stepCue (1);
    else if (command == "overlay/text/prev")        overlays.stepCue (-1);
    else if (command == "overlay/text/cue")         overlays.setCue (number - 1);   // numbered from 1
    else if (command == "overlay/logo" && hasString)
    {
        juce::String error;
        overlays.loadLogo (juce::File (message[0].getString()), error);
    }
    else if (command == "cymatics/image" && hasString)   // the Custom Image light's picture
    {
        juce::String error;
        overlays.loadLightImage (juce::File (message[0].getString()), error);
    }
    else if (command.startsWith ("shader/"))
    {
        // /lumen/shader/1/load "Liquid Glass" (a built-in shader's name, or a file's path),
        // /lumen/shader/1/clear, /lumen/shader/quality 0-4 (Auto, Low, Medium, High, Ultra)
        const auto parts = juce::StringArray::fromTokens (command, "/", "");
        const auto slot = parts[1].getIntValue() - 1;
        if (parts[1] == "quality")
        {
            shaders.quality.store (juce::jlimit (0, CustomShaders::qualityNames.size() - 1, number));
        }
        else if (parts[2] == "load" && hasString)
        {
            const auto name = message[0].getString();
            juce::String error;
            shaders.load (slot, juce::File::isAbsolutePath (name) ? name : "builtin:" + name, error);
        }
        else if (parts[2] == "clear")
        {
            shaders.clear (slot);
        }
    }
    else if (command == "record/start")             recorder.start();
    else if (command == "record/stop")              recorder.stop();
    else if (command == "record/toggle")            recorder.isRecording() ? recorder.stop() : (void) recorder.start();
}

void LumenProcessor::recenterMedia()
{
    using namespace Params;
    for (auto visual : { mediaZoom, mediaSpin, mediaX, mediaY, mediaWarp })
        setNormalised (visualIds[visual], visualDefaults[visual]);

    ++mediaRecenterCount;
}

void LumenProcessor::clearMedia()
{
    ++mediaLoadGeneration;   // drop any model still loading
    media.clear();
}

bool LumenProcessor::loadLayerB (const juce::File& file)
{
    const auto generation = ++layerBLoadGeneration;

    if (ModelLoader::isModelFile (file))
    {
        layerB.setLoadError (file.getFileName() + ": 3D models go on layer A");
        return false;
    }

    if (! MediaCache::isCacheable (file))   // video
    {
        juce::String error;
        if (! layerB.load (file, error))
            return false;
        if ((int) state.getRawParameterValue (Params::mediaMode)->load() == Params::mediaOff)
            setChoice (Params::mediaMode, Params::mediaOnly);
        return true;
    }

    auto show = [this] (const MediaCache::Item& item, const juce::File& f)
    {
        layerB.setImage (item.image, f);
        if ((int) state.getRawParameterValue (Params::mediaMode)->load() == Params::mediaOff)
            setChoice (Params::mediaMode, Params::mediaOnly);
    };

    if (auto item = cache.find (file))
    {
        show (*item, file);
        return true;
    }

    if (! file.existsAsFile())
    {
        layerB.setLoadError (file.getFileName() + ": File not found");
        return false;
    }

    layerB.setLoading (file.getFileName());
    juce::Thread::launch ([weak = juce::WeakReference<LumenProcessor> (this), file, generation, show]
    {
        juce::String error;
        auto item = MediaCache::decode (file, error);

        juce::MessageManager::callAsync ([weak, file, generation, item, error, show]
        {
            if (weak == nullptr)
                return;
            if (item.has_value())
                weak->cache.insert (file, *item);
            if (weak->layerBLoadGeneration != generation)
                return;

            if (! item.has_value() || item->image == nullptr)
                weak->layerB.setLoadError (file.getFileName() + ": " + error);
            else
                show (*item, file);
        });
    });
    return true;
}

void LumenProcessor::clearLayerB()
{
    ++layerBLoadGeneration;
    layerB.clear();
}

bool LumenProcessor::useCamera (int layer, const juce::String& cameraId, juce::String& error)
{
    auto& target = layer == 0 ? media : layerB;
    auto& other  = layer == 0 ? layerB : media;

    if (other.isCamera() && other.getCamera().id == cameraId)
    {
        error = "That camera is already on layer " + juce::String (layer == 0 ? "B" : "A");
        target.setLoadError (error);
        return false;
    }

    for (const auto& camera : listCameras())
    {
        if (camera.id != cameraId)
            continue;

        ++(layer == 0 ? mediaLoadGeneration : layerBLoadGeneration);   // drop anything still loading
        if (! target.loadCamera (camera, error))
            return false;

        if ((int) state.getRawParameterValue (Params::mediaMode)->load() == Params::mediaOff)
            setChoice (Params::mediaMode, Params::mediaOnly);
        return true;
    }

    error = "That camera isn't connected";
    target.setLoadError (error);
    return false;
}

void LumenProcessor::setOscPort (int port)
{
    osc.connectToPort (port);
    state.state.setProperty ("oscPort", port, nullptr);
}

//==============================================================================
void LumenProcessor::setChoice (const juce::String& paramID, int index)
{
    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramID)))
    {
        param->beginChangeGesture();
        *param = index;
        param->endChangeGesture();
    }
}

void LumenProcessor::setNormalised (const juce::String& paramID, float value)
{
    if (auto* param = state.getParameter (paramID))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (value);
        param->endChangeGesture();
    }
}

void LumenProcessor::stepChoice (const juce::String& paramID, int delta)
{
    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramID)))
    {
        const auto count = param->choices.size();
        setChoice (paramID, ((param->getIndex() + delta) % count + count) % count);
    }
}

void LumenProcessor::randomiseChoice (const juce::String& paramID)
{
    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramID)))
    {
        const auto count = param->choices.size();
        if (count > 1)
            setChoice (paramID, (param->getIndex() + 1 + random.nextInt (count - 1)) % count);   // always a different one
    }
}

void LumenProcessor::randomiseLook()
{
    randomiseChoice (Params::scene);
    randomiseChoice (Params::palette);

    for (auto visual : Params::randomisable)
        setNormalised (Params::visualIds[visual], 0.15f + 0.7f * random.nextFloat());   // stay away from the extremes
}

void LumenProcessor::performAction (const juce::String& action)
{
    if      (action == "nextScene")     stepChoice (Params::scene, 1);
    else if (action == "prevScene")     stepChoice (Params::scene, -1);
    else if (action == "nextPalette")   stepChoice (Params::palette, 1);
    else if (action == "prevPalette")   stepChoice (Params::palette, -1);
    else if (action == "randomise")     launchRandomise();
    else if (action == "mutate")        launchMutate();
    else if (action == "nextPreset")    launchPresetStep (1);
    else if (action == "prevPreset")    launchPresetStep (-1);
    else if (action == "crossfadeA")    launchCrossfade (0);
    else if (action == "crossfadeB")    launchCrossfade (1);
    else if (action == "nextClip")      launchClipStep (1);
    else if (action == "prevClip")      launchClipStep (-1);
    else if (action == "recenterMedia") recenterMedia();
    else if (action == "nextTextCue")   overlays.stepCue (1);
    else if (action == "prevTextCue")   overlays.stepCue (-1);
    else if (action == "recordToggle")  recorder.isRecording() ? recorder.stop() : (void) recorder.start();
    else if (action == "blackout")
    {
        if (auto* param = state.getParameter (Params::blackout))
            setNormalised (Params::blackout, param->getValue() > 0.5f ? 0.0f : 1.0f);
    }
}

void LumenProcessor::mutateLook()
{
    using namespace Params;

    // Small moves, mostly: the sum of two randoms leans toward the middle of the range.
    auto nudge = [this] (float range) { return (random.nextFloat() + random.nextFloat() - 1.0f) * range; };

    for (auto visual : { zoom, warp, kaleido, complexity, trails, echoZoom, echoTwist, wave, saturation, echoWarp, echoCurve })
    {
        const auto current = state.getParameter (visualIds[visual])->getValue();
        setNormalised (visualIds[visual], juce::jlimit (0.05f, 0.95f, current + nudge (0.14f)));
    }

    // Hue goes round the colour wheel, so it wraps instead of stopping at the ends.
    const auto hueNow = state.getParameter (visualIds[hue])->getValue() + nudge (0.1f);
    setNormalised (visualIds[hue], hueNow - std::floor (hueNow));

    if (random.nextFloat() < 0.25f)
        randomiseChoice (palette);
}

// Which N-bar block the music is in; changes exactly on the bar line.
juce::int64 LumenProcessor::barCounter (int bars) const
{
    const auto beatsPerBlock = (double) (analyzer.getBeatsPerBar() * juce::jmax (1, bars));
    return (juce::int64) std::floor (analyzer.getBeats() / beatsPerBlock);
}

void LumenProcessor::setOverlayText (Overlays::TextStyle style)
{
    // Left-aligned on the left of the screen, right-aligned on the right, centred between.
    const auto column = (int) state.getRawParameterValue (Params::textPosition)->load() % 3;
    style.align = column - 1;
    overlays.setText (style);
}

void LumenProcessor::timerCallback()
{
    crossfader.update();

    // Missing files: every couple of seconds, see whether one is back (a drive plugged in, say).
    if (++missingCheckTicks >= 60)
    {
        missingCheckTicks = 0;
        for (int slot = 0; slot < numFileSlots; ++slot)
            retryMissing ((FileSlot) slot);
    }

    if (const auto& style = overlays.getTextStyle();
        style.align != (int) state.getRawParameterValue (Params::textPosition)->load() % 3 - 1)
        setOverlayText (style);

    // Text cues: Next Cue steps on each press (MIDI-learned, OSC), Advance every few bars.
    const auto nextCueHeld = state.getRawParameterValue (Params::textNextCue)->load() > 0.5f;
    if (nextCueHeld && ! textNextCueHeld)
        overlays.stepCue (1);
    textNextCueHeld = nextCueHeld;

    const auto advance = juce::jlimit (0, (int) std::size (Params::textAdvanceBars) - 1,
                                       (int) state.getRawParameterValue (Params::textAdvance)->load());
    if (advance > 0)
    {
        const auto index = barCounter (Params::textAdvanceBars[advance]);
        if (lastTextAdvanceIndex >= 0 && index != lastTextAdvanceIndex)
            overlays.stepCue (1);
        lastTextAdvanceIndex = index;
    }
    else
    {
        lastTextAdvanceIndex = -1;
    }

    // Video Speed: 0.5 = normal, 0 = about a third, 1 = about three times as fast
    media.setPlaybackRate (std::pow (2.0f, (getModulatedVisuals()[Params::videoSpeed] - 0.5f) * 3.0f));
    layerB.setPlaybackRate (std::pow (2.0f, (getModulatedVisuals()[Params::videoSpeed] - 0.5f) * 3.0f));

    // Auto Cycle: a new scene / palette / look every N bars.
    const auto mode = (int) state.getRawParameterValue (Params::cycleMode)->load();

    if (mode == Params::cycleOff)
    {
        lastCycleIndex = -1;
    }
    else
    {
        const auto lengthChoice = (int) state.getRawParameterValue (Params::cycleLength)->load();
        const auto onBigHits = lengthChoice >= (int) std::size (Params::cycleLengthBars);
        const auto lengthIndex = juce::jlimit (0, (int) std::size (Params::cycleLengthBars) - 1, lengthChoice);
        auto index = barCounter (Params::cycleLengthBars[lengthIndex]);

        // "Big hits": a hard cut on a strong bass hit, like MilkDrop's classic beat presets: a
        // fresh onset while the bass is near its recent peak, at most every couple of seconds.
        if (onBigHits)
        {
            const auto low = analyzer.getSource (Params::srcLow);
            const auto onset = analyzer.getSource (Params::srcOnset);
            bassPeak = juce::jmax (low, bassPeak * 0.985f);
            const auto now = juce::Time::getMillisecondCounterHiRes();
            const auto hit = onset > 0.7f && onset > lastOnsetLevel + 0.25f && low > 0.35f && low > bassPeak * 0.8f;
            lastOnsetLevel = onset;

            index = lastCycleIndex;
            if (hit && now - lastBigHitTime > 2000.0)
            {
                lastBigHitTime = now;
                index = lastCycleIndex + 1;
            }
            if (lastCycleIndex < 0)
                index = 0;
        }

        if (lastCycleIndex >= 0 && index != lastCycleIndex)
        {
            switch (mode)
            {
                case Params::cycleScenes:     randomiseChoice (Params::scene); break;
                case Params::cyclePalettes:   randomiseChoice (Params::palette); break;
                case Params::cycleBoth:       randomiseChoice (Params::scene); randomiseChoice (Params::palette); break;
                case Params::cycleEverything: randomiseLook(); break;
                default: break;
            }
        }

        lastCycleIndex = index;
    }

    // Clip Change: the next clip every N bars.
    const auto clipBars = Params::clipCycleBars[juce::jlimit (0, (int) std::size (Params::clipCycleBars) - 1,
                                                             (int) state.getRawParameterValue (Params::clipCycle)->load())];
    if (clipBars == 0 || clips.isEmpty())
    {
        lastClipCycleIndex = -1;
    }
    else
    {
        const auto index = barCounter (clipBars);
        if (lastClipCycleIndex >= 0 && index != lastClipCycleIndex)
            launchClipStep (1);   // on the bar line, so it goes straight away, with the transition
        lastClipCycleIndex = index;
    }
}

//==============================================================================
void LumenProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();

    tree.removeChild (tree.getChildWithName (MidiLearn::treeType), nullptr);
    tree.appendChild (midiLearn.toValueTree(), nullptr);
    tree.removeChild (tree.getChildWithName (Crossfader::treeType), nullptr);
    tree.appendChild (crossfader.toValueTree(), nullptr);
    tree.removeChild (tree.getChildWithName (Gamepad::treeType), nullptr);
    tree.appendChild (gamepad.toValueTree(), nullptr);
    tree.removeChild (tree.getChildWithName (Macros::treeType), nullptr);
    tree.appendChild (macros.toValueTree(), nullptr);
    tree.removeChild (tree.getChildWithName (CustomShaders::treeType), nullptr);
    tree.appendChild (shaders.toValueTree(), nullptr);
    // What each slot holds, or what the project had there if that couldn't be loaded.
    auto saveSlot = [&] (FileSlot slot, const char* pathName, const juce::String& path, const char* cameraName = nullptr, const juce::String& camera = {})
    {
        const auto waiting = getUnloaded (slot);
        tree.setProperty (pathName, waiting.isSet ? waiting.path : path, nullptr);
        if (cameraName != nullptr)
            tree.setProperty (cameraName, waiting.isSet ? waiting.camera : camera, nullptr);
    };
    auto mediaPath = [] (const MediaSource& source) { return source.hasMedia() && ! source.isCamera() ? source.getFile().getFullPathName() : juce::String(); };
    saveSlot (mediaSlot,  "mediaPath",  mediaPath (media),  "mediaCamera",  media.getCamera().id);
    saveSlot (layerBSlot, "layerBPath", mediaPath (layerB), "layerBCamera", layerB.getCamera().id);
    saveSlot (logoSlot,       "logoPath",     overlays.getLogoFile().getFullPathName());
    saveSlot (lightImageSlot, "cymImagePath", overlays.getLightImageFile().getFullPathName());
    tree.setProperty ("preset", presets.getCurrentName(), nullptr);
    tree.setProperty ("syphon", syphonEnabled.load(), nullptr);
    tree.setProperty ("clipIndex", currentClip, nullptr);

    tree.setProperty ("renderScale", renderScaleIndex.load(), nullptr);
    tree.setProperty ("frameRate", frameRateIndex.load(), nullptr);
    tree.setProperty ("sidebarWidth", sidebarWidth.load(), nullptr);
    tree.setProperty ("sidebarZoom", sidebarZoom.load(), nullptr);

    tree.setProperty ("mapLayout", getProjectionLayout().toString(), nullptr);
    tree.setProperty ("mapEnabled", mapEnabled.load(), nullptr);
    tree.setProperty ("previewPaused", previewPaused.load(), nullptr);

    const auto& textStyle = overlays.getTextStyle();
    tree.setProperty ("overlayText", textStyle.text, nullptr);
    tree.setProperty ("overlayCue", overlays.getCue(), nullptr);
    tree.setProperty ("overlayFont", textStyle.font, nullptr);
    tree.setProperty ("overlayBold", textStyle.bold, nullptr);
    tree.setProperty ("overlayShadow", textStyle.shadow, nullptr);
    tree.setProperty ("overlayColour", textStyle.colour.toDisplayString (false), nullptr);
    tree.setProperty ("cueOut", cues.isEnabled(), nullptr);
    tree.setProperty ("cueHost", cues.getHost(), nullptr);
    tree.setProperty ("cuePort", cues.getPort(), nullptr);

    const auto recording = recorder.getSettings();
    tree.setProperty ("recordSize", recording.size, nullptr);
    tree.setProperty ("recordCodec", recording.codec, nullptr);
    tree.setProperty ("recordAudio", recording.audio, nullptr);

    tree.removeChild (tree.getChildWithName ("Clips"), nullptr);
    juce::ValueTree clipTree ("Clips");
    for (int i = 0; i < clips.size(); ++i)
        clipTree.appendChild (juce::ValueTree ("Clip", { { "path", clips[i].getFullPathName() },
                                                         { "transition", clipTransitions[i] } }), nullptr);
    tree.appendChild (clipTree, nullptr);

    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void LumenProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    midiLearn.fromValueTree (tree.getChildWithName (MidiLearn::treeType));
    const auto decks = tree.getChildWithName (Crossfader::treeType).createCopy();
    tree.removeChild (tree.getChildWithName (Crossfader::treeType), nullptr);   // not parameters
    if (const auto controller = tree.getChildWithName (Gamepad::treeType); controller.isValid())
        gamepad.fromValueTree (controller);   // older projects keep the default mapping
    tree.removeChild (tree.getChildWithName (Gamepad::treeType), nullptr);
    macros.fromValueTree (tree.getChildWithName (Macros::treeType));   // none in older projects
    tree.removeChild (tree.getChildWithName (Macros::treeType), nullptr);
    const auto shaderTree = tree.getChildWithName (CustomShaders::treeType).createCopy();
    tree.removeChild (tree.getChildWithName (CustomShaders::treeType), nullptr);
    state.replaceState (tree);
    shaders.fromValueTree (shaderTree);   // after the settings: it keeps the project's A to D
    crossfader.fromValueTree (decks);   // after the settings, so the project's own values stand

    // Saved before routes had their own "both ways": take it from the LFOs, as it was then.
    auto saved = [&tree] (const juce::String& id) { return tree.getChildWithProperty ("id", id); };
    if (! saved (Params::slotBothWays (0)).isValid())
    {
        const auto bothWays = Params::legacyBothWays ([&saved] (const juce::String& id, float fallback)
        {
            const auto param = saved (id);
            return param.isValid() ? (float) param.getProperty ("value") : fallback;
        });

        for (int s = 0; s < Params::numModSlots; ++s)
            if (auto* param = state.getParameter (Params::slotBothWays (s)))
                param->setValueNotifyingHost (bothWays[(size_t) s] ? 1.0f : 0.0f);
    }

    syphonEnabled.store ((bool) tree.getProperty ("syphon", true));
    renderScaleIndex.store (juce::jlimit (0, renderScaleNames.size() - 1, (int) tree.getProperty ("renderScale", defaultRenderScale)));
    frameRateIndex.store (juce::jlimit (0, frameRateNames.size() - 1, (int) tree.getProperty ("frameRate", defaultFrameRate)));
    sidebarWidth.store (juce::jlimit (minSidebarWidth, 1600, (int) tree.getProperty ("sidebarWidth", defaultSidebarWidth)));
    sidebarZoom.store (juce::jlimit (80, 160, (int) tree.getProperty ("sidebarZoom", 100)));

    if (tree.hasProperty ("mapLayout"))
    {
        setProjectionLayout (ProjectionLayout::fromString (tree.getProperty ("mapLayout").toString()));
    }
    else
    {
        // Saved with a single shape: it becomes the first (and only) surface.
        ProjectionLayout layout;
        auto& map = layout.surfaces[0].shape;
        const auto corners = juce::StringArray::fromTokens (tree.getProperty ("mapCorners").toString(), " ", "");
        if (corners.size() == 8)
            for (int i = 0; i < 4; ++i)
                map.corners[(size_t) i] = { corners[i * 2].getFloatValue(), corners[i * 2 + 1].getFloatValue() };
        map.edgesFromString (tree.getProperty ("mapEdges").toString());
        map.curved = (bool) tree.getProperty ("mapCurved", true);
        setProjectionLayout (layout);
    }
    mapSurface.store (0);
    mapSelected.store (0);
    mapEnabled.store ((bool) tree.getProperty ("mapEnabled", false));
    mapEditing.store (false);
    previewPaused.store ((bool) tree.getProperty ("previewPaused", false));

    Overlays::TextStyle textStyle;
    textStyle.text   = tree.getProperty ("overlayText").toString();
    textStyle.font   = tree.getProperty ("overlayFont").toString();
    textStyle.bold   = (bool) tree.getProperty ("overlayBold", true);
    textStyle.shadow = (bool) tree.getProperty ("overlayShadow", true);
    textStyle.colour = juce::Colour::fromString ("ff" + tree.getProperty ("overlayColour", "ffffff").toString());
    const juce::File logoFile (tree.getProperty ("logoPath").toString());
    const juce::File cymImageFile (tree.getProperty ("cymImagePath").toString());
    const auto textCue = (int) tree.getProperty ("overlayCue", 0);

    cues.setTarget (tree.getProperty ("cueHost", "127.0.0.1").toString(), (int) tree.getProperty ("cuePort", CueSender::defaultPort));
    cues.setEnabled ((bool) tree.getProperty ("cueOut", false));

    VideoRecorder::Settings recording;
    recording.size  = juce::jlimit (0, VideoRecorder::sizeNames.size() - 1,  (int) tree.getProperty ("recordSize", recording.size));
    recording.codec = juce::jlimit (0, VideoRecorder::numCodecs - 1,         (int) tree.getProperty ("recordCodec", recording.codec));
    recording.audio = (bool) tree.getProperty ("recordAudio", recording.audio);
    recorder.setSettings (recording);

    const auto port = (int) tree.getProperty ("oscPort", defaultOscPort);
    if (port != osc.getPort() || ! osc.isConnected())
        setOscPort (port);

    // Reload the project's image/video if it's still there. Video playback must start on
    // the message thread, and some hosts restore state from another thread.
    const juce::File mediaFile (tree.getProperty ("mediaPath").toString());
    const auto mediaCamera = tree.getProperty ("mediaCamera").toString();
    const juce::File layerBFile (tree.getProperty ("layerBPath").toString());
    const auto layerBCamera = tree.getProperty ("layerBCamera").toString();
    const auto presetName = tree.getProperty ("preset").toString();
    const auto clipIndex = (int) tree.getProperty ("clipIndex", -1);

    // Until each one has loaded, saving again keeps what the project says.
    remember (mediaSlot,      mediaFile.getFullPathName(),    mediaCamera,  false);
    remember (layerBSlot,     layerBFile.getFullPathName(),   layerBCamera, false);
    remember (logoSlot,       logoFile.getFullPathName(),     {},           false);
    remember (lightImageSlot, cymImageFile.getFullPathName(), {},           false);

    juce::Array<juce::File> savedClips;
    juce::Array<int> savedTransitions;
    for (const auto& clip : tree.getChildWithName ("Clips"))
    {
        savedClips.add (juce::File (clip.getProperty ("path").toString()));
        savedTransitions.add (juce::jlimit (-1, Params::launchTransitionNames.size() - 1, (int) clip.getProperty ("transition", -1)));
    }

    auto restoreMedia = [weak = juce::WeakReference<LumenProcessor> (this), mediaFile, presetName, clipIndex, savedClips,
                         savedTransitions, textStyle, logoFile, cymImageFile, mediaCamera, layerBFile, layerBCamera, textCue]
    {
        if (weak == nullptr)
            return;

        weak->setOverlayText (textStyle);
        weak->overlays.setCue (textCue);
        juce::String logoError;
        if (! logoFile.existsAsFile() || ! weak->overlays.loadLogo (logoFile, logoError))
        {
            weak->overlays.clearLogo();
            weak->remember (logoSlot, logoFile.getFullPathName(), {}, true);
        }
        if (! cymImageFile.existsAsFile() || ! weak->overlays.loadLightImage (cymImageFile, logoError))
        {
            weak->overlays.clearLightImage();
            weak->remember (lightImageSlot, cymImageFile.getFullPathName(), {}, true);
        }

        weak->presets.restoreCurrent (presetName);
        weak->clips = savedClips;   // missing files stay listed, so a moved drive can come back
        weak->clipTransitions = savedTransitions;
        for (int k = 0; k < Launcher::numKinds; ++k)
            weak->launcher.cancel ((Launcher::Kind) k);
        weak->currentClip = juce::isPositiveAndBelow (clipIndex, savedClips.size()) ? clipIndex : -1;
        weak->preloadClips();

        juce::String cameraError;
        if (mediaCamera.isNotEmpty() || ! mediaFile.existsAsFile())
        {
            weak->clearMedia();
            weak->remember (mediaSlot, mediaFile.getFullPathName(), mediaCamera, true);
            if (mediaCamera.isNotEmpty())
                weak->useCamera (0, mediaCamera, cameraError);
        }
        else
        {
            weak->loadMedia (mediaFile, false);
        }

        if (layerBCamera.isNotEmpty() || ! layerBFile.existsAsFile())
        {
            weak->clearLayerB();
            weak->remember (layerBSlot, layerBFile.getFullPathName(), layerBCamera, true);
            if (layerBCamera.isNotEmpty())
                weak->useCamera (1, layerBCamera, cameraError);
        }
        else
        {
            weak->loadLayerB (layerBFile);
        }
    };

    if (juce::MessageManager::existsAndIsCurrentThread())
        restoreMedia();
    else
        juce::MessageManager::callAsync (restoreMedia);
}

//==============================================================================
// Files that couldn't be loaded (see Unloaded)

juce::uint32 LumenProcessor::slotChangeId (FileSlot slot) const
{
    switch (slot)
    {
        case mediaSlot:       return media.getLoadCount();
        case layerBSlot:      return layerB.getLoadCount();
        case logoSlot:        return overlays.get().logoId;
        case lightImageSlot:  return overlays.get().lightImageId;
        case numFileSlots:    break;
    }
    return 0;
}

void LumenProcessor::remember (FileSlot slot, const juce::String& path, const juce::String& camera, bool failed)
{
    const auto changeId = slotChangeId (slot);
    const juce::ScopedLock sl (unloadedLock);
    unloaded[(size_t) slot] = { true, path, camera, failed, changeId };
}

LumenProcessor::Unloaded LumenProcessor::getUnloaded (FileSlot slot) const
{
    const auto changeId = slotChangeId (slot);
    const juce::ScopedLock sl (unloadedLock);
    const auto& entry = unloaded[(size_t) slot];
    return entry.isSet && entry.changeId == changeId ? entry : Unloaded {};
}

juce::String LumenProcessor::getMissingName (FileSlot slot) const
{
    const auto entry = getUnloaded (slot);
    return entry.failed && entry.path.isNotEmpty() ? juce::File (entry.path).getFileName() : juce::String();
}

bool LumenProcessor::retryMissing (FileSlot slot)
{
    const auto entry = getUnloaded (slot);
    if (! entry.failed || entry.path.isEmpty())
        return false;

    const juce::File file (entry.path);
    if (! file.existsAsFile())
        return false;

    remember (slot, entry.path, entry.camera, false);   // one try: a file that won't load isn't tried for ever

    juce::String error;
    switch (slot)
    {
        case mediaSlot:       return loadMedia (file, false);
        case layerBSlot:      return loadLayerB (file);
        case logoSlot:        return overlays.loadLogo (file, error);
        case lightImageSlot:  return overlays.loadLightImage (file, error);
        case numFileSlots:    break;
    }
    return false;
}

juce::AudioProcessorEditor* LumenProcessor::createEditor()
{
    return new LumenEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LumenProcessor();
}
