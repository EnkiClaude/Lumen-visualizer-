#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_graphics/juce_graphics.h>

// Writes a movie file. macOS: AVAssetWriter (VideoRecorder_mac.mm). Elsewhere there's none,
// so recording is unavailable (VideoRecorder_stub.cpp).
class MovieWriter
{
public:
    virtual ~MovieWriter() = default;

    struct Format
    {
        int width = 0, height = 0;
        int codec = 0;                 // VideoRecorder::Codec
        double sampleRate = 0.0;       // 0 = no audio track
        int channels = 2;
    };

    // Writer thread. Video frames are BGRA, top row first. Times are seconds from the start.
    virtual bool open (const juce::File&, const Format&, juce::String& error) = 0;
    virtual void writeVideo (const juce::uint8* pixels, int strideBytes, double time) = 0;
    virtual void writeAudio (const float* interleaved, int numFrames, juce::int64 firstSample) = 0;
    virtual bool finish (juce::String& error) = 0;
};

std::unique_ptr<MovieWriter> createMovieWriter();   // nullptr where recording isn't supported

// Records the visuals (and the audio passing through Lumen) to a movie file.
//
// The OpenGL thread renders at getFrameSize() while recording and hands each finished
// frame to pushFrame(); the audio thread hands its input to pushAudio(). A writer thread
// encodes both, so neither of those threads ever waits for the encoder. If the encoder
// falls behind, frames are dropped rather than slowing the visuals down.
class VideoRecorder : private juce::Thread
{
public:
    VideoRecorder();
    ~VideoRecorder() override;

    enum Codec { h264, hevc, proRes, numCodecs };
    static inline const juce::StringArray codecNames { "H.264", "HEVC", "ProRes 422" };
    static inline const juce::StringArray sizeNames { "Window", "720p", "1080p", "4K" };

    static bool isAvailable();

    // Message thread
    struct Settings
    {
        int size = 2;          // index into sizeNames
        int codec = h264;
        bool audio = true;
    };
    void setSettings (const Settings&);   // ignored while recording
    Settings getSettings() const;
    juce::File getFolder() const;         // ~/Movies/Lumen

    bool start();
    void stop();
    bool isRecording() const noexcept     { return recording.load(); }
    bool isFinishing() const noexcept     { return isThreadRunning() && ! recording.load(); }
    double getElapsedSeconds() const;
    juce::File getFile() const;           // the current or last recording
    juce::String getLastError() const;
    int getDroppedFrames() const noexcept { return droppedFrames.load(); }
    juce::Point<int> getRecordedSize() const noexcept { return { lockedWidth.load(), lockedHeight.load() }; }

    // Audio thread
    void prepareAudio (double sampleRate);
    void pushAudio (const juce::AudioBuffer<float>&);

    // OpenGL thread. While recording, the size to render at: the chosen size, or the view's
    // own size (made even) for "Window". It stays fixed until the recording stops.
    std::optional<juce::Point<int>> getFrameSize (juce::Point<int> viewSize);
    double getTime() const;                                      // seconds since start()
    void pushFrame (const juce::uint8* bottomUpBgra, int width, int height, double time);

private:
    void run() override;
    void writeAudioFromFifo (MovieWriter&, bool all);

    std::atomic<bool> recording { false }, audioWanted { false }, clockRunning { false };
    std::atomic<double> startTime { 0.0 }, stopTime { 0.0 }, sampleRate { 48000.0 };
    std::atomic<int> lockedWidth { 0 }, lockedHeight { 0 }, droppedFrames { 0 };

    mutable juce::CriticalSection settingsLock;
    Settings settings;
    juce::File file;
    juce::String lastError;

    // Video frames: a small pool, handed from the GL thread to the writer thread.
    struct Frame
    {
        std::vector<juce::uint8> pixels;   // BGRA, top row first
        int width = 0, height = 0;
        double time = 0.0;
    };
    static constexpr int numFrames = 4;
    std::array<Frame, numFrames> frames;
    juce::CriticalSection frameLock;
    std::vector<int> freeFrames, readyFrames;
    double lastPushedTime = -1.0;

    // Audio: interleaved stereo, written by the audio thread.
    static constexpr int audioChannels = 2;
    static constexpr int audioCapacity = 1 << 18;   // frames, about 5 s at 48 kHz
    juce::AbstractFifo audioFifo { audioCapacity };
    std::vector<float> audioData = std::vector<float> ((size_t) audioCapacity * audioChannels);
    juce::int64 audioSamplesWritten = 0;            // writer thread

    juce::WaitableEvent workReady;

    JUCE_DECLARE_NON_COPYABLE (VideoRecorder)
};
