#include "Launcher.h"

namespace
{
    constexpr double graceBeats = 0.15;     // pressed this soon after a boundary: go now
    constexpr double leadMs = 22.0;         // start a transition this early, so the change itself lands on the beat
    constexpr double ackTimeoutMs = 90.0;   // a view that doesn't answer in time is skipped
    constexpr double drawingMs = 250.0;     // a view that drew this recently counts as drawing
}

Launcher::Launcher (juce::AudioProcessorValueTreeState& s, const AudioAnalyzer& a)
    : state (s), analyzer (a)
{
}

Launcher::~Launcher()
{
    stopTimer();
}

double Launcher::dueBeat (double beatsNow, double quantize)
{
    if (quantize <= 0.0)
        return beatsNow;

    const auto boundary = std::floor (beatsNow / quantize) * quantize;
    if (beatsNow - boundary < juce::jmin (graceBeats, quantize * 0.25))
        return beatsNow;   // just late: as if on time

    return boundary + quantize;
}

double Launcher::quantizeBeats() const
{
    if (analyzer.isHostStopped())
        return 0.0;   // nothing to wait for with Live stopped: go now
    const auto index = juce::jlimit (0, (int) std::size (Params::launchQuantizeBeats) - 1,
                                     (int) state.getRawParameterValue (Params::launchQuantize)->load());
    const auto beats = Params::launchQuantizeBeats[index];
    return beats < 0.0 ? -beats * juce::jmax (1, analyzer.getBeatsPerBar()) : beats;
}

float Launcher::transitionSeconds() const
{
    const auto index = juce::jlimit (0, (int) std::size (Params::launchLengthBeats) - 1,
                                     (int) state.getRawParameterValue (Params::launchLength)->load());
    auto beats = Params::launchLengthBeats[index];
    if (beats < 0.0)
        beats = -beats * juce::jmax (1, analyzer.getBeatsPerBar());

    const auto bpm = juce::jlimit (30.0, 300.0, analyzer.getBpm() > 0.0 ? analyzer.getBpm() : 120.0);
    return (float) juce::jlimit (0.05, 30.0, beats * 60.0 / bpm);
}

int Launcher::resolveStyle (int style)
{
    if (style < 0)
        style = (int) state.getRawParameterValue (Params::launchTransition)->load();

    if (style == Params::launchRandom)
        style = 1 + random.nextInt (Params::launchRandom - 1);   // any but Cut and Random

    return juce::jlimit (0, Params::launchRandom - 1, style);
}

void Launcher::launch (Kind kind, std::function<void()> action, juce::var target, int style)
{
    auto& p = pending[(size_t) kind];
    if (p.started)
        run (kind);   // the one before is about to go: let it, then queue this one

    p.action = std::move (action);
    p.target = std::move (target);
    p.style = kind == crossfade ? 0 : resolveStyle (style);
    p.started = false;
    p.due = dueBeat (analyzer.getBeatsNow(), quantizeBeats());

    timerCallback();   // right away if it's due now
    if (p.action != nullptr && ! isTimerRunning())
        startTimer (4);
}

void Launcher::cancel (Kind kind)
{
    pending[(size_t) kind] = {};
}

double Launcher::getBeatsToGo() const
{
    auto soonest = -1.0;
    const auto now = analyzer.getBeatsNow();
    for (auto& p : pending)
        if (p.action != nullptr)
            soonest = soonest < 0.0 ? p.due - now : juce::jmin (soonest, p.due - now);

    return juce::jmax (0.0, soonest);
}

bool Launcher::anyViewDrawing() const
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    for (auto& time : lastRendered)
        if (now - time.load() < drawingMs)
            return true;
    return false;
}

bool Launcher::allViewsAcknowledged (int id) const
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    for (size_t v = 0; v < (size_t) numViews; ++v)
        if (now - lastRendered[v].load() < drawingMs && acks[v].load() < id)
            return false;
    return true;
}

Launcher::Transition Launcher::getTransition() const
{
    const juce::SpinLock::ScopedLockType lock (transitionLock);
    return transition;
}

void Launcher::start (Kind kind)
{
    auto& p = pending[(size_t) kind];

    if (p.style == 0 || ! anyViewDrawing())
    {
        run (kind);
        return;
    }

    // Launches starting together share one transition (a preset and a clip on the same bar).
    for (auto& other : pending)
    {
        if (&other != &p && other.action != nullptr && other.started)
        {
            p.started = true;
            p.transitionId = other.transitionId;
            p.deadline = other.deadline;
            return;
        }
    }

    {
        const juce::SpinLock::ScopedLockType lock (transitionLock);
        transition.id = ++nextTransitionId;
        transition.style = p.style;
        transition.seconds = transitionSeconds();
        transition.seedX = random.nextFloat();
        transition.seedY = random.nextFloat();
    }

    p.started = true;
    p.transitionId = nextTransitionId;
    p.deadline = juce::Time::getMillisecondCounterHiRes() + ackTimeoutMs;
}

void Launcher::run (Kind kind)
{
    auto action = std::move (pending[(size_t) kind].action);
    pending[(size_t) kind] = {};
    if (action != nullptr)
        action();
}

void Launcher::timerCallback()
{
    const auto beats = analyzer.getBeatsNow();
    const auto bpm = juce::jmax (1.0, analyzer.getBpm());
    const auto now = juce::Time::getMillisecondCounterHiRes();
    auto waiting = false;

    for (int k = 0; k < numKinds; ++k)
    {
        auto& p = pending[(size_t) k];
        if (p.action == nullptr)
            continue;

        if (! p.started)
        {
            const auto lead = p.style != 0 ? leadMs * 0.001 * bpm / 60.0 : 0.0;
            if (beats >= p.due - lead || analyzer.isHostStopped())
                start ((Kind) k);
        }

        if (p.started && (allViewsAcknowledged (p.transitionId) || now >= p.deadline))
            run ((Kind) k);

        waiting = waiting || p.action != nullptr;
    }

    if (! waiting)
        stopTimer();
}
