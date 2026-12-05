#include "Cymatics.h"

namespace
{
    constexpr float pi = juce::MathConstants<float>::pi;

    // J_m (x) from Bessel's integral, J_m (x) = 1/π ∫₀^π cos (m·τ − x·sin τ) dτ. The integrand is
    // smooth and periodic, so the trapezoid rule converges very fast: 256 steps is accurate to
    // well past float precision for the orders and ranges used here.
    double bessel (int m, double x)
    {
        constexpr int steps = 256;
        double sum = 0.0;
        for (int i = 0; i <= steps; ++i)
        {
            const auto tau = juce::MathConstants<double>::pi * i / steps;
            const auto weight = (i == 0 || i == steps) ? 0.5 : 1.0;
            sum += weight * std::cos (m * tau - x * std::sin (tau));
        }
        return sum / steps;
    }

    struct Tables
    {
        std::array<std::array<float, Cymatics::maxRing>, Cymatics::numOrders> zeros {};
        std::array<std::array<float, Cymatics::maxRing>, Cymatics::numOrders> peakScale {};   // 1 / max |J_m| inside the dish
        std::vector<float> samples;

        struct Mode { int m, n; float zero; };
        std::vector<Mode> byZero;   // every mode, lowest frequency first

        Tables()
        {
            // Zeros: step along until the sign flips, then halve the gap. Every zero of J_m lies
            // beyond x = m, and before that J_m is so close to 0 that rounding could fake one.
            for (int m = 0; m < Cymatics::numOrders; ++m)
            {
                int found = 0;
                double previousX = juce::jmax (0.05, (double) m), previous = bessel (m, previousX);
                for (double x = previousX + 0.05; found < Cymatics::maxRing && x < 80.0; x += 0.05)
                {
                    const auto value = bessel (m, x);
                    if ((value < 0.0) != (previous < 0.0))
                    {
                        auto lo = previousX, hi = x;
                        for (int i = 0; i < 40; ++i)
                        {
                            const auto mid = 0.5 * (lo + hi);
                            ((bessel (m, mid) < 0.0) == (bessel (m, lo) < 0.0) ? lo : hi) = mid;
                        }
                        zeros[(size_t) m][(size_t) found++] = (float) (0.5 * (lo + hi));
                    }
                    previousX = x;
                    previous = value;
                }
            }

            // Each mode's tallest point inside the dish, so every mode can be drawn equally tall.
            for (int m = 0; m < Cymatics::numOrders; ++m)
            {
                double peak = 0.0;
                int n = 0;
                for (double x = 0.0; n < Cymatics::maxRing; x += 0.02)
                {
                    peak = juce::jmax (peak, std::abs (bessel (m, x)));
                    while (n < Cymatics::maxRing && x >= zeros[(size_t) m][(size_t) n])
                        peakScale[(size_t) m][(size_t) n++] = (float) (1.0 / juce::jmax (1.0e-3, peak));
                }
            }

            samples.resize ((size_t) (Cymatics::numOrders * Cymatics::tableSize));
            for (int m = 0; m < Cymatics::numOrders; ++m)
                for (int i = 0; i < Cymatics::tableSize; ++i)
                    samples[(size_t) (m * Cymatics::tableSize + i)]
                        = (float) bessel (m, Cymatics::tableRange * i / (Cymatics::tableSize - 1));

            for (int m = 0; m < Cymatics::numOrders; ++m)
                for (int n = 1; n <= Cymatics::maxRing; ++n)
                    byZero.push_back ({ m, n, zeros[(size_t) m][(size_t) n - 1] });
            std::sort (byZero.begin(), byZero.end(), [] (const Mode& a, const Mode& b) { return a.zero < b.zero; });
        }
    };

    const Tables& tables()
    {
        static const Tables instance;   // built once, on first use (thread-safe)
        return instance;
    }

    // The wavenumber (radians per metre) of a Faraday wave for a drive at `hz`: waves move at
    // half the drive frequency, ω² = g·k + (σ/ρ)·k³ for water (σ/ρ ≈ 7.3e-5 m³/s²). Newton's
    // method from the capillary-only guess.
    double faradayWavenumber (double hz)
    {
        constexpr double g = 9.81, tension = 7.3e-5;
        const auto omega = juce::MathConstants<double>::twoPi * hz * 0.5;
        auto k = std::cbrt (omega * omega / tension);
        for (int i = 0; i < 20; ++i)
        {
            const auto f = g * k + tension * k * k * k - omega * omega;
            const auto df = g + 3.0 * tension * k * k;
            k = juce::jmax (1.0e-3, k - f / df);
        }
        return k;
    }

    // Notes from here to here span the patterns, lowest to most detailed.
    constexpr double lowestHz = 50.0, highestHz = 2000.0;

