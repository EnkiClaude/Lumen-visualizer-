#include "OscController.h"

OscController::OscController (juce::AudioProcessorValueTreeState& s) : state (s)
{
    addListener (this);
}

OscController::~OscController()
{
    removeListener (this);
    disconnect();
}

bool OscController::connectToPort (int newPort)
{
    disconnect();
    port = newPort;
    connected = juce::isPositiveAndBelow (newPort, 65536) && connect (newPort);
    return connected;
}

void OscController::disconnectPort()
{
    disconnect();
    connected = false;
}

void OscController::oscMessageReceived (const juce::OSCMessage& message)
{
    auto address = message.getAddressPattern().toString();

    if (address == addressPrefix + "media/clear")
    {
        if (onClearMedia != nullptr) onClearMedia();
        lastMessage = address;
        ++messageCount;
        return;
    }

    if (address == addressPrefix + "media/load" && ! message.isEmpty() && message[0].isString())
    {
        if (onLoadMedia != nullptr) onLoadMedia (message[0].getString());
        lastMessage = address + " " + message[0].getString();
        ++messageCount;
        return;
    }

    if (! address.startsWith (addressPrefix) || message.isEmpty())
        return;

    auto id = address.fromFirstOccurrenceOf (addressPrefix, false, false);
    const auto raw = id.endsWith ("/raw");
    if (raw)
        id = id.dropLastCharacters (4);

    auto* param = state.getParameter (id);
    if (param == nullptr)
        return;

    const auto& arg = message[0];
    float value;

    if      (arg.isFloat32()) value = arg.getFloat32();
    else if (arg.isInt32())   value = (float) arg.getInt32();
    else return;

    const auto normalised = juce::jlimit (0.0f, 1.0f, raw ? param->convertTo0to1 (value) : value);

    param->beginChangeGesture();
    param->setValueNotifyingHost (normalised);
    param->endChangeGesture();

    lastMessage = address + " " + juce::String (value, 3);
    ++messageCount;
}
