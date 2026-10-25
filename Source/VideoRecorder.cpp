#include <cstring>
#include "VideoRecorder.h"

bool movieWriterAvailable();   // in VideoRecorder_mac.mm / VideoRecorder_stub.cpp

namespace
{
    double now()
    {
        return juce::Time::getMillisecondCounterHiRes() * 0.001;
    }

    // Codecs have size limits (H.264 tops out around 4096 x 2304), so "Window" recordings
    // of a big full-screen window are scaled to fit 4K.
    juce::Point<int> fitForRecording (juce::Point<int> size)
    {
        auto w = (double) juce::jmax (2, size.x), h = (double) juce::jmax (2, size.y);
        const auto scale = juce::jmin (1.0, 3840.0 / w, 2160.0 / h, 3840.0 / h);
        w *= scale;
        h *= scale;
        return { juce::jmax (2, (int) w & ~1), juce::jmax (2, (int) h & ~1) };   // even sizes for the encoder
    }
}

VideoRecorder::VideoRecorder() : juce::Thread ("Lumen recorder")
{
}

VideoRecorder::~VideoRecorder()
{
    stop();
    stopThread (10000);   // let the file finish so it isn't left unplayable
}

bool VideoRecorder::isAvailable()
{
    return movieWriterAvailable();
}

void VideoRecorder::setSettings (const Settings& newSettings)
{
    const juce::ScopedLock sl (settingsLock);
    if (! recording.load())
        settings = newSettings;
}

VideoRecorder::Settings VideoRecorder::getSettings() const
{
    const juce::ScopedLock sl (settingsLock);
    return settings;
}

juce::File VideoRecorder::getFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userMoviesDirectory).getChildFile ("Lumen");
}

juce::File VideoRecorder::getFile() const
{
    const juce::ScopedLock sl (settingsLock);
    return file;
}

juce::String VideoRecorder::getLastError() const
{
    const juce::ScopedLock sl (settingsLock);
    return lastError;
}

bool VideoRecorder::start()
{
    if (recording.load() || isThreadRunning() || ! isAvailable())
        return false;

    const auto folder = getFolder();
    if (! folder.createDirectory())
    {
        const juce::ScopedLock sl (settingsLock);
        lastError = "Can't create " + folder.getFullPathName();
        return false;
    }

    const auto current = getSettings();
    const auto extension = current.codec == proRes ? ".mov" : ".mp4";
    const auto name = "Lumen " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d at %H.%M.%S");

    {
        const juce::ScopedLock sl (settingsLock);
        file = folder.getChildFile (name + extension).getNonexistentSibling();
        lastError.clear();
    }

    {
        const juce::ScopedLock sl (frameLock);
        freeFrames.clear();
        readyFrames.clear();
        for (int i = 0; i < numFrames; ++i)
            freeFrames.push_back (i);
        lastPushedTime = -1.0;
    }

    audioFifo.reset();
    audioSamplesWritten = 0;
    droppedFrames.store (0);
    lockedWidth.store (0);
    lockedHeight.store (0);
    clockRunning.store (false);
    startTime.store (now());
    stopTime.store (0.0);
    audioWanted.store (current.audio);
    recording.store (true);
    startThread();
    return true;
}

void VideoRecorder::stop()
{
    if (! recording.exchange (false))
        return;

    stopTime.store (now());
    workReady.signal();
}

double VideoRecorder::getElapsedSeconds() const
{
    if (! clockRunning.load())
        return 0.0;

    return (recording.load() ? now() : stopTime.load()) - startTime.load();
}

//==============================================================================
void VideoRecorder::prepareAudio (double rate)
{
    if (! recording.load())
        sampleRate.store (rate);
}

void VideoRecorder::pushAudio (const juce::AudioBuffer<float>& buffer)
{
    if (! recording.load() || ! audioWanted.load() || ! clockRunning.load())
        return;

    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = buffer.getNumChannels();
    if (numChannels == 0 || numSamples == 0)
        return;

    const auto* left  = buffer.getReadPointer (0);
    const auto* right = buffer.getReadPointer (juce::jmin (1, numChannels - 1));   // mono plays on both sides

    // Interleave straight into the FIFO. If the writer has fallen 5 s behind, the
    // overflow is lost rather than blocking the audio thread.
    const auto scope = audioFifo.write (juce::jmin (numSamples, audioFifo.getFreeSpace()));
    int source = 0;

    scope.forEach ([&] (int index)
    {
        audioData[(size_t) index * audioChannels]     = left[source];
        audioData[(size_t) index * audioChannels + 1] = right[source];
        ++source;
    });
}

