#include "AudioAnalyzer.h"

namespace
{
    float dbToUnit (float db, float floorDb, float ceilDb) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (db - floorDb) / (ceilDb - floorDb));
    }
}

AudioAnalyzer::AudioAnalyzer (Settings s)
    : juce::Thread ("Lumen Analyser"), settings (s)
{
    for (auto& o : outputs)
        o.store (0.0f);

    for (auto& w : waveform)
        w.store (0.0f);

    startThread (juce::Thread::Priority::normal);
}

AudioAnalyzer::~AudioAnalyzer()
{
    stopThread (1000);
}

void AudioAnalyzer::prepare (double newSampleRate)
{
    sampleRate.store (newSampleRate);
}

void AudioAnalyzer::pushSamples (const juce::AudioBuffer<float>& buffer)
{
    const auto numChannels = buffer.getNumChannels();
    const auto numSamples  = buffer.getNumSamples();

    if (numChannels == 0 || numSamples == 0)
        return;

    const auto gain = 1.0f / (float) numChannels;
    const auto scope = fifo.write (numSamples);   // drops samples if the analyser falls behind

    auto mixInto = [&] (int fifoStart, int count, int bufferOffset)
    {
        auto* dest = fifoData.data() + fifoStart;

        for (int i = 0; i < count; ++i)
        {
            float sum = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                sum += buffer.getReadPointer (ch)[bufferOffset + i];
            dest[i] = sum * gain;
        }
    };

    if (scope.blockSize1 > 0) mixInto (scope.startIndex1, scope.blockSize1, 0);
    if (scope.blockSize2 > 0) mixInto (scope.startIndex2, scope.blockSize2, scope.blockSize1);
}

void AudioAnalyzer::setTransport (bool hostIsPlaying, double ppqPosition, double bpm, int beatsPerBar)
{
    transportPpq.store (ppqPosition);
    transportBpm.store (bpm);
    transportBeatsPerBar.store (juce::jmax (1, beatsPerBar));
    transportPlaying.store (hostIsPlaying);
    transportStamp.store (juce::Time::getMillisecondCounterHiRes());
    transportValid.store (true);
}

void AudioAnalyzer::clearTransport()
{
    transportValid.store (false);
}

float AudioAnalyzer::getSource (int source) const noexcept
{
    if (! juce::isPositiveAndBelow (source, (int) outputs.size()))
        return 0.0f;

    return outputs[(size_t) source].load (std::memory_order_relaxed);
}

void AudioAnalyzer::getWaveform (float* dest) const noexcept
{
    for (size_t i = 0; i < waveform.size(); ++i)
        dest[i] = waveform[i].load (std::memory_order_relaxed);
}

float AudioAnalyzer::smooth (float current, float target, float dtSeconds) const noexcept
{
    const auto timeMs = target > current ? settings.attackMs->load() : settings.releaseMs->load();
    const auto coeff  = 1.0f - std::exp (-dtSeconds * 1000.0f / juce::jmax (1.0f, timeMs));
    return current + (target - current) * coeff;
}

//==============================================================================
void AudioAnalyzer::run()
{
    auto lastTime = juce::Time::getMillisecondCounterHiRes();

    while (! threadShouldExit())
    {
        wait (5);

        // Move new samples into the rolling history buffer.
        const auto available = juce::jmin (fifo.getNumReady(), (int) scratch.size());

        if (available > 0)
        {
            const auto scope = fifo.read (available);
            std::copy_n (fifoData.data() + scope.startIndex1, scope.blockSize1, scratch.data());
            std::copy_n (fifoData.data() + scope.startIndex2, scope.blockSize2, scratch.data() + scope.blockSize1);

            const auto keep = fftSize - available;
            if (keep > 0)
                std::copy (history.begin() + available, history.end(), history.begin());

            const auto toCopy = juce::jmin (available, fftSize);
            std::copy_n (scratch.data() + (available - toCopy), toCopy, history.data() + (fftSize - toCopy));

            if (pitchWanted.load (std::memory_order_relaxed))
                collectPitchSamples (scratch.data(), available);
        }

        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto dt  = (float) juce::jlimit (0.0, 0.1, (now - lastTime) * 0.001);
        lastTime = now;

        analyseFrame (dt, available > 0);
    }
}

