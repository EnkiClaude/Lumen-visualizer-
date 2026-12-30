#pragma once

#include <juce_core/juce_core.h>

// The stage window's picture, shown again in the main window's preview.
//
// While the stage window is open, the preview doesn't draw the visuals a second time: the
// stage hands over a small copy of each finished frame, and the preview shows that. So there's
// one drawing (and one simulation) instead of two, and the two always match.
//
// The copy goes through ordinary memory, because the two windows have separate OpenGL
// contexts. If no copy arrives for a while (the stage window is just opening, or has stopped
// drawing), the preview goes back to drawing for itself.
class StageMirror
{
public:
    // The preview: asks for frames that fit this many pixels. Called every frame it draws.
    void want (int width, int height) noexcept
    {
        wantedWidth.store (juce::jlimit (16, maxSide, width));
        wantedHeight.store (juce::jlimit (16, maxSide, height));
        lastWanted.store (juce::Time::getMillisecondCounterHiRes());
    }

    // The stage: is a preview asking, and how big should the copy of this frame be?
    bool isWanted() const noexcept { return isRecent (lastWanted.load()); }

    juce::Point<int> getSizeFor (int width, int height) const noexcept
    {
        const auto fit = juce::jmin (1.0, (double) wantedWidth.load() / juce::jmax (1, width),
                                          (double) wantedHeight.load() / juce::jmax (1, height));
        return { juce::jmax (2, juce::roundToInt (width * fit)), juce::jmax (2, juce::roundToInt (height * fit)) };
    }

    // The stage: a finished frame (BGRA, bottom row first).
    void push (const juce::uint8* pixels, int width, int height)
    {
        incoming.assign (pixels, pixels + (size_t) width * (size_t) height * 4);

        const juce::ScopedLock sl (lock);
        std::swap (incoming, shown);
        shownWidth = width;
        shownHeight = height;
        ++frameId;
        lastPushed.store (juce::Time::getMillisecondCounterHiRes());
    }

    // The stage: it's closing, so the preview takes over again straight away.
    void stop() noexcept { lastPushed.store (0.0); }

    // The preview: is the stage sending frames?
    bool isLive() const noexcept { return isRecent (lastPushed.load()); }

    // The preview: calls upload (pixels, width, height) if there's a newer frame than seenId.
    template <typename Fn>
    void pull (juce::uint32& seenId, Fn&& upload)
    {
        const juce::ScopedLock sl (lock);
        if (frameId == seenId || shown.empty())
            return;
        seenId = frameId;
        upload (shown.data(), shownWidth, shownHeight);
    }

private:
    static bool isRecent (double when) noexcept
    {
        return when > 0.0 && juce::Time::getMillisecondCounterHiRes() - when < 500.0;
    }

    static constexpr int maxSide = 1280;

    std::atomic<int> wantedWidth { 640 }, wantedHeight { 360 };
    std::atomic<double> lastWanted { 0.0 }, lastPushed { 0.0 };

    std::vector<juce::uint8> incoming;   // stage's thread only
    juce::CriticalSection lock;
    std::vector<juce::uint8> shown;
    int shownWidth = 0, shownHeight = 0;
    juce::uint32 frameId = 0;
};
