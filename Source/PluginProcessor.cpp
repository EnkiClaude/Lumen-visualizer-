#include "PluginProcessor.h"
#include "PluginEditor.h"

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
      midiLearn (*this),
      osc (state)
{
    for (int i = 0; i < Params::numVisuals; ++i)
        visualValues[(size_t) i] = state.getRawParameterValue (Params::visualIds[i]);

    for (int s = 0; s < Params::numModSlots; ++s)
    {
        slotSources[(size_t) s]      = state.getRawParameterValue (Params::slotSource (s));
        slotDestinations[(size_t) s] = state.getRawParameterValue (Params::slotDestination (s));
        slotAmounts[(size_t) s]      = state.getRawParameterValue (Params::slotAmount (s));
    }

    analyseBusParam = state.getRawParameterValue (Params::analyseBus);

    for (int l = 0; l < Params::numEffectLayers; ++l)
    {
        layerTypes[(size_t) l]   = state.getRawParameterValue (Params::layerType (l));
        layerAmounts[(size_t) l] = state.getRawParameterValue (Params::layerAmount (l));
        layerSources[(size_t) l] = state.getRawParameterValue (Params::layerSource (l));
        layerDepths[(size_t) l]  = state.getRawParameterValue (Params::layerDepth (l));
    }

    setOscPort (defaultOscPort);
    osc.onLoadMedia  = [this] (const juce::String& path) { loadMedia (juce::File (path)); };
    osc.onClearMedia = [this] { clearMedia(); };
    startTimerHz (20);
}

LumenProcessor::~LumenProcessor()
{
    stopTimer();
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
}

void LumenProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    midiLearn.processMidi (midi);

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
    const auto useSidechain = analyseBusParam->load() > 0.5f
                           && getBusCount (true) > 1
                           && getBus (true, 1)->isEnabled();

    analyzer.pushSamples (useSidechain ? getBusBuffer (buffer, true, 1)
                                       : getBusBuffer (buffer, true, 0));

    // The plugin is a pass-through, so the main bus is left untouched. In the standalone
    // app there's nothing to pass through to, and playing the mic back would feed back.
    if (wrapperType == wrapperType_Standalone)
        buffer.clear();
    else
        for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
            buffer.clear (ch, 0, buffer.getNumSamples());
}

std::array<float, Params::numVisuals> LumenProcessor::getModulatedVisuals() const
{
    std::array<float, Params::numVisuals> values {};

    for (size_t i = 0; i < values.size(); ++i)
        values[i] = visualValues[i]->load();

    for (size_t s = 0; s < (size_t) Params::numModSlots; ++s)
    {
        const auto source      = (int) slotSources[s]->load();
        const auto destination = (int) slotDestinations[s]->load() - 1;   // 0 is "None"

        if (source == Params::srcNone || ! juce::isPositiveAndBelow (destination, Params::numVisuals))
            continue;

        values[(size_t) destination] += slotAmounts[s]->load() * analyzer.getSource (source);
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
        const auto reaction = layerDepths[l]->load() * analyzer.getSource ((int) layerSources[l]->load());
        layers[l].type   = (int) layerTypes[l]->load();
        layers[l].amount = juce::jlimit (0.0f, 1.0f, layerAmounts[l]->load() + reaction);
    }

    return layers;
}

bool LumenProcessor::loadMedia (const juce::File& file, bool switchMediaModeOn)
{
    const auto generation = ++mediaLoadGeneration;

    auto switchModeOn = [this, switchMediaModeOn]
    {
        if (switchMediaModeOn && (int) state.getRawParameterValue (Params::mediaMode)->load() == Params::mediaOff)
            setChoice (Params::mediaMode, Params::mediaOnly);
    };

    if (ModelLoader::isModelFile (file))
    {
        // Big models can take a while to parse, so do it off the message thread.
        media.setLoading (file.getFileName());

        juce::Thread::launch ([weak = juce::WeakReference<LumenProcessor> (this), file, generation, switchModeOn]
        {
            juce::String error;
            auto mesh = ModelLoader::load (file, error);

            juce::MessageManager::callAsync ([weak, file, generation, switchModeOn, mesh, error]
            {
                if (weak == nullptr || weak->mediaLoadGeneration != generation)
                    return;

                if (mesh == nullptr)
                {
                    weak->media.setLoadError (file.getFileName() + ": " + error);   // the previous media stays up
                    return;
                }

                weak->media.setModel (mesh, file);
                switchModeOn();
            });
        });

        return true;
    }

    juce::String error;
    if (! media.load (file, error))
        return false;

    switchModeOn();
    return true;
}

void LumenProcessor::clearMedia()
{
    ++mediaLoadGeneration;   // drop any model still loading
    media.clear();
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

void LumenProcessor::timerCallback()
{
    // Video Speed: 0.5 = normal, 0 = about a third, 1 = about three times as fast
    media.setPlaybackRate (std::pow (2.0f, (getModulatedVisuals()[Params::videoSpeed] - 0.5f) * 3.0f));

    const auto mode = (int) state.getRawParameterValue (Params::cycleMode)->load();

    if (mode == Params::cycleOff)
    {
        lastCycleIndex = -1;
        return;
    }

    const auto lengthIndex = juce::jlimit (0, (int) std::size (Params::cycleLengthBars) - 1,
                                           (int) state.getRawParameterValue (Params::cycleLength)->load());
    const auto beatsPerCycle = (double) (analyzer.getBeatsPerBar() * Params::cycleLengthBars[lengthIndex]);
    const auto index = (juce::int64) std::floor (analyzer.getBeats() / beatsPerCycle);

    if (lastCycleIndex < 0 || index == lastCycleIndex)
    {
        lastCycleIndex = index;
        return;
    }

    lastCycleIndex = index;

    switch (mode)
    {
        case Params::cycleScenes:     randomiseChoice (Params::scene); break;
        case Params::cyclePalettes:   randomiseChoice (Params::palette); break;
        case Params::cycleBoth:       randomiseChoice (Params::scene); randomiseChoice (Params::palette); break;
        case Params::cycleEverything: randomiseLook(); break;
        default: break;
    }
}

//==============================================================================
void LumenProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();

    tree.removeChild (tree.getChildWithName (MidiLearn::treeType), nullptr);
    tree.appendChild (midiLearn.toValueTree(), nullptr);
    tree.setProperty ("mediaPath", media.hasMedia() ? media.getFile().getFullPathName() : juce::String(), nullptr);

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
    state.replaceState (tree);

    const auto port = (int) tree.getProperty ("oscPort", defaultOscPort);
    if (port != osc.getPort() || ! osc.isConnected())
        setOscPort (port);

    // Reload the project's image/video if it's still there. Video playback must start on
    // the message thread, and some hosts restore state from another thread.
    const juce::File mediaFile (tree.getProperty ("mediaPath").toString());
    auto restoreMedia = [weak = juce::WeakReference<LumenProcessor> (this), mediaFile]
    {
        if (weak == nullptr)
            return;

        if (mediaFile.existsAsFile())
            weak->loadMedia (mediaFile, false);
        else
            weak->media.clear();
    };

    if (juce::MessageManager::existsAndIsCurrentThread())
        restoreMedia();
    else
        juce::MessageManager::callAsync (restoreMedia);
}

juce::AudioProcessorEditor* LumenProcessor::createEditor()
{
    return new LumenEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LumenProcessor();
}