//==============================================================================
void AudioAnalyzer::collectPitchSamples (const float* samples, int count)
{
    decimateFactor = juce::jmax (1, juce::roundToInt (sampleRate.load() / 16000.0));

    // Averaging each few samples is a rough low-pass: enough to keep loud highs from folding
    // down into the range pitch is looked for in.
    for (int i = 0; i < count; ++i)
    {
        decimateSum += samples[i];
        if (++decimateCount < decimateFactor)
            continue;

        pitchRing[(size_t) pitchWrite] = decimateSum / (float) decimateFactor;
        pitchWrite = (pitchWrite + 1) % pitchSize;
        partialRing[(size_t) partialWrite] = decimateSum / (float) decimateFactor;
        partialWrite = (partialWrite + 1) % partialSize;
        decimateSum = 0.0f;
        decimateCount = 0;
        ++pitchSamplesSince;
    }

    // Look again every ~20 ms of audio.
    const auto rate = sampleRate.load() / decimateFactor;
    if (pitchSamplesSince >= (int) (rate * 0.02))
    {
        pitchSamplesSince = 0;
        detectPitch();
        findPartials();
    }
}

// YIN (de Cheveigné & Kawahara, 2002). For each lag tau, the squared difference between the
// signal and itself tau samples later. Dividing by its running mean (the "cumulative mean
// normalised difference") makes it ~1 for unrelated lags and near 0 at the period; the first
// dip under a threshold is the period, refined by fitting a parabola through its neighbours.
void AudioAnalyzer::detectPitch()
{
    const auto rate = (float) (sampleRate.load() / decimateFactor);
    const auto maxLag = juce::jmin ((int) yinBuffer.size() - 1, (int) (rate / 45.0f));    // down to ~45 Hz
    const auto minLag = juce::jmax (2, (int) (rate / 3000.0f));                           // up to ~3 kHz
    const auto span = pitchSize - maxLag;

    std::copy (pitchRing.begin() + pitchWrite, pitchRing.end(), pitchHistory.begin());
    std::copy (pitchRing.begin(), pitchRing.begin() + pitchWrite, pitchHistory.begin() + (pitchSize - pitchWrite));

    // Too quiet to say: hold the last pitch.
    float energy = 0.0f;
    for (int j = pitchSize - span; j < pitchSize; ++j)
        energy += pitchHistory[(size_t) j] * pitchHistory[(size_t) j];
    if (energy / (float) span < 1.0e-7f)   // about -70 dBFS
    {
        pitchConfidenceOut.store (0.0f, std::memory_order_relaxed);
        return;
    }

    const auto* x = pitchHistory.data();
    yinBuffer[0] = 1.0f;
    float running = 0.0f;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        float sum = 0.0f;
        for (int j = 0; j < span; ++j)
        {
            const auto d = x[j] - x[j + tau];
            sum += d * d;
        }
        running += sum;
        yinBuffer[(size_t) tau] = running > 0.0f ? sum * (float) tau / running : 1.0f;
    }

    // The first dip below the threshold (else the deepest one).
    int best = -1;
    for (int tau = minLag; tau <= maxLag; ++tau)
    {
        if (yinBuffer[(size_t) tau] < 0.15f)
        {
            while (tau + 1 <= maxLag && yinBuffer[(size_t) tau + 1] < yinBuffer[(size_t) tau])
                ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0)
    {
        best = minLag;
        for (int tau = minLag; tau <= maxLag; ++tau)
            if (yinBuffer[(size_t) tau] < yinBuffer[(size_t) best])
                best = tau;
    }

    const auto confidence = juce::jlimit (0.0f, 1.0f, 1.0f - yinBuffer[(size_t) best]);
    pitchConfidenceOut.store (confidence, std::memory_order_relaxed);
    if (confidence < 0.6f)
        return;   // noise or a chord: keep the last clear pitch

    auto lag = (float) best;
    if (best > minLag && best < maxLag)
    {
        const auto a = yinBuffer[(size_t) best - 1], b = yinBuffer[(size_t) best], c = yinBuffer[(size_t) best + 1];
        const auto denominator = a - 2.0f * b + c;
        if (std::abs (denominator) > 1.0e-6f)
            lag += juce::jlimit (-0.5f, 0.5f, 0.5f * (a - c) / denominator);
    }

    pitchHzOut.store (rate / lag, std::memory_order_relaxed);
}

