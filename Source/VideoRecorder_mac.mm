// Movie recording with AVAssetWriter. Compiled with ARC (see CMakeLists.txt).

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

#include <cstring>
#include "VideoRecorder.h"

#if ! __has_feature (objc_arc)
 #error "VideoRecorder_mac.mm must be compiled with -fobjc-arc"
#endif

namespace
{
    juce::String describe (NSError* error, const char* fallback)
    {
        if (error != nil && error.localizedDescription != nil)
            return juce::String (fallback) + ": " + juce::String::fromUTF8 (error.localizedDescription.UTF8String);

        return fallback;
    }

    class AssetMovieWriter : public MovieWriter
    {
    public:
        ~AssetMovieWriter() override
        {
            if (audioFormat != nullptr)
                CFRelease (audioFormat);
        }

        bool open (const juce::File& file, const Format& format, juce::String& error) override
        {
            @autoreleasepool
            {
                NSString* path = [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()];
                if (path == nil)
                {
                    error = "Invalid file name";
                    return false;
                }

                const bool isProRes = format.codec == VideoRecorder::proRes;
                NSError* nsError = nil;
                writer = [[AVAssetWriter alloc] initWithURL: [NSURL fileURLWithPath: path]
                                                   fileType: isProRes ? AVFileTypeQuickTimeMovie : AVFileTypeMPEG4
                                                      error: &nsError];
                if (writer == nil)
                {
                    error = describe (nsError, "Couldn't create the movie file");
                    return false;
                }

                // Video
                NSMutableDictionary* video = [NSMutableDictionary dictionary];
                video[AVVideoWidthKey]  = @(format.width);
                video[AVVideoHeightKey] = @(format.height);

                if (isProRes)
                {
                    video[AVVideoCodecKey] = AVVideoCodecTypeAppleProRes422;
                }
                else
                {
                    const bool hevc = format.codec == VideoRecorder::hevc;
                    video[AVVideoCodecKey] = hevc ? AVVideoCodecTypeHEVC : AVVideoCodecTypeH264;

                    // Generous bit rates: kaleidoscopes, trails and grain are hard to compress.
                    const double bitsPerPixel = hevc ? 0.12 : 0.2;
                    const auto bitRate = (long long) (format.width * format.height * 60.0 * bitsPerPixel);
                    video[AVVideoCompressionPropertiesKey] = @{ AVVideoAverageBitRateKey:          @(bitRate),
                                                                AVVideoExpectedSourceFrameRateKey: @60,
                                                                AVVideoMaxKeyFrameIntervalKey:     @120 };
                }

                if (! [writer canApplyOutputSettings: video forMediaType: AVMediaTypeVideo])
                {
                    error = "This Mac can't encode " + VideoRecorder::codecNames[format.codec]
                          + " at " + juce::String (format.width) + " x " + juce::String (format.height);
                    return false;
                }

                videoInput = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeVideo outputSettings: video];
                videoInput.expectsMediaDataInRealTime = YES;

                NSDictionary* pixelAttributes = @{ (NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
                                                   (NSString*) kCVPixelBufferWidthKey:           @(format.width),
                                                   (NSString*) kCVPixelBufferHeightKey:          @(format.height) };
                adaptor = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput: videoInput
                                                                                           sourcePixelBufferAttributes: pixelAttributes];
                if (! [writer canAddInput: videoInput])
                {
                    error = "Couldn't add a video track";
                    return false;
                }
                [writer addInput: videoInput];

                // Audio: what's passing through Lumen, as 32-bit float stereo in.
                if (format.sampleRate > 0.0)
                {
                    AudioChannelLayout layout {};
                    layout.mChannelLayoutTag = kAudioChannelLayoutTag_Stereo;
                    NSData* layoutData = [NSData dataWithBytes: &layout length: sizeof (layout)];

                    NSDictionary* audio = nil;
                    if (isProRes)
                        audio = @{ AVFormatIDKey:               @(kAudioFormatLinearPCM),
                                   AVSampleRateKey:             @(format.sampleRate),
                                   AVNumberOfChannelsKey:       @2,
                                   AVChannelLayoutKey:          layoutData,
                                   AVLinearPCMBitDepthKey:      @24,
                                   AVLinearPCMIsFloatKey:       @NO,
                                   AVLinearPCMIsBigEndianKey:   @NO,
                                   AVLinearPCMIsNonInterleaved: @NO };
                    else
                        audio = @{ AVFormatIDKey:         @(kAudioFormatMPEG4AAC),
                                   AVSampleRateKey:       @(juce::jmin (48000.0, format.sampleRate)),
                                   AVNumberOfChannelsKey: @2,
                                   AVChannelLayoutKey:    layoutData,
                                   AVEncoderBitRateKey:   @256000 };

                    AudioStreamBasicDescription description {};
                    description.mSampleRate       = format.sampleRate;
                    description.mFormatID         = kAudioFormatLinearPCM;
                    description.mFormatFlags      = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
                    description.mBytesPerPacket   = (UInt32) (sizeof (float) * 2);
                    description.mFramesPerPacket  = 1;
                    description.mBytesPerFrame    = (UInt32) (sizeof (float) * 2);
                    description.mChannelsPerFrame = 2;
                    description.mBitsPerChannel   = 32;

                    const auto status = CMAudioFormatDescriptionCreate (kCFAllocatorDefault, &description, sizeof (layout), &layout,
                                                                        0, nullptr, nullptr, &audioFormat);

                    if (status == noErr && [writer canApplyOutputSettings: audio forMediaType: AVMediaTypeAudio])
                    {
                        audioInput = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeAudio outputSettings: audio];
                        audioInput.expectsMediaDataInRealTime = YES;

                        if ([writer canAddInput: audioInput])
                        {
                            [writer addInput: audioInput];
                            sampleRate = format.sampleRate;
                        }
                        else
                        {
                            audioInput = nil;   // record without sound rather than not at all
                        }
                    }
                }