//==============================================================================
std::optional<juce::Point<int>> VideoRecorder::getFrameSize (juce::Point<int> viewSize)
{
    if (! recording.load())
        return std::nullopt;

    if (lockedWidth.load() > 0)
        return juce::Point<int> { lockedWidth.load(), lockedHeight.load() };

    static constexpr juce::Point<int> fixedSizes[] { { 0, 0 }, { 1280, 720 }, { 1920, 1080 }, { 3840, 2160 } };
    const auto index = juce::jlimit (0, (int) std::size (fixedSizes) - 1, getSettings().size);
    const auto size = index == 0 ? fitForRecording (viewSize) : fixedSizes[index];

    // The clock starts with the first frame, so the audio lines up with the picture.
    lockedHeight.store (size.y);
    lockedWidth.store (size.x);
    startTime.store (now());
    clockRunning.store (true);
    return size;
}

double VideoRecorder::getTime() const
{
    return now() - startTime.load();
}

void VideoRecorder::pushFrame (const juce::uint8* bottomUpBgra, int width, int height, double frameTime)
{
    if (! recording.load() || width != lockedWidth.load() || height != lockedHeight.load())
        return;

    int slot = -1;
    {
        const juce::ScopedLock sl (frameLock);
        if (frameTime <= lastPushedTime)
            return;

        if (freeFrames.empty())
        {
            droppedFrames.fetch_add (1);   // the encoder is busy: skip this one
            return;
        }

        slot = freeFrames.back();
        freeFrames.pop_back();
        lastPushedTime = frameTime;
    }

    // OpenGL reads bottom row first; movies want the top row first.
    auto& frame = frames[(size_t) slot];
    const auto rowBytes = (size_t) width * 4;
    frame.pixels.resize (rowBytes * (size_t) height);
    for (int y = 0; y < height; ++y)
        std::memcpy (frame.pixels.data() + (size_t) y * rowBytes, bottomUpBgra + (size_t) (height - 1 - y) * rowBytes, rowBytes);

    frame.width = width;
    frame.height = height;
    frame.time = frameTime;

    {
        const juce::ScopedLock sl (frameLock);
        readyFrames.push_back (slot);
    }
    workReady.signal();
}

//==============================================================================
void VideoRecorder::writeAudioFromFifo (MovieWriter& writer, bool all)
{
    // Small chunks keep the encoder's audio close behind the video.
    constexpr int chunk = 4096;

    while (audioFifo.getNumReady() > 0)
    {
        const auto scope = audioFifo.read (juce::jmin (chunk, audioFifo.getNumReady()));

        if (scope.blockSize1 > 0)
            writer.writeAudio (audioData.data() + (size_t) scope.startIndex1 * audioChannels, scope.blockSize1, audioSamplesWritten);
        audioSamplesWritten += scope.blockSize1;

        if (scope.blockSize2 > 0)
            writer.writeAudio (audioData.data() + (size_t) scope.startIndex2 * audioChannels, scope.blockSize2, audioSamplesWritten);
        audioSamplesWritten += scope.blockSize2;

        if (! all)
            break;
    }
}

void VideoRecorder::run()
{
    auto writer = createMovieWriter();
    bool opened = false;
    juce::String error;

    auto fail = [this] (const juce::String& message)
    {
        recording.store (false);
        stopTime.store (now());
        const juce::ScopedLock sl (settingsLock);
        lastError = message;
    };

    if (writer == nullptr)
    {
        fail ("Recording isn't supported on this system");
        return;
    }

    for (;;)
    {
        const auto stopping = ! recording.load();   // read first, so frames already queued still get written

        std::vector<int> ready;
        {
            const juce::ScopedLock sl (frameLock);
            ready.swap (readyFrames);
        }

        for (auto slot : ready)
        {
            const auto& frame = frames[(size_t) slot];

            if (! opened)
            {
                MovieWriter::Format format;
                format.width = frame.width;
                format.height = frame.height;
                format.codec = getSettings().codec;
                format.sampleRate = audioWanted.load() ? sampleRate.load() : 0.0;
                format.channels = audioChannels;

                if (! writer->open (getFile(), format, error))
                {
                    fail (error.isNotEmpty() ? error : juce::String ("Couldn't start the recording"));
                    return;
                }
                opened = true;
            }

            writer->writeVideo (frame.pixels.data(), frame.width * 4, frame.time);

            const juce::ScopedLock sl (frameLock);
            freeFrames.push_back (slot);
        }

        if (opened && audioWanted.load())
            writeAudioFromFifo (*writer, stopping);

        if (stopping || threadShouldExit())
            break;

        workReady.wait (20);
    }

    if (! opened)
    {
        // Stopped before the first frame arrived (no visuals on screen): nothing to save.
        const juce::ScopedLock sl (settingsLock);
        lastError = "Nothing was recorded. Keep the visuals on screen while recording.";
        return;
    }

    if (! writer->finish (error))
    {
        const juce::ScopedLock sl (settingsLock);
        lastError = error.isNotEmpty() ? error : juce::String ("The recording couldn't be finished");
    }
}
