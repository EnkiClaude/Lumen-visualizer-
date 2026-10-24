#include "MidiLearn.h"

MidiLearn::MidiLearn (juce::AudioProcessor& processor)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            params.push_back (ranged);

    for (auto& m : map)
        m.store (-1);
}

int MidiLearn::indexOf (const juce::String& paramID) const
{
    for (size_t i = 0; i < params.size(); ++i)
        if (params[i]->getParameterID() == paramID)
            return (int) i;

    return -1;
}

juce::String MidiLearn::describeKey (int key)
{
    return "Ch" + juce::String (key / 128 + 1) + " CC" + juce::String (key % 128);
}

void MidiLearn::startLearning (const juce::String& paramID)
{
    learnTarget.store (indexOf (paramID));
    ++changeCount;
}

void MidiLearn::cancelLearning()
{
    learnTarget.store (-1);
    ++changeCount;
}

juce::String MidiLearn::getLearningTarget() const
{
    const auto index = learnTarget.load();
    return index >= 0 ? params[(size_t) index]->getParameterID() : juce::String();
}

void MidiLearn::clearMapping (const juce::String& paramID)
{
    const auto index = indexOf (paramID);

    for (auto& m : map)
        if (m.load() == index)
            m.store (-1);

    ++changeCount;
}

void MidiLearn::clearAll()
{
    for (auto& m : map)
        m.store (-1);

    ++changeCount;
}

juce::String MidiLearn::getMappingFor (const juce::String& paramID) const
{
    const auto index = indexOf (paramID);

    for (int key = 0; key < numKeys; ++key)
        if (index >= 0 && map[(size_t) key].load() == index)
            return describeKey (key);

    return {};
}

juce::StringArray MidiLearn::describeMappings() const
{
    juce::StringArray lines;

    for (int key = 0; key < numKeys; ++key)
        if (const auto index = map[(size_t) key].load(); index >= 0)
            lines.add (describeKey (key) + "  ->  " + params[(size_t) index]->getName (64));

    return lines;
}

juce::ValueTree MidiLearn::toValueTree() const
{
    juce::ValueTree tree (treeType);

    for (int key = 0; key < numKeys; ++key)
    {
        if (const auto index = map[(size_t) key].load(); index >= 0)
        {
            juce::ValueTree entry ("Map");
            entry.setProperty ("channel", key / 128 + 1, nullptr);
            entry.setProperty ("cc", key % 128, nullptr);
            entry.setProperty ("param", params[(size_t) index]->getParameterID(), nullptr);
            tree.appendChild (entry, nullptr);
        }
    }

    return tree;
}

void MidiLearn::fromValueTree (const juce::ValueTree& tree)
{
    for (auto& m : map)
        m.store (-1);

    for (const auto& entry : tree)
    {
        const auto channel = (int) entry.getProperty ("channel", 0) - 1;
        const auto cc      = (int) entry.getProperty ("cc", -1);
        const auto index   = indexOf (entry.getProperty ("param").toString());

        if (juce::isPositiveAndBelow (channel, 16) && juce::isPositiveAndBelow (cc, 128) && index >= 0)
            map[(size_t) (channel * 128 + cc)].store (index);
    }

    ++changeCount;
}

void MidiLearn::processMidi (const juce::MidiBuffer& midi)
{
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();

        if (! message.isController())
            continue;

        const auto key = (message.getChannel() - 1) * 128 + message.getControllerNumber();

        if (const auto target = learnTarget.exchange (-1); target >= 0)
        {
            // One CC per parameter: drop any previous binding for this target.
            for (auto& m : map)
                if (m.load() == target)
                    m.store (-1);

            map[(size_t) key].store (target);
            ++changeCount;
        }

        if (const auto index = map[(size_t) key].load(); index >= 0)
            params[(size_t) index]->setValueNotifyingHost ((float) message.getControllerValue() / 127.0f);
    }
}