                if (! [writer startWriting])
                {
                    error = describe (writer.error, "Couldn't start writing the movie");
                    return false;
                }

                [writer startSessionAtSourceTime: kCMTimeZero];
                return true;
            }
        }

        void writeVideo (const juce::uint8* pixels, int strideBytes, double time) override
        {
            @autoreleasepool
            {
                if (writer.status != AVAssetWriterStatusWriting || ! videoInput.readyForMoreMediaData)
                    return;   // the encoder is busy: this frame is skipped

                const auto presentationTime = CMTimeMakeWithSeconds (time, 1000000);
                if (hasVideo && CMTimeCompare (presentationTime, lastVideoTime) <= 0)
                    return;

                CVPixelBufferPoolRef pool = adaptor.pixelBufferPool;
                CVPixelBufferRef buffer = nullptr;
                if (pool == nullptr || CVPixelBufferPoolCreatePixelBuffer (kCFAllocatorDefault, pool, &buffer) != kCVReturnSuccess)
                    return;

                CVPixelBufferLockBaseAddress (buffer, 0);
                auto* dest = static_cast<juce::uint8*> (CVPixelBufferGetBaseAddress (buffer));
                const auto destStride = CVPixelBufferGetBytesPerRow (buffer);
                const auto rows = CVPixelBufferGetHeight (buffer);
                const auto rowBytes = juce::jmin ((size_t) strideBytes, destStride);

                for (size_t y = 0; y < rows; ++y)
                    std::memcpy (dest + y * destStride, pixels + y * (size_t) strideBytes, rowBytes);

                CVPixelBufferUnlockBaseAddress (buffer, 0);

                if ([adaptor appendPixelBuffer: buffer withPresentationTime: presentationTime])
                {
                    lastVideoTime = presentationTime;
                    hasVideo = true;
                }

                CVPixelBufferRelease (buffer);
            }
        }

        void writeAudio (const float* interleaved, int numFrames, juce::int64 firstSample) override
        {
            if (audioInput == nil || audioFormat == nullptr || numFrames <= 0)
                return;

            @autoreleasepool
            {
                if (writer.status != AVAssetWriterStatusWriting || ! audioInput.readyForMoreMediaData)
                    return;

                const auto bytes = (size_t) numFrames * 2 * sizeof (float);
                CMBlockBufferRef block = nullptr;

                if (CMBlockBufferCreateWithMemoryBlock (kCFAllocatorDefault, nullptr, bytes, kCFAllocatorDefault, nullptr,
                                                        0, bytes, kCMBlockBufferAssureMemoryNowFlag, &block) != kCMBlockBufferNoErr)
                    return;

                CMBlockBufferReplaceDataBytes (interleaved, block, 0, bytes);

                CMSampleBufferRef sample = nullptr;
                const auto status = CMAudioSampleBufferCreateReadyWithPacketDescriptions (kCFAllocatorDefault, block, audioFormat,
                                                                                         (CMItemCount) numFrames,
                                                                                         CMTimeMake (firstSample, (int32_t) sampleRate),
                                                                                         nullptr, &sample);
                CFRelease (block);

                if (status == noErr && sample != nullptr)
                {
                    [audioInput appendSampleBuffer: sample];
                    CFRelease (sample);
                }
            }
        }

        bool finish (juce::String& error) override
        {
            @autoreleasepool
            {
                if (writer.status != AVAssetWriterStatusWriting)
                {
                    error = describe (writer.error, "The recording failed");
                    return false;
                }

                [videoInput markAsFinished];
                if (audioInput != nil)
                    [audioInput markAsFinished];

                dispatch_semaphore_t done = dispatch_semaphore_create (0);
                [writer finishWritingWithCompletionHandler: ^{ dispatch_semaphore_signal (done); }];
                dispatch_semaphore_wait (done, dispatch_time (DISPATCH_TIME_NOW, (int64_t) 30 * (int64_t) NSEC_PER_SEC));

                if (writer.status != AVAssetWriterStatusCompleted)
                {
                    error = describe (writer.error, "The movie couldn't be finished");
                    return false;
                }

                return true;
            }
        }

    private:
        AVAssetWriter* writer = nil;
        AVAssetWriterInput* videoInput = nil;
        AVAssetWriterInput* audioInput = nil;
        AVAssetWriterInputPixelBufferAdaptor* adaptor = nil;
        CMAudioFormatDescriptionRef audioFormat = nullptr;
        double sampleRate = 48000.0;
        CMTime lastVideoTime = kCMTimeZero;
        bool hasVideo = false;
    };
}

bool movieWriterAvailable()
{
    return true;
}

std::unique_ptr<MovieWriter> createMovieWriter()
{
    return std::make_unique<AssetMovieWriter>();
}
