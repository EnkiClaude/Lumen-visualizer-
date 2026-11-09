#pragma once

#include <juce_osc/juce_osc.h>
#include "AudioAnalyzer.h"

// Sends Lumen's audio cues out over OSC, 60 times a second, so other apps (Resolume,
// TouchDesigner, VDMX, Max...) can react to the same analysis:
//
//   /lumen/cue/level, /low, /mid, /high, /onset, /brightness, /beat, /bar   float 0..1
//   /lumen/cues                     all eight floats in one message, in that order
//   /lumen/trigger/onset            int 1, on each detected hit
//   /lumen/trigger/beat             int, beat number in the bar (1..4 in 4/4)
//   /lumen/trigger/bar              int, bar count since the transport started
//
// Runs on its own thread; the settings can be changed from the message thread.
class CueSender : private juce::Thread
{
public:
    explicit CueSender (const AudioAnalyzer&);
    ~CueSender() override;

    // Message thread.
    void setEnabled (bool);
    void setTarget (const juce::String& host, int port);

    bool isEnabled() const noexcept          { return enabled.load(); }
    juce::String getHost() const;
    int getPort() const noexcept             { return port.load(); }
    bool isConnected() const noexcept        { return connected.load(); }   // socket ready (UDP: no delivery check)
    juce::int64 getMessagesSent() const noexcept { return messagesSent.load(); }

    static constexpr int defaultPort = 9001;
    static inline const char* const cueNames[] { "level", "low", "mid", "high", "onset", "brightness", "beat", "bar" };
    static inline const char* const drumNames[] { "kick", "snare", "hat" };

private:
    void run() override;
    void reconnect();

    const AudioAnalyzer& analyzer;
    juce::OSCSender sender;

    mutable juce::CriticalSection lock;   // guards host, sender (re)connection
    juce::String host { "127.0.0.1" };
    std::atomic<int> port { defaultPort };
    std::atomic<bool> enabled { false }, connected { false }, needsReconnect { true };
    std::atomic<juce::int64> messagesSent { 0 };

    // Sender-thread state for the triggers
    float lastOnset = 0.0f;
    juce::int64 lastBeat = -1, lastBar = -1;
    std::array<double, 3> lastDrumHits { -1.0e9, -1.0e9, -1.0e9 };

    JUCE_DECLARE_NON_COPYABLE (CueSender)
};
