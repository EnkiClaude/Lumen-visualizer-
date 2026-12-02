// macOS camera input: AVFoundation capture (built-in, USB and Continuity Camera on an iPhone).
// Compiled with ARC (see CMakeLists.txt).

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#import <objc/runtime.h>

#include "MediaSource.h"

#if ! __has_feature (objc_arc)
 #error "Camera_mac.mm must be compiled with -fobjc-arc"
#endif

namespace
{
    NSArray<AVCaptureDevice*>* findCameras()
    {
        NSMutableArray<AVCaptureDeviceType>* types = [NSMutableArray arrayWithObject: AVCaptureDeviceTypeBuiltInWideAngleCamera];

        if (@available (macOS 14.0, *))
        {
            [types addObject: AVCaptureDeviceTypeExternal];
            [types addObject: AVCaptureDeviceTypeContinuityCamera];
        }
        else
        {
           #pragma clang diagnostic push
           #pragma clang diagnostic ignored "-Wdeprecated-declarations"
            [types addObject: AVCaptureDeviceTypeExternalUnknown];
           #pragma clang diagnostic pop
        }

        auto* discovery = [AVCaptureDeviceDiscoverySession discoverySessionWithDeviceTypes: types
                                                                                 mediaType: AVMediaTypeVideo
                                                                                  position: AVCaptureDevicePositionUnspecified];
        return discovery.devices;
    }

    juce::String hostName()
    {
        return juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileNameWithoutExtension();
    }

    // The newest frame from AVFoundation's capture queue, handed to the renderers.
    class CameraDecoder final : public VideoDecoder
    {
    public:
        CameraDecoder (AVCaptureDevice* deviceIn) : device (deviceIn)
        {
            queue = dispatch_queue_create ("Lumen Camera", DISPATCH_QUEUE_SERIAL);
        }

        ~CameraDecoder() override
        {
            if (session != nil)
            {
                [output setSampleBufferDelegate: nil queue: nil];
                dispatch_sync (queue, ^{ [session stopRunning]; });   // also waits out a frame being copied
            }
            closed = true;
        }

        // Builds the session and starts it on the capture queue (starting can take a moment).
        bool start (juce::String& error)
        {
            NSError* nsError = nil;
            auto* input = [AVCaptureDeviceInput deviceInputWithDevice: device error: &nsError];
            if (input == nil)
            {
                error = "Couldn't open the camera"
                      + (nsError != nil ? ": " + juce::String (nsError.localizedDescription.UTF8String) : juce::String());
                return false;
            }

            session = [[AVCaptureSession alloc] init];
            [session beginConfiguration];
            if ([session canSetSessionPreset: AVCaptureSessionPreset1280x720])
                session.sessionPreset = AVCaptureSessionPreset1280x720;

            if (! [session canAddInput: input])
            {
                error = "The camera is busy (another app may be using it)";
                return false;
            }
            [session addInput: input];

            output = [[AVCaptureVideoDataOutput alloc] init];
            output.videoSettings = @{ (id) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA) };
            output.alwaysDiscardsLateVideoFrames = YES;

            delegate = [[delegateClass() alloc] init];
            objc_setAssociatedObject (delegate, &ownerKey, [NSValue valueWithPointer: this], OBJC_ASSOCIATION_RETAIN);
            [output setSampleBufferDelegate: (id<AVCaptureVideoDataOutputSampleBufferDelegate>) delegate queue: queue];

            if (! [session canAddOutput: output])
            {
                error = "Couldn't read pictures from the camera";
                return false;
            }
            [session addOutput: output];
            [session commitConfiguration];

            auto* running = session;
            dispatch_async (queue, ^{ [running startRunning]; });
            startedAt = juce::Time::getMillisecondCounterHiRes();
            return true;
        }

        bool readNewFrame (MediaFrame& frame) override
        {
            const juce::ScopedLock sl (frameLock);
            if (! hasNewFrame)
                return false;

            std::swap (frame.pixels, latest.pixels);
            frame.width = latest.width;
            frame.height = latest.height;
            frame.quarterTurns = 0;
            hasNewFrame = false;
            return true;
        }

        void setRate (float) override {}   // live: no speed

        juce::String getError() const override
        {
            const juce::ScopedLock sl (frameLock);
            if (waitingForPermission)
                return "Waiting for permission: allow " + hostName() + " to use the camera";
            if (permissionError.isNotEmpty())
                return permissionError;
            if (session != nil && lastFrameAt == 0.0 && juce::Time::getMillisecondCounterHiRes() - startedAt > 4000.0)
                return "No picture from the camera yet: is another app using it?";
            return {};
        }

        // Asked once: macOS shows its own question, then this starts the camera or reports a no.
        void requestPermissionThenStart()
        {
            {
                const juce::ScopedLock sl (frameLock);
                waitingForPermission = true;
            }

            auto* weakSelf = this;
            auto alive = aliveFlag;
            [AVCaptureDevice requestAccessForMediaType: AVMediaTypeVideo completionHandler: ^(BOOL granted)
            {
                juce::MessageManager::callAsync ([weakSelf, alive, granted]
                {
                    if (! *alive)
                        return;

                    juce::String error;
                    {
                        const juce::ScopedLock sl (weakSelf->frameLock);
                        weakSelf->waitingForPermission = false;
                    }

                    if (! granted)
                        error = "Camera access was turned down. Turn it on for " + hostName()
                              + " in System Settings > Privacy & Security > Camera, then choose the camera again";
                    else
                        weakSelf->start (error);

                    const juce::ScopedLock sl (weakSelf->frameLock);
                    weakSelf->permissionError = error;
                });
            }];
        }

