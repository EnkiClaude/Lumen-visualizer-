#include "Crossfader.h"

Crossfader::Crossfader (juce::AudioProcessorValueTreeState& s, PresetManager& p, const AudioAnalyzer& a)
    : state (s), presets (p), analyzer (a), fader (s.getParameter (Params::crossfade))
{
}

void Crossfader::setDeckPreset (int deck, const juce::String& presetName)
{
    if (! juce::isPositiveAndBelow (deck, 2))
        return;

    auto& d = decks[(size_t) deck];

    if (auto values = presets.valuesFor (presetName))
    {
        d = { presetName, std::move (*values), true };
    }
    else
    {
        d = {};   // "none", or a preset that's gone
    }

    rebuild();
}

void Crossfader::grabDeck (int deck)
{
    if (! juce::isPositiveAndBelow (deck, 2))
        return;

    decks[(size_t) deck] = { grabbedName, presets.capture(), true };
    rebuild();
}

void Crossfader::go (int deck)
{
    if (fader == nullptr || ! juce::isPositiveAndBelow (deck, 2))
        return;

    const auto index = juce::jlimit (0, (int) std::size (Params::crossfadeTimeBeats) - 1,
                                     (int) state.getRawParameterValue (Params::crossfadeTime)->load());
    auto beats = Params::crossfadeTimeBeats[index];
    if (beats < 0.0)
        beats *= -(double) analyzer.getBeatsPerBar();   // bars

    glideFrom = fader->convertFrom0to1 (fader->getValue());
    glideTo = (float) deck;
    glideLength = beats * 60000.0 / juce::jmax (20.0, analyzer.getBpm());
    glideStart = juce::Time::getMillisecondCounterHiRes();
    glideLastSet = glideFrom;
    gliding = glideLength > 1.0 && std::abs (glideTo - glideFrom) > 0.001f;

    if (! gliding)
        setFader (glideTo);
}

void Crossfader::setFader (float position)
{
    if (fader != nullptr)
        fader->setValueNotifyingHost (fader->convertTo0to1 (position));
}

void Crossfader::rebuild()
{
    blends.clear();
    appliedPosition = -1.0f;   // apply on the next update

    if (! decks[0].loaded || ! decks[1].loaded)
        return;

    auto valueIn = [] (const Deck& deck, juce::RangedAudioParameter& param)
    {
        const auto it = deck.values.find (param.getParameterID());
        return it != deck.values.end() ? it->second : param.convertFrom0to1 (param.getDefaultValue());   // as a preset loads
    };

    for (auto* p : state.processor.getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (param == nullptr || ! PresetManager::isLookParameter (param->getParameterID()))
            continue;

        const auto a = valueIn (decks[0], *param), b = valueIn (decks[1], *param);
        if (std::abs (a - b) > 1.0e-5f)
            blends.push_back ({ param, a, b, dynamic_cast<juce::AudioParameterFloat*> (param) != nullptr });
    }
}

void Crossfader::update()
{
    if (fader == nullptr)
        return;

    auto position = fader->convertFrom0to1 (fader->getValue());

    if (gliding)
    {
        if (std::abs (position - glideLastSet) > 0.01f)
        {
            gliding = false;   // moved by hand (or MIDI): that wins
        }
        else
        {
            const auto t = (float) juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - glideStart) / glideLength);
            const auto eased = t * t * (3.0f - 2.0f * t);
            position = glideLastSet = glideFrom + (glideTo - glideFrom) * eased;
            setFader (position);
            gliding = t < 1.0f;
        }
    }

    if (blends.empty() || std::abs (position - appliedPosition) < 1.0e-4f)
        return;

    appliedPosition = position;

    for (const auto& blend : blends)
    {
        const auto value = blend.continuous ? blend.a + (blend.b - blend.a) * position
                                            : (position < 0.5f ? blend.a : blend.b);
        const auto normalised = blend.param->convertTo0to1 (value);

        if (std::abs (blend.param->getValue() - normalised) > 1.0e-4f)
            blend.param->setValueNotifyingHost (normalised);
    }
}

juce::String Crossfader::getDeckName (int deck) const
{
    return juce::isPositiveAndBelow (deck, 2) && decks[(size_t) deck].loaded ? decks[(size_t) deck].name : juce::String();
}

juce::ValueTree Crossfader::toValueTree() const
{
    juce::ValueTree tree (treeType);

    for (size_t i = 0; i < decks.size(); ++i)
    {
        if (! decks[i].loaded)
            continue;

        juce::ValueTree deck ("Deck");
        deck.setProperty ("index", (int) i, nullptr);
        deck.setProperty ("name", decks[i].name, nullptr);

        for (const auto& [id, value] : decks[i].values)
        {
            juce::ValueTree param ("Param");
            param.setProperty ("id", id, nullptr);
            param.setProperty ("value", value, nullptr);
            deck.appendChild (param, nullptr);
        }

        tree.appendChild (deck, nullptr);
    }

    return tree;
}

void Crossfader::fromValueTree (const juce::ValueTree& tree)
{
    decks = {};

    for (const auto& deck : tree)
    {
        const auto index = (int) deck.getProperty ("index", -1);
        if (! juce::isPositiveAndBelow (index, 2))
            continue;

        auto& d = decks[(size_t) index];
        d.name = deck.getProperty ("name").toString();
        d.loaded = true;

        for (const auto& param : deck)
            d.values[param.getProperty ("id").toString()] = (float) param.getProperty ("value");
    }

    rebuild();
    appliedPosition = fader != nullptr ? fader->convertFrom0to1 (fader->getValue()) : 0.0f;   // the project's own values stand
}
