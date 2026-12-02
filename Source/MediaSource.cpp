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
    return imageExtensions().contains (extension) || videoExtensions().contains (extension) || ModelLoader::isModelFile (f);
}

namespace
{
    // JUCE's own decoder (PNG, JPEG, GIF), used where there's no native one.
    bool loadImageWithJuce (const juce::File& file, MediaFrame& frame, int maxSize)
    {
        return imageToFrame (juce::ImageFileFormat::loadFrom (file), frame, maxSize);
    }
}

bool MediaSource::load (const juce::File& newFile, juce::String& error)
{
    const auto extension = newFile.getFileExtension().trimCharactersAtStart (".").toLowerCase();

    if (! newFile.existsAsFile())
        error = "File not found";
    else if (! isSupported (newFile))
        error = "Unsupported file type";

    if (error.isEmpty() && ModelLoader::isModelFile (newFile))
    {
        // Normally models load in the background (LumenProcessor::loadMedia); this is the
        // simple synchronous path.
        auto mesh = ModelLoader::load (newFile, error);
        if (mesh == nullptr)
        {
            setLoadError (error);
            return false;
        }

        setModel (std::move (mesh), newFile);
        return true;
    }

    if (error.isEmpty() && imageExtensions().contains (extension))
    {
        if (auto image = decodeImage (newFile, error))
        {
            setImage (std::move (image), newFile);
            return true;
        }
    }

    std::unique_ptr<VideoDecoder> newDecoder;

    if (error.isEmpty())
        newDecoder = VideoDecoder::open (newFile, error);

    const juce::ScopedLock sl (lock);
    lastError = error;

    if (error.isNotEmpty())
        return false;

    file = newFile;
    decoder = std::move (newDecoder);
    camera = false;
    frame = {};   // filled when the first video frame arrives
    still.reset();
    model.reset();
    loadingName.clear();
    modelLoaded = false;
    video = decoder != nullptr;
    loaded = true;
    ++frameId;
    ++loadCount;

    if (decoder != nullptr)
        decoder->setRate (lastRate);

    return true;
}

bool MediaSource::loadCamera (const CameraInfo& info, juce::String& error)
{
    auto newDecoder = openCamera (info.id, error);

    const juce::ScopedLock sl (lock);
    lastError = error;
    if (newDecoder == nullptr)
        return false;

    file = juce::File();
    cameraInfo = info;
    decoder = std::move (newDecoder);
    frame = {};   // filled when the first picture arrives
    still.reset();
    model.reset();
    loadingName.clear();
    modelLoaded = false;
    video = true;
    camera = true;
    loaded = true;
    ++frameId;
    ++loadCount;
    return true;
}

CameraInfo MediaSource::getCamera() const
{
    const juce::ScopedLock sl (lock);
    return camera.load() ? cameraInfo : CameraInfo {};
}

juce::String MediaSource::getDisplayName() const
{
    const juce::ScopedLock sl (lock);
    return camera.load() ? cameraInfo.name : file.getFileName();
}

void MediaSource::clear()
{
    const juce::ScopedLock sl (lock);
    decoder.reset();
    frame = {};
    still.reset();
    model.reset();
    file = juce::File();
    camera = false;
    lastError.clear();
    loadingName.clear();
    loaded = false;
    video = false;
    modelLoaded = false;
    ++frameId;
    ++loadCount;
}

std::shared_ptr<const MediaFrame> MediaSource::decodeImage (const juce::File& imageFile, juce::String& error)
{
    auto image = std::make_shared<MediaFrame>();

    if (loadImageNatively (imageFile, *image, maxImageSize) || loadImageWithJuce (imageFile, *image, maxImageSize))
        return image;

    error = "Couldn't read this image";
    return nullptr;
}

void MediaSource::setImage (std::shared_ptr<const MediaFrame> image, const juce::File& newFile)
{
    const juce::ScopedLock sl (lock);
    decoder.reset();
    frame = {};
    still = std::move (image);
    camera = false;
    model.reset();
    file = newFile;
    lastError.clear();
    loadingName.clear();
    video = false;
    modelLoaded = false;
    loaded = still != nullptr;
    ++frameId;
    ++loadCount;
}

void MediaSource::setModel (std::shared_ptr<const ModelMesh> newModel, const juce::File& newFile)
{
    const juce::ScopedLock sl (lock);
    decoder.reset();
    frame = {};
    still.reset();
    model = std::move (newModel);
    camera = false;
    file = newFile;
    lastError.clear();
    loadingName.clear();
    video = false;
    modelLoaded = model != nullptr;
    loaded = model != nullptr;
    ++frameId;   // renderers re-upload the mesh when this changes
    ++loadCount;
}

void MediaSource::setLoading (const juce::String& fileName)
{
    const juce::ScopedLock sl (lock);
    loadingName = fileName;
    lastError.clear();
}

void MediaSource::setLoadError (const juce::String& error)
{
    const juce::ScopedLock sl (lock);
    loadingName.clear();
    lastError = error;
}

juce::String MediaSource::getLoadingName() const
{
    const juce::ScopedLock sl (lock);
    return loadingName;
}

std::shared_ptr<const ModelMesh> MediaSource::getModel() const
{
    const juce::ScopedLock sl (lock);
    return model;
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
    const auto& shown = still != nullptr ? *still : frame;
    return shown.quarterTurns % 2 == 0 ? juce::Point<int> { shown.width, shown.height }
                                       : juce::Point<int> { shown.height, shown.width };
}

void MediaSource::update()
{
    // Never block a renderer: if another renderer (or a load) holds the lock, skip a frame.
    const juce::ScopedTryLock sl (lock);

    if (sl.isLocked() && decoder != nullptr && decoder->readNewFrame (frame))
        ++frameId;
}