void AudioAnalyzer::findPartials()
{
    const auto gain = juce::Decibels::decibelsToGain (settings.gainDb->load());
    for (int i = 0; i < partialSize; ++i)   // oldest first
        partialData[(size_t) i] = partialRing[(size_t) ((partialWrite + i) % partialSize)] * gain;
    std::fill (partialData.begin() + partialSize, partialData.end(), 0.0f);
    partialWindow.multiplyWithWindowingTable (partialData.data(), (size_t) partialSize);
    partialFft.performFrequencyOnlyForwardTransform (partialData.data(), true);

    const auto binHz = (float) (sampleRate.load() / decimateFactor) / (float) partialSize;
    const auto norm = 4.0f / (float) partialSize;

    // Peaks: bins louder than both neighbours, above -54 dB and at least an eighth of the
    // loudest. Each one's frequency is refined between bins by a parabola through the three
    // (in dB), which is accurate to a fraction of a bin with the Hann window.
    struct Peak { float hz, mag; };
    std::array<Peak, 32> peaks {};
    int numPeaks = 0;
    float loudest = 0.0f;
    const auto from = juce::jmax (2, (int) (60.0f / binHz)), to = juce::jmin (partialSize / 2 - 2, (int) (2500.0f / binHz));

    for (int bin = from; bin <= to && numPeaks < (int) peaks.size(); ++bin)
    {
        const auto m = partialData[(size_t) bin] * norm;
        if (m < 0.002f || m <= partialData[(size_t) bin - 1] * norm || m < partialData[(size_t) bin + 1] * norm)
            continue;

        const auto a = std::log (partialData[(size_t) bin - 1] * norm + 1.0e-9f), b = std::log (m), c = std::log (partialData[(size_t) bin + 1] * norm + 1.0e-9f);
        const auto denominator = a - 2.0f * b + c;
        const auto offset = std::abs (denominator) > 1.0e-6f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (a - c) / denominator) : 0.0f;
        peaks[(size_t) numPeaks++] = { ((float) bin + offset) * binHz, m };
        loudest = juce::jmax (loudest, m);
    }

    std::sort (peaks.begin(), peaks.begin() + numPeaks, [] (const Peak& x, const Peak& y) { return x.mag > y.mag; });

    std::array<Peak, numPartials> kept {};
    int numKept = 0;
    for (int i = 0; i < numPeaks && numKept < numPartials; ++i)
    {
        if (peaks[(size_t) i].mag < loudest * 0.125f)
            break;
        bool apart = true;
        for (int k = 0; k < numKept; ++k)
            apart = apart && std::abs (std::log2 (peaks[(size_t) i].hz / kept[(size_t) k].hz)) > 1.0f / 12.0f;
        if (apart)
            kept[(size_t) numKept++] = peaks[(size_t) i];
    }

    for (int i = 0; i < numPartials; ++i)
    {
        partialHzOut[(size_t) i].store (i < numKept ? kept[(size_t) i].hz : 0.0f, std::memory_order_relaxed);
        partialAmpOut[(size_t) i].store (i < numKept ? kept[(size_t) i].mag / loudest : 0.0f, std::memory_order_relaxed);
    }
}

