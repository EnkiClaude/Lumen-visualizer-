#include "CueSender.h"

CueSender::CueSender (const AudioAnalyzer& a)
    : juce::Thread ("Lumen OSC cues"), analyzer (a)
{
}

CueSender::~CueSender()
{
    stopThread (1000);
}

void CueSender::setEnabled (bool shouldSend)
{
    enabled.store (shouldSend);

    if (shouldSend && ! isThreadRunning())
    {
        needsReconnect.store (true);
        startThread();
    }
    else if (! shouldSend && isThreadRunning())
    {
        stopThread (1000);
        sender.disconnect();
        connected.store (false);
    }
}

void CueSender::setTarget (const juce::String& newHost, int newPort)
{
    {
        const juce::ScopedLock sl (lock);
        host = newHost.trim().isEmpty() ? juce::String ("127.0.0.1") : newHost.trim();
    }

    port.store (juce::jlimit (1, 65535, newPort));
    needsReconnect.store (true);
}

juce::String CueSender::getHost() const
{
    const juce::ScopedLock sl (lock);
    return host;
}

// Sender thread only, so the socket is never used from two threads at once.
void CueSender::reconnect()
{
    needsReconnect.store (false);
    sender.disconnect();
    connected.store (sender.connect (getHost(), port.load()));
}

void CueSender::run()
{
    constexpr int intervalMs = 16;   // about 60 messages a second per cue

    while (! threadShouldExit())
    {
        const auto start = juce::Time::getMillisecondCounterHiRes();

        if (needsReconnect.load())
            reconnect();

        if (connected.load())
        {
            int sent = 0;
            auto send = [this, &sent] (const juce::OSCMessage& message)
            {
                if (sender.send (message))
                    ++sent;
            };

            // Continuous cues, one address each, then all of them together.
            juce::OSCMessage all ("/lumen/cues");
            for (int i = 0; i < (int) std::size (cueNames); ++i)
            {
                const auto value = analyzer.getSource (Params::srcLevel + i);
                send (juce::OSCMessage (juce::String ("/lumen/cue/") + cueNames[i], value));
                all.addFloat32 (value);
            }
            send (all);

            // Onset: the cue jumps up on each hit, then decays.
            const auto onset = analyzer.getSource (Params::srcOnset);
            if (onset > 0.5f && onset > lastOnset + 0.25f)
                send (juce::OSCMessage ("/lumen/trigger/onset", 1));
            lastOnset = onset;

            // Kick, snare and hat, each as it's detected.
            for (int d = 0; d < AudioAnalyzer::numDrums; ++d)
            {
                const auto hit = analyzer.getLastDrumTime (d);
                if (std::abs (hit - lastDrumHits[(size_t) d]) > 0.5)   // a new hit (times are in ms)
                    send (juce::OSCMessage (juce::String ("/lumen/trigger/") + drumNames[d], 1));
                lastDrumHits[(size_t) d] = hit;
            }

            // Beat and bar, from the host transport or the free-running clock.
            const auto beats = analyzer.getBeats();
            const auto perBar = juce::jmax (1, analyzer.getBeatsPerBar());
            const auto beat = (juce::int64) std::floor (beats);
            const auto bar = (juce::int64) std::floor (beats / perBar);

            if (beat != lastBeat && lastBeat >= 0)
                send (juce::OSCMessage ("/lumen/trigger/beat", (int) (((beat % perBar) + perBar) % perBar) + 1));
            if (bar != lastBar && lastBar >= 0)
                send (juce::OSCMessage ("/lumen/trigger/bar", (int) bar + 1));
            lastBeat = beat;
            lastBar = bar;

            messagesSent.fetch_add (sent);
        }

        const auto elapsed = juce::Time::getMillisecondCounterHiRes() - start;
        wait (juce::jmax (1, intervalMs - (int) elapsed));
    }
}
