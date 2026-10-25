// Non-Apple platforms: no movie encoder, so recording is unavailable.
//
// Building with -DLUMEN_TEST_RECORDER=1 swaps in a writer that saves the audio as a WAV
// file and every 30th frame as a PNG, which is enough to check the recording pipeline.

#include <cstring>
#include "VideoRecorder.h"

#if LUMEN_TEST_RECORDER
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>

namespace
{
    class TestMovieWriter : public MovieWriter
    {
    public:
        bool open (const juce::File& file, const Format& f, juce::String&) override
        {
            format = f;
            folder = file.withFileExtension ("").getSiblingFile (file.getFileNameWithoutExtension() + " frames");
            folder.createDirectory();

            if (format.sampleRate > 0.0)
            {
                juce::WavAudioFormat wav;
                auto stream = std::make_unique<juce::FileOutputStream> (folder.getChildFile ("audio.wav"));
                writer.reset (wav.createWriterFor (stream.release(), format.sampleRate, 2, 16, {}, 0));
            }
            return true;
        }

        void writeVideo (const juce::uint8* pixels, int stride, double time) override
        {
            log << juce::String (time, 4) << "\n";
            if (frameCount++ % 30 != 0)
                return;

            juce::Image image (juce::Image::ARGB, format.width, format.height, false);
            juce::Image::BitmapData data (image, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < format.height; ++y)
                std::memcpy (data.getLinePointer (y), pixels + (size_t) y * (size_t) stride, (size_t) format.width * 4);

            juce::PNGImageFormat png;
            juce::FileOutputStream out (folder.getChildFile ("frame-" + juce::String (frameCount - 1).paddedLeft ('0', 5) + ".png"));
            png.writeImageToStream (image, out);
        }

        void writeAudio (const float* interleaved, int numFrames, juce::int64 firstSample) override
        {
            if (writer == nullptr)
                return;

            log << "audio " << firstSample << " " << numFrames << "\n";
            juce::AudioBuffer<float> buffer (2, numFrames);
            for (int i = 0; i < numFrames; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, interleaved[i * 2 + ch]);
            writer->writeFromAudioSampleBuffer (buffer, 0, numFrames);
        }

        bool finish (juce::String&) override
        {
            writer.reset();
            folder.getChildFile ("log.txt").replaceWithText (log);
            return true;
        }

    private:
        Format format;
        juce::File folder;
        std::unique_ptr<juce::AudioFormatWriter> writer;
        juce::String log;
        int frameCount = 0;
    };
}

bool movieWriterAvailable()                    { return true; }
std::unique_ptr<MovieWriter> createMovieWriter() { return std::make_unique<TestMovieWriter>(); }

#else

bool movieWriterAvailable()                    { return false; }
std::unique_ptr<MovieWriter> createMovieWriter() { return nullptr; }

#endif