void AudioAnalyzer::analyseSpectrum()
{
    const auto gain = juce::Decibels::decibelsToGain (settings.gainDb->load());
    const auto sr   = (float) sampleRate.load();
    const auto now  = juce::Time::getMillisecondCounterHiRes();
    const auto dt   = (float) juce::jlimit (0.0, 0.1, (now - lastSpectrumTime) * 0.001);   // since the last new audio
    lastSpectrumTime = now;

    // --- Level (RMS over the last ~20 ms)
    const int rmsLength = juce::jlimit (64, fftSize, (int) (sr * 0.02f));
    float sumSquares = 0.0f;
    for (int i = fftSize - rmsLength; i < fftSize; ++i)
        sumSquares += history[(size_t) i] * history[(size_t) i];

    const auto rms   = std::sqrt (sumSquares / (float) rmsLength) * gain;
    const auto level = levelTarget = dbToUnit (juce::Decibels::gainToDecibels (rms, -100.0f), -60.0f, 0.0f);

    // --- Spectrum
    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = history[(size_t) i] * gain;

    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    const auto numBins = fftSize / 2;
    const auto binHz   = sr / (float) fftSize;
    const auto norm    = 4.0f / (float) fftSize;   // a full-scale sine reads ~1.0

    // Bands for shaders: each the loudest bin between its edges, in dB, quick up and slower down.
    {
        const auto lowest = std::log (30.0f), highest = std::log (16000.0f);
        for (int b = 0; b < spectrumSize; ++b)
        {
            const auto from = std::exp (lowest + (highest - lowest) * (float) b / spectrumSize) / binHz;
            const auto to   = std::exp (lowest + (highest - lowest) * (float) (b + 1) / spectrumSize) / binHz;
            auto peak = 0.0f;
            for (int bin = juce::jmax (1, (int) from); bin <= juce::jmin (numBins - 1, (int) to); ++bin)
                peak = juce::jmax (peak, fftData[(size_t) bin] * norm);

            const auto target = dbToUnit (juce::Decibels::gainToDecibels (peak, -100.0f), -72.0f, -6.0f);
            auto& shown = spectrumSmoothed[(size_t) b];
            shown += (target - shown) * (target > shown ? 0.6f : juce::jmin (1.0f, dt * 6.0f));
            spectrumOut[(size_t) b].store (shown, std::memory_order_relaxed);
        }
    }

    float low = 0.0f, mid = 0.0f, high = 0.0f, flux = 0.0f, weighted = 0.0f, total = 0.0f;

    // Drums: the same flux, summed in the bands where each one stands out. Kick: the thump
    // (40-130 Hz). Snare: the crack (1.5-6 kHz). Hat: the sizzle (7-16 kHz).
    std::array<float, numDrums> drumFlux {};
    std::array<int, numDrums> drumBins {};

    for (int bin = 1; bin < numBins; ++bin)
    {
        const auto mag  = fftData[(size_t) bin] * norm;
        const auto freq = (float) bin * binHz;
        const auto pow2 = mag * mag;

        if      (freq < 250.0f)   low  += pow2;
        else if (freq < 4000.0f)  mid  += pow2;
        else if (freq < 16000.0f) high += pow2;

        // Spectral flux on a log-compressed spectrum: positive changes only.
        const auto compressed = std::log1p (mag * 100.0f);
        const auto rise = juce::jmax (0.0f, compressed - previousSpectrum[(size_t) bin]);
        flux += rise;
        previousSpectrum[(size_t) bin] = compressed;

        if (freq >= 40.0f && freq < 130.0f)            { drumFlux[kick] += rise; ++drumBins[kick]; }
        if (freq >= 1500.0f && freq < 6000.0f)         { drumFlux[snare] += rise; ++drumBins[snare]; }
        if (freq >= 7000.0f && freq < 16000.0f)        { drumFlux[hat] += rise; ++drumBins[hat]; }

        weighted += freq * mag;
        total    += mag;
    }

    auto bandToUnit = [] (float energy) { return dbToUnit (juce::Decibels::gainToDecibels (std::sqrt (energy), -100.0f), -54.0f, -6.0f); };

    // --- Onsets: flux above an adaptive threshold
    flux /= (float) numBins;
    const auto sens      = settings.sensitivity->load();
    const auto threshold = fluxMean * (1.2f + 3.0f * (1.0f - sens)) + 0.002f;

    if (flux > threshold && now - lastOnsetTime > 80.0 && level > 0.05f)
    {
        onsetEnvelope = 1.0f;
        lastOnsetTime = now;
        lastOnsetOut.store (now);
    }

    fluxMean += (flux - fluxMean) * (1.0f - std::exp (-dt / 0.5f));

    // Each drum: a candidate when its band's flux jumps well above that band's own recent
    // average. Drums spill into each other's bands, so the bands are then weighed against each
    // other: a snare isn't much darker on top than in its own band, and doesn't count when a
    // much stronger kick explains the jump; a hat is anything bright on top that isn't a snare,
    // and with a kick at the same moment it has to stand out clearly, since kicks spill up there. A short gap
    // stops one hit counting twice.
    std::array<float, numDrums> bandFlux {}, strength {};
    for (int d = 0; d < numDrums; ++d)
    {
        bandFlux[(size_t) d] = drumBins[(size_t) d] > 0 ? drumFlux[(size_t) d] / (float) drumBins[(size_t) d] : 0.0f;
        const auto bandThreshold = drumFluxMean[(size_t) d] * (1.6f + 3.0f * (1.0f - sens)) + 0.015f;
        strength[(size_t) d] = bandFlux[(size_t) d] / bandThreshold;
    }

    const auto isSnare = strength[snare] > 1.0f && strength[snare] > 0.5f * strength[kick] && bandFlux[hat] < 1.25f * bandFlux[snare];
    const bool candidate[numDrums] {
        strength[kick] > 1.0f,
        isSnare,
        strength[hat] > (strength[kick] > 1.0f ? 2.0f : 1.0f) && ! isSnare && bandFlux[hat] >= 0.9f * bandFlux[snare],
    };

    auto hit = [this] (int d, double time)
    {
        drumLastHit[(size_t) d] = time;
        drumEnvelope[(size_t) d] = 1.0f;
        drumTimeOut[(size_t) d].store (time);
    };

    // A snare under a kick is often only clear a moment after it starts, while its bright
    // noise already looks like a hat. So a hat waits one analysis step, and is dropped if a
    // snare turns up meanwhile.
    if (pendingHat > 0.0 && (isSnare || now - pendingHat > 30.0))
        pendingHat = 0.0;
    else if (pendingHat > 0.0 && now > pendingHat)
    {
        hit (hat, pendingHat);
        pendingHat = 0.0;
    }

    constexpr float minGapMs[numDrums] { 110.0f, 110.0f, 55.0f };
    for (int d = 0; d < numDrums; ++d)
    {
        if (candidate[d] && now - drumLastHit[(size_t) d] > minGapMs[d] && level > 0.05f)
        {
            if (d == hat)
            {
                if (pendingHat <= 0.0)
                    pendingHat = now;
            }
            else
            {
                hit (d, now);
            }
        }

        auto& mean = drumFluxMean[(size_t) d];
        mean += (bandFlux[(size_t) d] - mean) * (1.0f - std::exp (-dt / 0.4f));
    }

    lowTarget  = bandToUnit (low);
    midTarget  = bandToUnit (mid);
    highTarget = bandToUnit (high);

    // --- Brightness (spectral centroid on a log scale, 200 Hz .. 8 kHz)
    brightnessTarget = 0.0f;
    if (total > 1.0e-4f && level > 0.02f)
    {
        const auto centroid = weighted / total;
        brightnessTarget = juce::jlimit (0.0f, 1.0f, std::log (juce::jmax (1.0f, centroid) / 200.0f) / std::log (8000.0f / 200.0f));
    }
}