        std::shared_ptr<bool> aliveFlag = std::make_shared<bool> (true);

    private:
        static inline char ownerKey = 0;

        static void didOutput (id self, SEL, id, CMSampleBufferRef sampleBuffer, id)
        {
            auto* value = (NSValue*) objc_getAssociatedObject (self, &ownerKey);
            if (auto* owner = (CameraDecoder*) value.pointerValue)
                owner->copyFrame (sampleBuffer);
        }

        // A delegate class made at run time with a unique name, so two builds of Lumen in one
        // host (say the VST3 and the AU) never clash over an Objective-C class name.
        static Class delegateClass()
        {
            static Class cls = []
            {
                const auto name = "LumenCameraDelegate_" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64());
                Class made = objc_allocateClassPair ([NSObject class], name.toRawUTF8(), 0);
                class_addMethod (made, @selector (captureOutput:didOutputSampleBuffer:fromConnection:), (IMP) didOutput, "v@:@^v@");
                class_addProtocol (made, @protocol (AVCaptureVideoDataOutputSampleBufferDelegate));
                objc_registerClassPair (made);
                return made;
            }();
            return cls;
        }

        void copyFrame (CMSampleBufferRef sampleBuffer)
        {
            if (closed)
                return;

            auto pixelBuffer = CMSampleBufferGetImageBuffer (sampleBuffer);
            if (pixelBuffer == nullptr || CVPixelBufferGetPixelFormatType (pixelBuffer) != kCVPixelFormatType_32BGRA)
                return;

            CVPixelBufferLockBaseAddress (pixelBuffer, kCVPixelBufferLock_ReadOnly);
            const auto width = (int) CVPixelBufferGetWidth (pixelBuffer);
            const auto height = (int) CVPixelBufferGetHeight (pixelBuffer);
            const auto stride = CVPixelBufferGetBytesPerRow (pixelBuffer);
            const auto* base = (const juce::uint8*) CVPixelBufferGetBaseAddress (pixelBuffer);

            {
                const juce::ScopedLock sl (frameLock);
                latest.width = width;
                latest.height = height;
                latest.pixels.resize ((size_t) (width * height * 4));
                for (int y = 0; y < height; ++y)
                    std::memcpy (latest.pixels.data() + (size_t) (y * width * 4), base + (size_t) y * stride, (size_t) width * 4);
                hasNewFrame = true;
                lastFrameAt = juce::Time::getMillisecondCounterHiRes();
            }

            CVPixelBufferUnlockBaseAddress (pixelBuffer, kCVPixelBufferLock_ReadOnly);
        }

        AVCaptureDevice* device = nil;
        AVCaptureSession* session = nil;
        AVCaptureVideoDataOutput* output = nil;
        id delegate = nil;
        dispatch_queue_t queue;

        juce::CriticalSection frameLock;
        MediaFrame latest;
        bool hasNewFrame = false, waitingForPermission = false;
        std::atomic<bool> closed { false };
        juce::String permissionError;
        double startedAt = 0.0, lastFrameAt = 0.0;

    public:
        void markClosed() { *aliveFlag = false; }
    };

    class CameraHandle final : public VideoDecoder
    {
    public:
        explicit CameraHandle (std::unique_ptr<CameraDecoder> d) : decoder (std::move (d)) {}
        ~CameraHandle() override { decoder->markClosed(); }

        bool readNewFrame (MediaFrame& frame) override { return decoder->readNewFrame (frame); }
        void setRate (float) override {}
        juce::String getError() const override         { return decoder->getError(); }

    private:
        std::unique_ptr<CameraDecoder> decoder;
    };
}

std::vector<CameraInfo> listCameras()
{
    std::vector<CameraInfo> cameras;
    for (AVCaptureDevice* device in findCameras())
        cameras.push_back ({ juce::String (device.uniqueID.UTF8String), juce::String (device.localizedName.UTF8String) });
    return cameras;
}

std::unique_ptr<VideoDecoder> openCamera (const juce::String& id, juce::String& error)
{
    // A plug-in can only use the camera if the app it runs in says what for. Without that,
    // macOS would quit the whole app (Live, say) the moment the camera was touched.
    if ([[NSBundle mainBundle] objectForInfoDictionaryKey: @"NSCameraUsageDescription"] == nil)
    {
        error = hostName() + " doesn't let plug-ins use the camera. The standalone Lumen app can";
        return nullptr;
    }

    AVCaptureDevice* device = nil;
    for (AVCaptureDevice* candidate in findCameras())
        if (juce::String (candidate.uniqueID.UTF8String) == id)
            device = candidate;

    if (device == nil)
    {
        error = "That camera isn't connected";
        return nullptr;
    }

    auto decoder = std::make_unique<CameraDecoder> (device);

    switch ([AVCaptureDevice authorizationStatusForMediaType: AVMediaTypeVideo])
    {
        case AVAuthorizationStatusAuthorized:
            if (! decoder->start (error))
                return nullptr;
            break;

        case AVAuthorizationStatusNotDetermined:
            decoder->requestPermissionThenStart();
            break;

        case AVAuthorizationStatusDenied:
        case AVAuthorizationStatusRestricted:
        default:
            error = "Camera access is off for " + hostName()
                  + ". Turn it on in System Settings > Privacy & Security > Camera, then choose the camera again";
            return nullptr;
    }

    return std::make_unique<CameraHandle> (std::move (decoder));
}
