#include "MediaSource.h"

const juce::StringArray& MediaSource::imageExtensions()
{
    static const juce::StringArray extensions { "png", "jpg", "jpeg", "gif", "heic", "heif", "tif", "tiff", "webp", "bmp" };
    return extensions;
}

const juce::StringArray& MediaSource::videoExtensions()
{
    static const juce::StringArray extensions { "mov", "mp4", "m4v" };
    return extensions;
}

bool MediaSource::isSupported (const juce::File& f)
{
    const auto extension = f.getFileExtension().trimCharactersAtStart (".").toLowerCase();
    return imageExtensions().contains (extension) || videoExtensions().contains (extension);
}

namespace
{
    // JUCE's own decoder (PNG, JPEG, GIF), used where there's no native one.
    bool loadImageWithJuce (const juce::File& file, MediaFrame& frame, int maxSize)
    {
        auto image = juce::ImageFileFormat::loadFrom (file);
        if (! image.isValid())
            return false;

        if (const auto largest = juce::jmax (image.getWidth(), image.getHeight()); largest > maxSize)
        {
            const auto scale = (double) maxSize / largest;
            image = image.rescaled (juce::roundToInt (image.getWidth() * scale),
                                    juce::roundToInt (image.getHeight() * scale),
                                    juce::Graphics::highResamplingQuality);
        }

        image = image.convertedToFormat (juce::Image::ARGB);   // B,G,R,A in memory
        const juce::Image::BitmapData data (image, juce::Image::BitmapData::readOnly);

        frame.width = image.getWidth();
        frame.height = image.getHeight();
        frame.quarterTurns = 0;
        frame.pixels.resize ((size_t) (frame.width * frame.height * 4));

        for (int y = 0; y < frame.height; ++y)
            std::memcpy (frame.pixels.data() + (size_t) (y * frame.width * 4), data.getLinePointer (y), (size_t) frame.width * 4);

        return true;
    }
}

bool MediaSource::load (const juce::File& newFile, juce::String& error)
{
    const auto extension = newFile.getFileExtension().trimCharactersAtStart (".").toLowerCase();

    if (! newFile.existsAsFile())
        error = "File not found";
    else if (! isSupported (newFile))
        error = "Unsupported file type";

    std::unique_ptr<VideoDecoder> newDecoder;
    MediaFrame newFrame;

    if (error.isEmpty())
    {
        if (videoExtensions().contains (extension))
            newDecoder = VideoDecoder::open (newFile, error);
        else if (! loadImageNatively (newFile, newFrame, maxImageSize) && ! loadImageWithJuce (newFile, newFrame, maxImageSize))
            error = "Couldn't read this image";
    }

    const juce::ScopedLock sl (lock);
    lastError = error;

    if (error.isNotEmpty())
        return false;

    file = newFile;
    decoder = std::move (newDecoder);
    frame = std::move (newFrame);   // empty for video until the first frame arrives
    video = decoder != nullptr;
    loaded = true;
    ++frameId;

    if (decoder != nullptr)
        decoder->setRate (lastRate);

    return true;
}

void MediaSource::clear()
{
    const juce::ScopedLock sl (lock);
    decoder.reset();
    frame = {};
    file = juce::File();
    lastError.clear();
    loaded = false;
    video = false;
    ++frameId;
}

void MediaSource::setPlaybackRate (float rate)
{
    if (std::abs (rate - lastRate) < 0.01f)
        return;

    lastRate = rate;

    const juce::ScopedLock sl (lock);
    if (decoder != nullptr)
        decoder->setRate (rate);
}

juce::File MediaSource::getFile() const
{
    const juce::ScopedLock sl (lock);
    return file;
}

juce::String MediaSource::getLastError() const
{
    const juce::ScopedLock sl (lock);

    if (lastError.isEmpty() && decoder != nullptr)
        return decoder->getError();

    return lastError;
}

juce::Point<int> MediaSource::getSize() const
{
    const juce::ScopedLock sl (lock);
    return frame.quarterTurns % 2 == 0 ? juce::Point<int> { frame.width, frame.height }
                                       : juce::Point<int> { frame.height, frame.width };
}

void MediaSource::update()
{
    // Never block a renderer: if another renderer (or a load) holds the lock, skip a frame.
    const juce::ScopedTryLock sl (lock);

    if (sl.isLocked() && decoder != nullptr && decoder->readNewFrame (frame))
        ++frameId;
}