// The spectrum only changes when new samples arrive. Between audio blocks the analysis just
// keeps smoothing toward the last results; re-running the FFT on the same samples would waste
// time and read as "no change" (zero flux), dragging the onset threshold down.
void AudioAnalyzer::analyseFrame (float dt, bool newAudio)
{
    using namespace Params;

    if (newAudio)
    {
        analyseSpectrum();
        updateWaveform();
    }

    onsetEnvelope *= std::exp (-dt / 0.15f);
    const auto now = juce::Time::getMillisecondCounterHiRes();

    constexpr float drumDecay[numDrums] { 0.2f, 0.17f, 0.08f };   // seconds; hats are short
    for (int d = 0; d < numDrums; ++d)
    {
        drumEnvelope[(size_t) d] *= std::exp (-dt / drumDecay[d]);
        drumOut[(size_t) d].store (drumEnvelope[(size_t) d], std::memory_order_relaxed);
    }

    // --- Beat / bar ramps: host transport when playing, otherwise a free-running clock.
    double beats;
    int beatsPerBar = 4;
    double bpm = settings.fallbackBpm->load();

    if (transportValid.load() && transportPlaying.load())
    {
        const auto elapsed = (now - transportStamp.load()) * 0.001;
        beats       = transportPpq.load() + elapsed * transportBpm.load() / 60.0;
        beatsPerBar = transportBeatsPerBar.load();
        bpm          = transportBpm.load();
        freeRunBeats = beats;
    }
    else
    {
        freeRunBeats += (double) dt * settings.fallbackBpm->load() / 60.0;
        beats = freeRunBeats;
    }

    const auto beatRamp = (float) (beats - std::floor (beats));
    const auto barPos   = beats / (double) beatsPerBar;
    const auto barRamp  = (float) (barPos - std::floor (barPos));

    // --- Smooth and publish
    smoothed[srcLevel]      = smooth (smoothed[srcLevel],      levelTarget,      dt);
    smoothed[srcLow]        = smooth (smoothed[srcLow],        lowTarget,        dt);
    smoothed[srcMid]        = smooth (smoothed[srcMid],        midTarget,        dt);
    smoothed[srcHigh]       = smooth (smoothed[srcHigh],       highTarget,       dt);
    smoothed[srcBrightness] = smooth (smoothed[srcBrightness], brightnessTarget, dt);
    smoothed[srcOnset]      = onsetEnvelope;   // already shaped: instant attack, fixed decay
    smoothed[srcBeat]       = beatRamp;
    smoothed[srcBar]        = barRamp;

    for (size_t i = 0; i < outputs.size(); ++i)
        outputs[i].store (smoothed[i], std::memory_order_relaxed);

    beatsOut.store (beats);
    beatsStampOut.store (now);
    bpmOut.store (bpm);
    beatsPerBarOut.store (beatsPerBar);
}

// The scope: 1024 samples decimated to 128 points, starting at a rising zero crossing
// (like an oscilloscope trigger) so the shape holds still.
void AudioAnalyzer::updateWaveform()
{
    const auto gain = juce::Decibels::decibelsToGain (settings.gainDb->load());
    constexpr int span = 1024, step = span / waveformSize;
    int start = fftSize - span;

    for (int i = fftSize - span - 1; i > fftSize - span - 512; --i)
    {
        if (history[(size_t) i - 1] < 0.0f && history[(size_t) i] >= 0.0f)
        {
            start = i;
            break;
        }
    }

    for (int i = 0; i < waveformSize; ++i)
        waveform[(size_t) i].store (juce::jlimit (-1.0f, 1.0f, history[(size_t) (start + i * step)] * gain), std::memory_order_relaxed);
}
