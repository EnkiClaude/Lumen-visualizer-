#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "Parameters.h"

// Turns incoming audio into smoothed 0..1 cues (level, bands, onsets, brightness, beat ramps),
// plus separate kick, snare and hat hits.
//
// The audio thread only copies samples into a lock-free FIFO; FFT and smoothing run on
// this class's own background thread, so analysis never costs audio-thread time.
class AudioAnalyzer : private juce::Thread
{
public:
    struct Settings
    {
        std::atomic<float>* gainDb      = nullptr;
        std::atomic<float>* attackMs    = nullptr;
        std::atomic<float>* releaseMs   = nullptr;
        std::atomic<float>* sensitivity = nullptr;
        std::atomic<float>* fallbackBpm = nullptr;
    };

    explicit AudioAnalyzer (Settings);
    ~AudioAnalyzer() override;

    void prepare (double sampleRate);

    // Audio thread: real-time safe.
    void pushSamples (const juce::AudioBuffer<float>& buffer);
    void setTransport (bool hostIsPlaying, double ppqPosition, double bpm, int beatsPerBar);
    void clearTransport();

    // Any thread.
    float getSource (int source) const noexcept;

    // Recent waveform, -1..1, aligned to a rising zero crossing so it doesn't jitter.
    static constexpr int waveformSize = 128;
    void getWaveform (float* dest) const noexcept;

    // The spectrum in bands spaced evenly in pitch (30 Hz to 16 kHz), 0..1, gently smoothed:
    // for shaders (ISF audioFFT inputs).
    static constexpr int spectrumSize = 64;
    void getSpectrum (float* dest) const noexcept
    {
        for (int i = 0; i < spectrumSize; ++i)
            dest[i] = spectrumOut[(size_t) i].load (std::memory_order_relaxed);
    }

    // Running beat count (host transport or free-running clock) and the time signature.
    double getBeats() const noexcept { return beatsOut.load(); }
    int getBeatsPerBar() const noexcept { return beatsPerBarOut.load(); }

    // The beat count right now, between analysis frames, for smooth tempo-synced motion.
    double getBeatsNow() const noexcept
    {
        const auto elapsed = (juce::Time::getMillisecondCounterHiRes() - beatsStampOut.load()) * 0.001;
        return beatsOut.load() + juce::jlimit (0.0, 0.25, elapsed) * bpmOut.load() / 60.0;
    }

    double getBpm() const noexcept { return bpmOut.load(); }

    // In a host whose transport is stopped (Live not playing). False in the standalone app.
    bool isHostStopped() const noexcept { return transportValid.load() && ! transportPlaying.load(); }

    // When the last onset (hit) was detected, on the Time::getMillisecondCounterHiRes() clock.
    double getLastOnsetTime() const noexcept { return lastOnsetOut.load(); }

    // Drums, found separately: each jumps to 1 on a hit and decays (kick, snare, hat).
    enum Drum { kick, snare, hat, numDrums };
    float getDrum (int drum) const noexcept
    {
        return juce::isPositiveAndBelow (drum, (int) numDrums) ? drumOut[(size_t) drum].load (std::memory_order_relaxed) : 0.0f;
    }
    double getLastDrumTime (int drum) const noexcept
    {
        return juce::isPositiveAndBelow (drum, (int) numDrums) ? drumTimeOut[(size_t) drum].load() : -1.0e9;
    }

    // Pitch (the Cymatics scene): the fundamental of the input in Hz, found with YIN on this
    // class's thread, and how sure it is (0..1). Only worked out while someone wants it.
    // The last pitch is held through silence and noise, so a pattern doesn't reset.
    void setPitchWanted (bool wanted) noexcept { pitchWanted.store (wanted, std::memory_order_relaxed); }
    float getPitchHz() const noexcept          { return pitchHzOut.load (std::memory_order_relaxed); }
    float getPitchConfidence() const noexcept  { return pitchConfidenceOut.load (std::memory_order_relaxed); }

