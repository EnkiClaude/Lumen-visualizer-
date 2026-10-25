#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_osc/juce_osc.h>

// Receives OSC over UDP and sets parameters.
//
//   /lumen/<paramID>      <float 0..1>      normalised value
//   /lumen/<paramID>/raw  <float>           value in the parameter's own units (e.g. dB, BPM)
//
// Ints are accepted too. Works in the plugin and the standalone app.
//
// Other addresses under /lumen/media/, /lumen/clip/, /lumen/preset/ and /lumen/record/ are passed to
// onCommand (see LumenProcessor::handleOscCommand).
class OscController : private juce::OSCReceiver,
                      private juce::OSCReceiver::Listener<juce::OSCReceiver::MessageLoopCallback>
{
public:
    explicit OscController (juce::AudioProcessorValueTreeState&);
    ~OscController() override;

    bool connectToPort (int port);
    void disconnectPort();

    int getPort() const noexcept         { return port; }
    bool isConnected() const noexcept    { return connected; }
    juce::String getLastMessage() const  { return lastMessage; }
    int getMessageCount() const noexcept { return messageCount; }

    static inline const juce::String addressPrefix { "/lumen/" };

    // Called with e.g. "clip/next" for /lumen/clip/next.
    std::function<void (const juce::String& command, const juce::OSCMessage&)> onCommand;

private:
    void oscMessageReceived (const juce::OSCMessage&) override;

    juce::AudioProcessorValueTreeState& state;
    int port = 0;
    bool connected = false;
    juce::String lastMessage;
    int messageCount = 0;
};