    // The colour of a black body at `kelvin`, approximately (after Tanner Helland's fit).
    juce::Colour kelvinColour (float kelvin)
    {
        const auto t = juce::jlimit (1000.0f, 40000.0f, kelvin) / 100.0f;
        float r, g, b;
        if (t <= 66.0f)
        {
            r = 255.0f;
            g = 99.4708025861f * std::log (t) - 161.1195681661f;
            b = t <= 19.0f ? 0.0f : 138.5177312231f * std::log (t - 10.0f) - 305.0447927307f;
        }
        else
        {
            r = 329.698727446f * std::pow (t - 60.0f, -0.1332047592f);
            g = 288.1221695283f * std::pow (t - 60.0f, -0.0755148492f);
            b = 255.0f;
        }
        auto channel = [] (float v) { return (juce::uint8) juce::jlimit (0.0f, 255.0f, v); };
        return juce::Colour (channel (r), channel (g), channel (b));
    }
}

float Cymatics::besselZero (int m, int n)
{
    return tables().zeros[(size_t) juce::jlimit (0, maxOrder, m)][(size_t) juce::jlimit (0, maxRing - 1, n - 1)];
}

const std::vector<float>& Cymatics::besselTable()
{
    return tables().samples;
}

//==============================================================================
void Cymatics::setTargets (Slots& slots, const int* keys, const float* weights, int count, float drive)
{
    for (auto& slot : slots)
    {
        slot.target = 0.0f;
        slot.selected = false;
    }

    for (int i = 0; i < count; ++i)
    {
        if (weights[i] <= 0.0f)
            continue;

        // The slot already playing this mode, else the quietest one.
        Slot* chosen = nullptr;
        for (auto& slot : slots)
            if (slot.key == keys[i])
                chosen = &slot;

        if (chosen == nullptr)
        {
            for (auto& slot : slots)
                if (! slot.selected && (chosen == nullptr || slot.amp < chosen->amp))
                    chosen = &slot;
            chosen->key = keys[i];
            chosen->amp = 0.0f;
            chosen->phase = random.nextFloat() * 2.0f * pi;   // which way its lobes point
        }

        chosen->target += drive * weights[i];   // two pitches can want the same mode
        chosen->selected = true;
    }
}

void Cymatics::smooth (Slots& slots, float dt, float responseMs, float decayMs)
{
    // One pole per mode: each step covers 1 - e^(-dt/τ) of the way, with τ a quarter of the
    // set time, so a mode is within 2% of where it's going after Response (or Decay).
    // A mode the pitch has moved away from fades over the Response time, as the new one
    // builds; a mode still wanted, but quieter because the sound is, falls over Decay.
    for (auto& slot : slots)
    {
        const auto ms = slot.target > slot.amp ? responseMs : (slot.selected ? decayMs : responseMs);
        const auto coefficient = 1.0f - std::exp (-dt * 4000.0f / juce::jmax (1.0f, ms));
        slot.amp += (slot.target - slot.amp) * coefficient;
        if (slot.amp < 1.0e-4f && ! slot.selected)
        {
            slot.amp = 0.0f;
            slot.key = -1;
        }
    }
}

