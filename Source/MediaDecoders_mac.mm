// macOS media decoding: AVFoundation for video, ImageIO for images.
// Compiled with ARC (see CMakeLists.txt).

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#import <ImageIO/ImageIO.h>

#include "MediaSource.h"

#if ! __has_feature (objc_arc)
 #error "MediaDecoders_mac.mm must be compiled with -fobjc-arc"
#endif

namespace
{
    NSURL* toURL (const juce::File& file)
    {
        return [NSURL fileURLWithPath: [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()]];
    }

    // Phone videos are stored sideways with a rotation flag; turn it into clockwise quarter turns.
    int quarterTurnsFor (CGAffineTransform transform)
    {
        const auto degrees = std::atan2 (transform.b, transform.a) * 180.0 / M_PI;
        return ((int) std::lround (degrees / 90.0) % 4 + 4) % 4;
    }

    // Decodes the video track with AVAssetReader on its own thread and paces the frames
    // with its own clock, so playback doesn't depend on AVPlayer or the app's run loop.
    // At the end of the file it starts a new reader, which loops the clip.
    class AssetReaderVideoDecoder final : public VideoDecoder,
                                          private juce::Thread
    {
    public:
        AssetReaderVideoDecoder (AVURLAsset* assetIn, AVAssetTrack* trackIn, int turns)
            : juce::Thread ("Lumen Video"), asset (assetIn), track (trackIn), quarterTurns (turns)
        {
            startThread();
        }

        ~AssetReaderVideoDecoder() override
        {
            stopThread (2000);
        }

        bool readNewFrame (MediaFrame& frame) override
        {
            const juce::ScopedLock sl (frameLock);

            if (! hasNewFrame)
                return false;

            std::swap (frame.pixels, latest.pixels);   // the decoder reuses the old buffer
            frame.width = latest.width;
            frame.height = latest.height;
            frame.quarterTurns = quarterTurns;
            hasNewFrame = false;
            return true;
        }

        void setRate (float newRate) override
        {
            rate.store (juce::jlimit (0.05f, 8.0f, newRate));
        }

        juce::String getError() const override
        {
            const juce::ScopedLock sl (frameLock);
            return error;
        }

    private:
        void run() override
        {
            while (! threadShouldExit())
            {
                if (! playOnce())
                    wait (1000);   // couldn't start a reader: retry slowly rather than spin
            }
        }

        // Plays the clip from start to end. Returns false if the reader couldn't start.
        bool playOnce()
        {
            @autoreleasepool
            {
                NSError* readerError = nil;
                AVAssetReader* reader = [AVAssetReader assetReaderWithAsset: asset error: &readerError];

                if (reader == nil)
                    return fail (readerError);

                // Big videos (4K phone footage) are decoded straight to a smaller size: copying,
                // uploading and drawing a quarter of the pixels each frame looks the same on screen.
                // If the decoder won't scale this file, it plays at its own size instead.
                NSMutableDictionary* settings = [NSMutableDictionary dictionaryWithObject: @(kCVPixelFormatType_32BGRA)
                                                                                   forKey: (id) kCVPixelBufferPixelFormatTypeKey];
                if (! scalingFailed)
                    if (const auto size = decodeSize(); size.x > 0)
                    {
                        settings[(id) kCVPixelBufferWidthKey]  = @(size.x);
                        settings[(id) kCVPixelBufferHeightKey] = @(size.y);
                    }

                AVAssetReaderTrackOutput* output = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack: track
                                                                                               outputSettings: settings];
                output.alwaysCopiesSampleData = NO;

                const auto scaled = settings.count > 1;

                if (! [reader canAddOutput: output])
                {
                    if (scaled) { scalingFailed = true; return true; }   // try again at full size
                    return fail (nil);
                }

                [reader addOutput: output];

                if (! [reader startReading])
                {
                    if (scaled) { scalingFailed = true; return true; }
                    return fail (reader.error);
                }

                bool first = true;
                double clock = 0.0;   // position in the clip, in seconds
                auto lastTick = juce::Time::getMillisecondCounterHiRes();

                while (! threadShouldExit())
                {
                    @autoreleasepool
                    {
                        CMSampleBufferRef sample = [output copyNextSampleBuffer];

                        if (sample == nullptr)
                            break;   // end of the clip (or a decode error): loop

                        const auto presentationTime = CMTimeGetSeconds (CMSampleBufferGetPresentationTimeStamp (sample));

                        if (first)
                        {
                            clock = presentationTime;   // clips don't always start at zero
                            lastTick = juce::Time::getMillisecondCounterHiRes();
                            first = false;
                        }

                        // Wait until the clock reaches this frame.
                        while (! threadShouldExit())
                        {
                            const auto now = juce::Time::getMillisecondCounterHiRes();
                            clock += (now - lastTick) * 0.001 * rate.load();
                            lastTick = now;

                            if (clock >= presentationTime)
                                break;

                            const auto msToWait = (presentationTime - clock) * 1000.0 / rate.load();
                            wait (juce::jlimit (1, 20, (int) msToWait));
                        }

                        // Show the frame unless we've fallen well behind (fast playback): then skip it.
                        if (clock - presentationTime < 0.2)
                            if (auto image = CMSampleBufferGetImageBuffer (sample))
                                publish (image);

                        CFRelease (sample);
                    }
                }

                // Not a single frame at the smaller size: play this file at its own size instead.
                if (first && scaled && reader.status == AVAssetReaderStatusFailed)
                    scalingFailed = true;

                [reader cancelReading];
                return true;
            }
        }

