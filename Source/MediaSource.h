#pragma once

#include "MediaFrame.h"
#include "ModelLoader.h"

// Platform video decoding. macOS uses AVFoundation (MediaDecoders_mac.mm); elsewhere
// open() returns nullptr and only images are supported.
class VideoDecoder
{
public:
    virtual ~VideoDecoder() = default;

    static std::unique_ptr<VideoDecoder> open (const juce::File&, juce::String& error);

    // Any thread. If a newer frame is ready, copies it into `frame` and returns true.
    virtual bool readNewFrame (MediaFrame& frame) = 0;

    // Message thread. 1.0 = normal speed.
    virtual void setRate (float rate) = 0;

    // Any thread. A description of the last playback problem, or empty.
    virtual juce::String getError() const { return {}; }
};

// Cameras (Camera_mac.mm: built-in, USB and an iPhone through Continuity Camera). A camera
// opens as a VideoDecoder that hands over its newest frame. Message thread.
struct CameraInfo { juce::String id, name; };
std::vector<CameraInfo> listCameras();
std::unique_ptr<VideoDecoder> openCamera (const juce::String& id, juce::String& error);

// Platform image decoding with better format support (HEIC, TIFF, WebP and EXIF rotation
// on macOS). Returns false if the platform has no native decoder or it failed.
bool loadImageNatively (const juce::File&, MediaFrame& frame, int maxSize);

//==============================================================================
// The dropped image, video or 3D model, shared by every renderer (editor view, pop-out window).
//
// The renderers call update() each frame to pull the newest video frame, then
// uploadIfChanged() to copy it into their own OpenGL texture when it has changed.
class MediaSource
{
public:
    MediaSource() = default;

    static const juce::StringArray& imageExtensions();
    static const juce::StringArray& videoExtensions();
    static bool isSupported (const juce::File&);

    // Message thread
    bool load (const juce::File& file, juce::String& error);
    bool loadCamera (const CameraInfo&, juce::String& error);
    void clear();
    void setPlaybackRate (float rate);

    // Message thread. Images and models are decoded elsewhere, normally on a background thread;
    // setLoading() shows the file name meanwhile and setLoadError() reports a failure.
    void setModel (std::shared_ptr<const ModelMesh>, const juce::File&);
    void setImage (std::shared_ptr<const MediaFrame>, const juce::File&);

    // Any thread: decode an image file (used for background loading and preloading).
    static std::shared_ptr<const MediaFrame> decodeImage (const juce::File&, juce::String& error);
    void setLoading (const juce::String& fileName);
    void setLoadError (const juce::String& error);
    juce::String getLoadingName() const;

    juce::File getFile() const;
    bool hasMedia() const noexcept { return loaded.load(); }
    bool isVideo() const noexcept  { return video.load(); }
    bool isModel() const noexcept  { return modelLoaded.load(); }
    bool isCamera() const noexcept { return camera.load(); }
    CameraInfo getCamera() const;
    juce::String getDisplayName() const;   // the file's name, or the camera's
    std::shared_ptr<const ModelMesh> getModel() const;
    juce::String getLastError() const;
    juce::Point<int> getSize() const;

    // Changes whenever a different file (or nothing) is shown, but not on each video frame.
    juce::uint32 getLoadCount() const noexcept { return loadCount.load(); }

    // Render threads
    void update();
    template <typename Fn>
    bool uploadIfChanged (juce::uint64& lastFrameId, Fn&& upload)
    {
        if (frameId.load() == lastFrameId)
            return false;

        const juce::ScopedLock sl (lock);
        lastFrameId = frameId.load();
        upload (still != nullptr ? *still : frame);
        return true;
    }

    static constexpr int maxImageSize = 4096;

private:
    juce::CriticalSection lock;
    MediaFrame frame;                          // the current video frame
    std::shared_ptr<const MediaFrame> still;   // or a still image (shared with the clip cache)
    std::unique_ptr<VideoDecoder> decoder;
    std::shared_ptr<const ModelMesh> model;
    juce::File file;
    juce::String lastError, loadingName;
    std::atomic<juce::uint64> frameId { 0 };
    std::atomic<juce::uint32> loadCount { 0 };
    CameraInfo cameraInfo;
    std::atomic<bool> loaded { false }, video { false }, modelLoaded { false }, camera { false };
    float lastRate = 1.0f;

    JUCE_DECLARE_NON_COPYABLE (MediaSource)
};
