// macOS media decoding: AVFoundation for video, ImageIO for images.
// Compiled with ARC (see CMakeLists.txt).

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#import <ImageIO/ImageIO.h>
#import <QuartzCore/QuartzCore.h>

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

    // Plays the file muted and looping; frames are pulled as BGRA pixel buffers.
    class AVFoundationVideoDecoder final : public VideoDecoder
    {
    public:
        AVFoundationVideoDecoder (AVURLAsset* asset, int turns) : quarterTurns (turns)
        {
            NSDictionary* attributes = @{ (id) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA) };
            output = [[AVPlayerItemVideoOutput alloc] initWithPixelBufferAttributes: attributes];

            item = [AVPlayerItem playerItemWithAsset: asset];
            [item addOutput: output];

            player = [AVPlayer playerWithPlayerItem: item];
            player.muted = YES;
            player.actionAtItemEnd = AVPlayerActionAtItemEndNone;

            __weak AVPlayer* weakPlayer = player;
            endObserver = [[NSNotificationCenter defaultCenter] addObserverForName: AVPlayerItemDidPlayToEndTimeNotification
                                                                            object: item
                                                                             queue: [NSOperationQueue mainQueue]
                                                                        usingBlock: ^(NSNotification* note) { juce::ignoreUnused (note); [weakPlayer seekToTime: kCMTimeZero]; }];
            [player play];
        }

        ~AVFoundationVideoDecoder() override
        {
            [[NSNotificationCenter defaultCenter] removeObserver: endObserver];
            [player pause];
            [item removeOutput: output];
        }

        bool readNewFrame (MediaFrame& frame) override
        {
            const auto time = [output itemTimeForHostTime: CACurrentMediaTime()];

            if (! [output hasNewPixelBufferForItemTime: time])
                return false;

            CVPixelBufferRef buffer = [output copyPixelBufferForItemTime: time itemTimeForDisplay: nullptr];
            if (buffer == nullptr)
                return false;

            CVPixelBufferLockBaseAddress (buffer, kCVPixelBufferLock_ReadOnly);

            const auto width  = (int) CVPixelBufferGetWidth (buffer);
            const auto height = (int) CVPixelBufferGetHeight (buffer);
            const auto stride = (size_t) CVPixelBufferGetBytesPerRow (buffer);
            const auto* base  = static_cast<const juce::uint8*> (CVPixelBufferGetBaseAddress (buffer));

            frame.width = width;
            frame.height = height;
            frame.quarterTurns = quarterTurns;
            frame.pixels.resize ((size_t) (width * height * 4));

            for (int y = 0; y < height; ++y)
                std::memcpy (frame.pixels.data() + (size_t) (y * width * 4), base + (size_t) y * stride, (size_t) width * 4);

            CVPixelBufferUnlockBaseAddress (buffer, kCVPixelBufferLock_ReadOnly);
            CVBufferRelease (buffer);
            return true;
        }

        void setRate (float rate) override
        {
            __weak AVPlayer* weakPlayer = player;
            dispatch_async (dispatch_get_main_queue(), ^{ weakPlayer.rate = rate; });
        }

    private:
        AVPlayer* player = nil;
        AVPlayerItem* item = nil;
        AVPlayerItemVideoOutput* output = nil;
        id endObserver = nil;
        int quarterTurns = 0;
    };
}

std::unique_ptr<VideoDecoder> VideoDecoder::open (const juce::File& file, juce::String& error)
{
    @autoreleasepool
    {
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL: toURL (file) options: nil];

       #pragma clang diagnostic push
       #pragma clang diagnostic ignored "-Wdeprecated-declarations"
        NSArray<AVAssetTrack*>* tracks = [asset tracksWithMediaType: AVMediaTypeVideo];
       #pragma clang diagnostic pop

        if (tracks.count == 0)
        {
            error = "No playable video in this file";
            return nullptr;
        }

        return std::make_unique<AVFoundationVideoDecoder> (asset, quarterTurnsFor (tracks.firstObject.preferredTransform));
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
