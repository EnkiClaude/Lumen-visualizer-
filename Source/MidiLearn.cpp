#include "MidiLearn.h"

MidiLearn::MidiLearn (juce::AudioProcessor& processor)
{
    for (auto* p : processor.getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            params.push_back (ranged);
            isSwitch.push_back (dynamic_cast<juce::AudioParameterBool*> (ranged) != nullptr);
            isToggle.push_back (ranged->getParameterID() == "blackout");
        }
    }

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
    if (key >= noteKeys)
    {
        key -= noteKeys;
        return "Ch" + juce::String (key / 128 + 1) + " " + juce::MidiMessage::getMidiNoteName (key % 128, true, true, 3);
    }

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
            const auto isNote = key >= noteKeys;
            const auto k = isNote ? key - noteKeys : key;
            entry.setProperty ("channel", k / 128 + 1, nullptr);
            entry.setProperty (isNote ? "note" : "cc", k % 128, nullptr);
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
        const auto isNote  = entry.hasProperty ("note");
        const auto number  = (int) entry.getProperty (isNote ? "note" : "cc", -1);
        const auto index   = indexOf (entry.getProperty ("param").toString());

        if (juce::isPositiveAndBelow (channel, 16) && juce::isPositiveAndBelow (number, 128) && index >= 0)
            map[(size_t) ((isNote ? noteKeys : 0) + channel * 128 + number)].store (index);
    }

    ++changeCount;
}

void MidiLearn::processMidi (const juce::MidiBuffer& midi)
{
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();

        if (message.isController())
        {
            const auto value = (float) message.getControllerValue() / 127.0f;
            handle ((message.getChannel() - 1) * 128 + message.getControllerNumber(), value, value >= 0.5f, value < 0.5f);
        }
        else if (message.isNoteOn() || message.isNoteOff())   // note-on at velocity 0 counts as off
        {
            const auto on = message.isNoteOn();
            handle (noteKeys + (message.getChannel() - 1) * 128 + message.getNoteNumber(),
                    on ? message.getFloatVelocity() : 0.0f, on, ! on);
        }
    }
}

void MidiLearn::handle (int key, float value, bool pressed, bool released)
{
    if (const auto target = learnTarget.exchange (-1); target >= 0)
    {
        // One control per parameter: drop any previous binding for this target.
        for (auto& m : map)
            if (m.load() == target)
                m.store (-1);

        map[(size_t) key].store (target);
        ++changeCount;
    }

    const auto index = map[(size_t) key].load();
    if (index < 0)
        return;

    auto* param = params[(size_t) index];
    const auto wasHeld = held[(size_t) key];
    held[(size_t) key] = pressed && ! released;

    if (isToggle[(size_t) index])
    {
        if (pressed && ! wasHeld)   // flip once per press
            param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
    }
    else if (isSwitch[(size_t) index])
    {
        param->setValueNotifyingHost (pressed ? 1.0f : 0.0f);   // on while held
    }
    else if (pressed || key < noteKeys)   // a note's release leaves a setting where it is
    {
        param->setValueNotifyingHost (value);
    }
}
