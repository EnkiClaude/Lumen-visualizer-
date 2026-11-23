#pragma once

#include <juce_core/juce_core.h>

// The visuals' running clocks (scene time, spin, the echo warp's clock, colour cycling...),
// kept once for every view so the editor's preview and the stage window move in step. Each
// view used to keep its own, so they drifted apart: opened at different moments, or drawing
// at different frame rates, they showed the scene at different points in its motion.
//
// It runs in real time: whichever view draws first moves it on by the time since it last
// moved, and a view drawing just after gets the same values. It also picks the pattern for
// each scene change, so both views wipe the same way.
//
// Any thread (the views' OpenGL threads).
class VisualClock
{
public:
    struct Rates   // per second
    {
        float time = 0.0f, angle = 0.0f, mediaAngle = 0.0f, warpTime = 0.0f, hueDrift = 0.0f, modelAngle = 0.0f;
        int recenterCount = 0;      // Recenter puts the media's spin back to upright
        int scene = 0;
        int transitionSetting = 0;  // Params::transitionStyle: 4 and up is Random
    };

    struct State
    {
        float time = 0.0f, angle = 0.0f, mediaAngle = 0.0f, warpTime = 0.0f, hueDrift = 0.0f, modelAngle = 0.0f;
        double realTime = 0.0;
        int transitionStyle = 0;            // the latest scene change's pattern
        juce::Point<float> transitionSeed;
    };

    State advance (double nowMs, const Rates& rates)
    {
        const juce::SpinLock::ScopedLockType sl (lock);

        // Long gaps (nothing drawing) count as a tenth of a second, as a stalled frame does.
        const auto dt = lastMs > 0.0 && nowMs > lastMs ? (float) juce::jmin (0.1, (nowMs - lastMs) * 0.001) : 0.0f;
        lastMs = juce::jmax (lastMs, nowMs);

        state.time       += dt * rates.time;
        state.angle      += dt * rates.angle;
        state.mediaAngle += dt * rates.mediaAngle;
        state.warpTime   += dt * rates.warpTime;
        state.modelAngle += dt * rates.modelAngle;
        state.realTime   += dt;
        state.hueDrift   += dt * rates.hueDrift;
        state.hueDrift   -= std::floor (state.hueDrift);

        if (rates.recenterCount != recenterCount)
        {
            recenterCount = rates.recenterCount;
            state.mediaAngle = 0.0f;
        }

        if (rates.scene != scene)
        {
            scene = rates.scene;
            state.transitionStyle = rates.transitionSetting >= 4 ? 1 + random.nextInt (3) : rates.transitionSetting;
            state.transitionSeed = { random.nextFloat(), random.nextFloat() };
        }

        return state;
    }

private:
    juce::SpinLock lock;
    State state;
    double lastMs = 0.0;
    int recenterCount = 0, scene = -1;
    juce::Random random;
};
