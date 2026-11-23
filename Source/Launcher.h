#pragma once

#include "AudioAnalyzer.h"
#include "Parameters.h"

// Launches: presets, clips, Mutate, Randomise and the crossfader's Go A / Go B.
//
// Each launch waits for the next beat or bar (the Launch Quantize setting), so changes land on
// the downbeat, and then changes with a transition (Launch Transition and Length): every view
// keeps the picture it last showed, the change is made, and the new look is revealed over
// the frozen old one in the transition's pattern.
//
// A launch pressed just after the beat (within a 16th or so) goes straight away, as if it had
// been on time. With the host stopped (Live not playing) there's no beat to wait for, so
// launches go straight away, and ones already waiting go when it stops. A launch of the same kind replaces one still waiting: the last press wins.
// With no view drawing (the editor closed), changes are made without a transition.
//
// Message thread, apart from the renderer's side (getTransition, acknowledge, viewRendered).
class Launcher : private juce::Timer
{
public:
    Launcher (juce::AudioProcessorValueTreeState&, const AudioAnalyzer&);
    ~Launcher() override;

    enum Kind { preset, clip, look, crossfade, numKinds };

    // Queue an action. transitionStyle: an index into Params::launchTransitionNames, or -1
    // for the Launch Transition setting. A crossfade glide never gets a transition (it's a
    // morph of its own). The target is shown in the sidebar while it waits: a preset's name,
    // a clip's index, or a deck.
    void launch (Kind, std::function<void()> action, juce::var target = {}, int transitionStyle = -1);
    void cancel (Kind);

    bool isWaiting (Kind kind) const noexcept               { return pending[(size_t) kind].action != nullptr; }
    juce::var getWaitingTarget (Kind kind) const            { return isWaiting (kind) ? pending[(size_t) kind].target : juce::var(); }
    double getBeatsToGo() const;   // until the soonest waiting launch goes (0 if none)

    // Renderer side. A view calls viewRendered each frame it draws, and checks getTransition:
    // when its id changes, the view keeps the picture it last showed, starts revealing the
    // new one over it, and acknowledges. Once every drawing view has, the change is made.
    static constexpr int numViews = 2;   // the editor's preview and the stage window
    struct Transition
    {
        int id = 0;
        int style = 0;          // Params::launchTransitionNames, never Cut or Random
        float seconds = 0.5f;
        float seedX = 0.0f, seedY = 0.0f;
    };
    Transition getTransition() const;
    void acknowledge (int view, int id) noexcept   { acks[(size_t) view].store (id); }
    void viewRendered (int view) noexcept          { lastRendered[(size_t) view].store (juce::Time::getMillisecondCounterHiRes()); }

    // When a launch would go, in beats: right away (now) if quantize is off or the press was
    // just after a boundary, otherwise the next boundary. Exposed for tests.
    static double dueBeat (double beatsNow, double quantizeBeats);

private:
    void timerCallback() override;
    void start (Kind);
    void run (Kind);
    bool anyViewDrawing() const;
    bool allViewsAcknowledged (int id) const;
    double quantizeBeats() const;
    float transitionSeconds() const;
    int resolveStyle (int style);

    juce::AudioProcessorValueTreeState& state;
    const AudioAnalyzer& analyzer;

    struct Pending
    {
        std::function<void()> action;
        juce::var target;
        double due = 0.0;           // in beats
        int style = 0;              // resolved: 0 = Cut
        bool started = false;       // waiting for the views to keep their pictures
        int transitionId = 0;
        double deadline = 0.0;      // ms: go ahead anyway if a view doesn't answer
    };
    std::array<Pending, numKinds> pending;

    mutable juce::SpinLock transitionLock;
    Transition transition;
    int nextTransitionId = 0;
    std::array<std::atomic<int>, numViews> acks {};
    std::array<std::atomic<double>, numViews> lastRendered {};
    juce::Random random;

    JUCE_DECLARE_NON_COPYABLE (Launcher)
};
