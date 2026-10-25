// Syphon server for Lumen's output. Compiled with ARC (see CMakeLists.txt).

#define GL_SILENCE_DEPRECATION 1

#import <Cocoa/Cocoa.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl3.h>
#import <Syphon/SyphonOpenGLServer.h>

#include "SyphonOutput.h"

#if ! __has_feature (objc_arc)
 #error "SyphonOutput_mac.mm must be compiled with -fobjc-arc"
#endif

struct SyphonOutput::Impl
{
    SyphonOpenGLServer* server = nil;
    void* context = nullptr;   // the NSOpenGLContext the server was made for
};

SyphonOutput::SyphonOutput() : impl (std::make_unique<Impl>()) {}

SyphonOutput::~SyphonOutput()
{
    stop();
}

bool SyphonOutput::isAvailable()
{
    return true;
}

bool SyphonOutput::update (void* nativeContext, bool enabled, const juce::String& serverName)
{
    if (! enabled || nativeContext == nullptr)
    {
        stop();
        return false;
    }

    if (impl->server != nil && impl->context != nativeContext)
        stop();   // the window's GL context was recreated

    if (impl->server == nil)
    {
        NSOpenGLContext* glContext = (__bridge NSOpenGLContext*) nativeContext;
        NSString* name = [NSString stringWithUTF8String: serverName.toRawUTF8()];
        impl->server = [[SyphonOpenGLServer alloc] initWithName: name context: glContext.CGLContextObj options: nil];
        impl->context = nativeContext;
    }

    return impl->server != nil && impl->server.hasClients;
}

void SyphonOutput::publish (juce::uint32 texture, int width, int height)
{
    if (impl->server == nil)
        return;

    [impl->server publishFrameTexture: (GLuint) texture
                        textureTarget: GL_TEXTURE_2D
                          imageRegion: NSMakeRect (0, 0, width, height)
                    textureDimensions: NSMakeSize (width, height)
                              flipped: NO];
}

void SyphonOutput::stop()
{
    if (impl->server != nil)
        [impl->server stop];

    impl->server = nil;
    impl->context = nullptr;
}