        // The size to decode at: the shorter side at most maxShortSide, or {0, 0} for the
        // video's own size.
        juce::Point<int> decodeSize() const
        {
           #pragma clang diagnostic push
           #pragma clang diagnostic ignored "-Wdeprecated-declarations"
            const auto natural = track.naturalSize;
           #pragma clang diagnostic pop

            const auto shortSide = juce::jmin (natural.width, natural.height);
            if (shortSide <= maxShortSide)
                return {};

            const auto scale = maxShortSide / shortSide;
            auto even = [] (double v) { return juce::jmax (2, (int) std::lround (v / 2.0) * 2); };
            return { even (natural.width * scale), even (natural.height * scale) };
        }

        static constexpr double maxShortSide = 1440.0;   // 4K becomes 2560 x 1440

        void publish (CVImageBufferRef image)
        {
            CVPixelBufferLockBaseAddress (image, kCVPixelBufferLock_ReadOnly);

            const auto width  = (int) CVPixelBufferGetWidth (image);
            const auto height = (int) CVPixelBufferGetHeight (image);
            const auto stride = (size_t) CVPixelBufferGetBytesPerRow (image);
            const auto* base  = static_cast<const juce::uint8*> (CVPixelBufferGetBaseAddress (image));

            if (base != nullptr)
            {
                // Copy outside the lock, then swap in.
                const auto rowBytes = (size_t) width * 4;
                backBuffer.resize (rowBytes * (size_t) height);

                if (stride == rowBytes)
                    std::memcpy (backBuffer.data(), base, rowBytes * (size_t) height);
                else
                    for (int y = 0; y < height; ++y)
                        std::memcpy (backBuffer.data() + (size_t) y * rowBytes, base + (size_t) y * stride, rowBytes);

                const juce::ScopedLock sl (frameLock);
                std::swap (backBuffer, latest.pixels);
                latest.width = width;
                latest.height = height;
                hasNewFrame = true;
                error.clear();
            }

            CVPixelBufferUnlockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
        }

        bool fail (NSError* nsError)
        {
            const juce::ScopedLock sl (frameLock);
            error = nsError != nil ? juce::String::fromUTF8 (nsError.localizedDescription.UTF8String)
                                   : juce::String ("Couldn't decode this video");
            return false;
        }

        AVURLAsset* asset = nil;
        AVAssetTrack* track = nil;
        const int quarterTurns;
        std::atomic<float> rate { 1.0f };
        bool scalingFailed = false;   // decoder thread only

        juce::CriticalSection frameLock;
        MediaFrame latest;
        std::vector<juce::uint8> backBuffer;
        bool hasNewFrame = false;
        juce::String error;
    };
}

std::unique_ptr<VideoDecoder> VideoDecoder::open (const juce::File& file, juce::String& error)
{
    @autoreleasepool
    {
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL: toURL (file) options: nil];

       #pragma clang diagnostic push
       #pragma clang diagnostic ignored "-Wdeprecated-declarations"
        AVAssetTrack* track = [asset tracksWithMediaType: AVMediaTypeVideo].firstObject;
       #pragma clang diagnostic pop

        if (track == nil)
        {
            error = "No playable video in this file";
            return nullptr;
        }

        return std::make_unique<AssetReaderVideoDecoder> (asset, track, quarterTurnsFor (track.preferredTransform));
    }
}

bool loadImageNatively (const juce::File& file, MediaFrame& frame, int maxSize)
{
    @autoreleasepool
    {
        CGImageSourceRef source = CGImageSourceCreateWithURL ((__bridge CFURLRef) toURL (file), nullptr);
        if (source == nullptr)
            return false;

        // A "thumbnail" lets ImageIO downscale large photos and apply their EXIF rotation.
        NSDictionary* options = @{ (id) kCGImageSourceCreateThumbnailFromImageAlways: @YES,
                                   (id) kCGImageSourceCreateThumbnailWithTransform: @YES,
                                   (id) kCGImageSourceThumbnailMaxPixelSize: @(maxSize) };
        CGImageRef image = CGImageSourceCreateThumbnailAtIndex (source, 0, (__bridge CFDictionaryRef) options);
        CFRelease (source);

        if (image == nullptr)
            return false;

        const auto width  = (int) CGImageGetWidth (image);
        const auto height = (int) CGImageGetHeight (image);
        frame.pixels.assign ((size_t) (width * height * 4), 0);

        CGColorSpaceRef colourSpace = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
        CGContextRef context = CGBitmapContextCreate (frame.pixels.data(), (size_t) width, (size_t) height, 8, (size_t) width * 4,
                                                      colourSpace, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);   // BGRA
        CGColorSpaceRelease (colourSpace);

        if (context == nullptr)
        {
            CGImageRelease (image);
            return false;
        }

        CGContextDrawImage (context, CGRectMake (0, 0, width, height), image);
        CGContextRelease (context);
        CGImageRelease (image);

        frame.width = width;
        frame.height = height;
        frame.quarterTurns = 0;
        return true;
    }
}
