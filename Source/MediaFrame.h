#pragma once

#include <juce_graphics/juce_graphics.h>

// A decoded picture: tightly packed 8-bit BGRA rows, top row first. Used for images, video
// frames and 3D model textures.
struct MediaFrame
{
    int width = 0, height = 0;
    int quarterTurns = 0;   // clockwise rotation the file asks for (phone videos)
    std::vector<juce::uint8> pixels;
};

// Converts a JUCE image to a MediaFrame, scaling it down to fit maxSize if needed.
inline bool imageToFrame (juce::Image image, MediaFrame& frame, int maxSize)
{
    if (! image.isValid())
        return false;

    if (const auto largest = juce::jmax (image.getWidth(), image.getHeight()); largest > maxSize)
    {
        const auto scale = (double) maxSize / largest;
        image = image.rescaled (juce::jmax (1, juce::roundToInt (image.getWidth() * scale)),
                                juce::jmax (1, juce::roundToInt (image.getHeight() * scale)),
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
