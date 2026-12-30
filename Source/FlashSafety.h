#pragma once

#include <juce_core/juce_core.h>

// Flashing light can trigger seizures in people with photosensitive epilepsy. The usual
// guidance (WCAG 2.3.1) is no more than three flashes in any second.
//
// "Limit flashing" (Perform tab) keeps Lumen's own flashes under that: Strobe, Flash, Invert
// and the Flash setting. It can't judge everything else on screen: clips, custom shaders and
// scenes driven hard by the music can still flash.

// The setting: one for the whole computer, not saved in projects, so opening someone else's
// project can't switch it off. Lumen asks about it the first time it opens.
class FlashSafety
{
public:
    static bool isLimited() noexcept { return limited.load(); }

    // Message thread
    static void load()
    {
        const auto f = file();
        limited.store (f.existsAsFile() && f.loadFileAsString().trim() == "limit");
    }

    static void setLimited (bool shouldLimit)
    {
        limited.store (shouldLimit);
        const auto f = file();
        f.getParentDirectory().createDirectory();
        f.replaceWithText (shouldLimit ? "limit\n" : "allow\n");
    }

    static bool hasBeenAsked() { return file().existsAsFile(); }

    static juce::File file()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
           #if JUCE_MAC
            .getChildFile ("Application Support")
           #endif
            .getChildFile ("Lumen").getChildFile ("flashing.txt");
    }

private:
    static inline std::atomic<bool> limited { false };
};

// Holds a view's flashes to under three a second. Everything that flashes goes through one
// gate, so a Strobe and a Flash together still can't add up to more.
class FlashLimiter
{
public:
    static constexpr double minGapMs = 340.0;

    struct Values
    {
        bool dark = false;      // Strobe's off half
        bool invert = false;
        float white = 0.0f;     // the Flash pad
        float flash = 0.0f;     // the Flash setting, usually driven by the music
    };

    // The strobe's rate (flashes per beat), halved until it's slow enough at this tempo.
    static double limitStrobe (double perBeat, double bpm) noexcept
    {
        while (perBeat * bpm / 60.0 > 1000.0 / minGapMs)
            perBeat *= 0.5;
        return perBeat;
    }

    Values apply (const Values& in, double now) noexcept
    {
        auto gateOpens = [this, now]
        {
            if (now - lastFlash < minGapMs)
                return false;
            lastFlash = now;
            return true;
        };

        if (in.dark != out.dark && (! in.dark || gateOpens()))
            out.dark = in.dark;

        if (in.invert != out.invert && gateOpens())
            out.invert = in.invert;

        // Getting brighter counts as a flash; fading back is always fine. A flash may take a
        // few frames to reach its peak.
        const auto rising = in.white > out.white + 0.02f || in.flash > out.flash + 0.02f;
        if (rising && now - riseStart > 60.0 && gateOpens())
            riseStart = now;
        const auto mayRise = now - riseStart <= 60.0;
        out.white = mayRise ? in.white : juce::jmin (out.white, in.white);
        out.flash = mayRise ? in.flash : juce::jmin (out.flash, in.flash);
        return out;
    }

private:
    Values out;
    double lastFlash = -1.0e9, riseStart = -1.0e9;
};
