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

    setOscPort (defaultOscPort);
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

void LumenProcessor::setOscPort (int port)
{
    osc.connectToPort (port);
    state.state.setProperty ("oscPort", port, nullptr);
}

//==============================================================================
void LumenProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();

    tree.removeChild (tree.getChildWithName (MidiLearn::treeType), nullptr);
    tree.appendChild (midiLearn.toValueTree(), nullptr);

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
}

juce::AudioProcessorEditor* LumenProcessor::createEditor()
{
    return new LumenEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LumenProcessor();
}