    // The strongest peaks in the spectrum between 60 Hz and 2.5 kHz (overtones, chord notes),
    // loudest first, each a semitone or more from the others: Hz, and loudness relative to
    // the loudest (0 for none). Worked out alongside the pitch.
    static constexpr int numPartials = 4;
    void getPartials (float* hz, float* amplitude) const noexcept
    {
        for (int i = 0; i < numPartials; ++i)
        {
            hz[i] = partialHzOut[(size_t) i].load (std::memory_order_relaxed);
            amplitude[i] = partialAmpOut[(size_t) i].load (std::memory_order_relaxed);
        }
    }

private:
    void run() override;
    void collectPitchSamples (const float* samples, int count);
    void detectPitch();
    void analyseFrame (float dtSeconds, bool newAudio);
    void analyseSpectrum();
    void findPartials();
    void updateWaveform();
    float smooth (float current, float target, float dtSeconds) const noexcept;

    static constexpr int fftOrder = 11;
    static constexpr int fftSize  = 1 << fftOrder;

    Settings settings;

    juce::AbstractFifo fifo { 1 << 15 };
    std::vector<float> fifoData = std::vector<float> ((size_t) (1 << 15));

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> history = std::vector<float> ((size_t) fftSize);   // most recent fftSize samples
    std::vector<float> fftData = std::vector<float> ((size_t) fftSize * 2);
    std::vector<float> previousSpectrum = std::vector<float> ((size_t) fftSize / 2);
    std::vector<float> scratch = std::vector<float> (4096);

    std::atomic<double> sampleRate { 44100.0 };

    // Transport, written by the audio thread.
    std::atomic<bool>   transportValid { false }, transportPlaying { false };
    std::atomic<double> transportPpq { 0.0 }, transportBpm { 120.0 }, transportStamp { 0.0 };
    std::atomic<int>    transportBeatsPerBar { 4 };

    // Analysis-thread state
    float fluxMean = 0.0f, onsetEnvelope = 0.0f;
    float levelTarget = 0.0f, lowTarget = 0.0f, midTarget = 0.0f, highTarget = 0.0f, brightnessTarget = 0.0f;
    double freeRunBeats = 0.0, lastOnsetTime = 0.0, lastSpectrumTime = 0.0;
    std::array<float, Params::numAudioSources> smoothed {};

    std::array<std::atomic<float>, Params::numAudioSources> outputs {};
    std::array<std::atomic<float>, waveformSize> waveform {};
    std::array<std::atomic<float>, spectrumSize> spectrumOut {};
    std::array<float, spectrumSize> spectrumSmoothed {};
    std::atomic<double> beatsOut { 0.0 }, beatsStampOut { 0.0 }, bpmOut { 120.0 }, lastOnsetOut { -1.0e9 };
    std::atomic<int> beatsPerBarOut { 4 };

    // Drum detection: per band, the flux's running average, the last hit and its envelope.
    std::array<float, numDrums> drumFluxMean {}, drumEnvelope {};
    std::array<double, numDrums> drumLastHit { -1.0e9, -1.0e9, -1.0e9 };
    double pendingHat = 0.0;   // a hat waiting one step, in case it's really a snare
    std::array<std::atomic<float>, numDrums> drumOut {};

    // Pitch: the input averaged down to about 16 kHz (plenty for notes up to a few kHz, and
    // a quarter of the work), the latest pitchSize samples kept in order.
    static constexpr int pitchSize = 1024;
    std::atomic<bool> pitchWanted { false };
    std::vector<float> pitchRing = std::vector<float> ((size_t) pitchSize);      // written round and round
    std::vector<float> pitchHistory = std::vector<float> ((size_t) pitchSize);   // the ring in order, oldest first
    int pitchWrite = 0;
    std::vector<float> yinBuffer = std::vector<float> ((size_t) pitchSize / 2);
    float decimateSum = 0.0f;
    int decimateCount = 0, decimateFactor = 3, pitchSamplesSince = 0;
    std::atomic<float> pitchHzOut { 220.0f }, pitchConfidenceOut { 0.0f };
    std::array<std::atomic<float>, numPartials> partialHzOut {}, partialAmpOut {};

    // Partials: the same ~16 kHz signal, a longer stretch (256 ms) in a finer FFT (4 Hz a
    // bin), so notes a few semitones apart, even low ones, show as separate peaks.
    static constexpr int partialOrder = 12, partialSize = 1 << partialOrder;
    juce::dsp::FFT partialFft { partialOrder };
    juce::dsp::WindowingFunction<float> partialWindow { (size_t) partialSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> partialRing = std::vector<float> ((size_t) partialSize);
    std::vector<float> partialData = std::vector<float> ((size_t) partialSize * 2);
    int partialWrite = 0;
    std::array<std::atomic<double>, numDrums> drumTimeOut {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioAnalyzer)
};
