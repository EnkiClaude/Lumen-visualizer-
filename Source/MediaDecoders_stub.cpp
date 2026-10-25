// Non-Apple platforms: no native decoders. Images fall back to JUCE's PNG/JPEG/GIF loader.

#include "MediaSource.h"

std::unique_ptr<VideoDecoder> VideoDecoder::open (const juce::File&, juce::String& error)
{
    error = "Video playback is only available on macOS";
    return nullptr;
}

bool loadImageNatively (const juce::File&, MediaFrame&, int)
{
    return false;
}

#include "ModelLoader.h"

std::shared_ptr<ModelMesh> loadModelNatively (const juce::File& file, juce::String& error)
{
    error = "." + file.getFileExtension().trimCharactersAtStart (".") + " models need macOS";
    return nullptr;
}