Cymatics::Frame Cymatics::advance (double nowMs, const Inputs& in)
{
    const juce::SpinLock::ScopedLockType sl (lock);

    const auto dt = lastMs > 0.0 && nowMs > lastMs ? (float) juce::jmin (0.1, (nowMs - lastMs) * 0.001) : 0.0f;
    lastMs = juce::jmax (lastMs, nowMs);

    const auto& t = tables();
    const auto drive = juce::jlimit (0.0f, 1.0f, in.drive);
    auto positionOf = [] (float hz)
    {
        return (float) juce::jlimit (0.0, 1.0, std::log (juce::jmax (1.0f, hz) / lowestHz) / std::log (highestHz / lowestHz));
    };
    const auto position = positionOf (in.pitchHz);

    // An extra pitch's share (Harmonics), or 0: none for one within a semitone of the main
    // pitch, which already has its pattern.
    auto partialWeight = [&in] (int i)
    {
        const auto hz = in.partialHz[(size_t) i];
        const auto weight = juce::jlimit (0.0f, 1.0f, in.harmonics) * juce::jlimit (0.0f, 1.0f, in.partialAmp[(size_t) i]) * 0.8f;
        if (hz < 20.0f || weight < 0.01f || std::abs (std::log2 (hz / juce::jmax (1.0f, in.pitchHz))) < 1.0f / 12.0f)
            return 0.0f;
        return weight;
    };

    // --- Membrane: the allowed modes (Complexity caps the lobes and rings), lowest first.
    // Pitch, on a log scale, picks a point between the lowest and highest of their zeros,
    // also on a log scale, so each octave adds about as much detail; the modes either side
    // share it by how close they are.
    {
        const auto maxM = juce::roundToInt (2.0f + in.complexity * (maxOrder - 2));
        const auto maxN = juce::roundToInt (2.0f + in.complexity * (maxRing - 2));

        std::array<const Tables::Mode*, numOrders * maxRing> allowed {};
        int numAllowed = 0;
        for (const auto& mode : t.byZero)
            if (mode.m <= maxM && mode.n <= maxN)
                allowed[(size_t) numAllowed++] = &mode;

        const auto lowZero = allowed[0]->zero, highZero = allowed[(size_t) numAllowed - 1]->zero;
        const auto keyOf = [&] (int i) { return allowed[(size_t) i]->m * 16 + allowed[(size_t) i]->n; };

        // A pitch's place among the modes: the one below, the one above, and the share of the
        // one above.
        struct Place { int below, above; float share; };
        auto place = [&] (float at)
        {
            const auto wanted = lowZero * std::pow (highZero / lowZero, at);
            int below = 0;
            while (below + 1 < numAllowed && allowed[(size_t) below + 1]->zero <= wanted)
                ++below;
            const auto above = juce::jmin (below + 1, numAllowed - 1);
            const auto z0 = allowed[(size_t) below]->zero, z1 = allowed[(size_t) above]->zero;
            const auto share = above == below || z1 <= z0 ? 0.0f
                             : juce::jlimit (0.0f, 1.0f, std::log (wanted / z0) / std::log (z1 / z0));
            return Place { below, above, share };
        };

        std::array<int, 2 + maxPartials> keys {};
        std::array<float, 2 + maxPartials> weights {};
        const auto main = place (position);
        keys[0] = keyOf (main.below);   weights[0] = 1.0f - main.share;
        keys[1] = keyOf (main.above);   weights[1] = main.above == main.below ? 0.0f : main.share;
        int count = 2;

        // Each extra pitch adds the one mode nearest it.
        for (int i = 0; i < maxPartials; ++i)
            if (const auto weight = partialWeight (i); weight > 0.0f)
            {
                const auto p = place (positionOf (in.partialHz[(size_t) i]));
                keys[(size_t) count] = keyOf (p.share < 0.5f ? p.below : p.above);
                weights[(size_t) count++] = weight;
            }

        setTargets (membraneSlots, keys.data(), weights.data(), count, drive);
    }

    // --- Faraday: the wavelength from the dispersion relation, mapped (on a log scale) from
    // the range notes cover in real water into a range that reads on screen: about 1 to 10
    // waves across the dish, more with Complexity. Wavelengths are taken in steps 8% apart,
    // the two nearest sharing the pitch, so a glide morphs through moiré in-betweens.
    {
        const auto kLow = std::log (faradayWavenumber (lowestHz));
        const auto kHigh = std::log (faradayWavenumber (highestHz));
        constexpr float smallest = 5.0f, stepRatio = 1.08f;
        const auto largest = 14.0f + in.complexity * 46.0f;

        // A pitch's wavelength, in steps (fractional) from the longest.
        auto stepOf = [&] (float hz)
        {
            const auto physical = juce::jlimit (0.0, 1.0, (std::log (faradayWavenumber (juce::jmax (1.0f, hz))) - kLow) / (kHigh - kLow));
            const auto k = smallest * std::pow (largest / smallest, (float) physical);
            return std::log (k / smallest) / std::log (stepRatio);
        };

        const auto step = stepOf (in.pitchHz);
        const auto lower = (int) std::floor (step);
        const auto share = step - (float) lower;

        std::array<int, 2 + maxPartials> keys { lower, lower + 1 };
        std::array<float, 2 + maxPartials> weights { 1.0f - share, share };
        int count = 2;

        // Each extra pitch adds the wavelength nearest it: two lattices at different scales
        // make the moiré of a chord.
        for (int i = 0; i < maxPartials; ++i)
            if (const auto weight = partialWeight (i); weight > 0.0f)
            {
                keys[(size_t) count] = juce::roundToInt (stepOf (in.partialHz[(size_t) i]));
                weights[(size_t) count++] = weight;
            }

        setTargets (faradaySlots, keys.data(), weights.data(), count, drive);
    }

    smooth (membraneSlots, dt, in.responseMs, in.decayMs);
    smooth (faradaySlots, dt, in.responseMs, in.decayMs);

    // The two models' shares, eased so switching Mode crossfades rather than cuts.
    const auto wantFaraday = in.mode == 0 ? 0.0f : in.mode == 1 ? 1.0f : juce::jlimit (0.0f, 1.0f, in.mix);
    faradayWeight += (wantFaraday - faradayWeight) * (1.0f - std::exp (-dt * 8.0f));
    membraneWeight = 1.0f - faradayWeight;

    rotation = std::fmod (rotation + dt * in.spin * 2.0f * pi / 10.0f, 2.0f * pi);   // full speed: a turn every 10 s
    shimmerPhase = std::fmod (shimmerPhase + dt * 2.0f * pi * 1.4f, 2.0f * pi);

    Frame frame;
    frame.membraneWeight = membraneWeight;
    frame.faradayWeight = faradayWeight;
    frame.rotation = rotation;
    frame.shimmerPhase = shimmerPhase;
    frame.shimmer = in.shimmer;
    frame.symmetry = juce::jlimit (2, 8, in.symmetry);

    // The loudest modes of each model.
    auto collect = [] (const Slots& slots, std::array<Voice, maxVoices>& voices, auto&& describe)
    {
        std::array<const Slot*, std::tuple_size_v<Slots>> order {};
        int count = 0;
        for (const auto& slot : slots)
            if (slot.key >= 0 && slot.amp > 1.0e-4f)
                order[(size_t) count++] = &slot;
        std::sort (order.begin(), order.begin() + count, [] (const Slot* a, const Slot* b) { return a->amp > b->amp; });

        count = juce::jmin (count, (int) maxVoices);
        for (int i = 0; i < count; ++i)
        {
            auto& voice = voices[(size_t) i];
            describe (*order[(size_t) i], voice);
            voice.amp = order[(size_t) i]->amp;
            voice.phase = order[(size_t) i]->phase;
        }
        return count;
    };

    frame.numMembrane = collect (membraneSlots, frame.membrane, [&t] (const Slot& slot, Voice& voice)
    {
        const auto m = slot.key / 16, n = slot.key % 16;
        voice.a = (float) m;
        voice.b = t.zeros[(size_t) m][(size_t) n - 1];
        voice.c = t.peakScale[(size_t) m][(size_t) n - 1];
    });
    frame.numFaraday = collect (faradaySlots, frame.faraday, [] (const Slot& slot, Voice& voice)
    {
        voice.a = 5.0f * std::pow (1.08f, (float) slot.key);
    });

    for (int i = 0; i < frame.numMembrane; ++i) frame.energy += frame.membrane[(size_t) i].amp * membraneWeight;
    for (int i = 0; i < frame.numFaraday; ++i)  frame.energy += frame.faraday[(size_t) i].amp * faradayWeight;

    // --- Lights: motion (synced to the beat), audio reaction, colour.
    for (int l = 0; l < numLights; ++l)
    {
        const auto& li = in.lights[(size_t) l];
        auto& light = frame.lights[(size_t) l];
        light.on = li.on;
        light.shape = li.shape;
        light.x = li.x;
        light.y = li.y;

        const auto phase = (float) (2.0 * juce::MathConstants<double>::pi * in.beats / juce::jmax (0.25, li.motionBeats));
        const auto reach = li.travel * 0.8f;
        switch (li.motion)
        {
            case 1:  light.x += reach * std::cos (phase);         light.y += reach * std::sin (phase);                 break;   // circle
            case 2:  light.x += reach * std::sin (phase);         light.y += reach * 0.5f * std::sin (2.0f * phase);   break;   // figure 8
            case 3:  // wander: a few slow sines that never quite repeat
                light.x += reach * 0.6f * (std::sin (phase * 0.71f + 1.3f) + std::sin (phase * 1.37f + (float) l));
                light.y += reach * 0.6f * (std::sin (phase * 0.83f + 4.1f) + std::sin (phase * 1.21f + 2.0f * (float) l));
                break;
            default: break;
        }

        const auto pulse = 1.0f + li.react * 0.35f * in.onset;   // size jumps on hits
        const auto stretch = std::sqrt (juce::jmax (0.05f, li.aspect));
        light.sizeX = li.size * stretch * pulse;
        light.sizeY = li.size / stretch * pulse;
        light.rotation = juce::degreesToRadians (li.rotationDegrees);
        light.height = li.height;
        light.detail = li.detail;
        light.softness = li.softness;
        light.count = (float) li.count;
        light.rows = (float) li.rows;

        // White at the colour temperature, tinted toward the hue by Saturation.
        const auto white = kelvinColour (li.kelvin);
        const auto tint = juce::Colour::fromHSV (li.hue, 1.0f, 1.0f, 1.0f);
        const auto blend = white.interpolatedWith (tint, li.saturation);
        const auto brightness = li.intensity * juce::jmap (li.react, 1.0f, 0.15f + 1.4f * in.level);   // follows the level
        light.red   = blend.getFloatRed()   * brightness;
        light.green = blend.getFloatGreen() * brightness;
        light.blue  = blend.getFloatBlue()  * brightness;
    }

    lastLights = frame.lights;
    return frame;
}

std::array<Cymatics::Light, Cymatics::numLights> Cymatics::getLastLights() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return lastLights;
}
