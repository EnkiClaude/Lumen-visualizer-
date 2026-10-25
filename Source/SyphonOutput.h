#pragma once

#include <juce_core/juce_core.h>

// Publishes Lumen's final picture over Syphon, so apps like OBS, Resolume, VDMX and
// MadMapper can use it as a video source. macOS only, and only in builds with Syphon
// (LUMEN_SYPHON); elsewhere this does nothing.
//
// Call from the OpenGL thread with the context active.
class SyphonOutput
{
public:
    SyphonOutput();
    ~SyphonOutput();

    static bool isAvailable();

    // Starts or stops the server to match `enabled`. Returns true if any app is receiving,
    // i.e. whether it's worth rendering and publishing a frame.
    bool update (void* nativeContext, bool enabled, const juce::String& serverName);

    // Sends one frame: an RGBA 2D texture, bottom row first (OpenGL's usual layout).
    void publish (juce::uint32 texture, int width, int height);

    void stop();

private:
   #if JUCE_MAC && LUMEN_SYPHON
    struct Impl;
    std::unique_ptr<Impl> impl;
   #endif

    JUCE_DECLARE_NON_COPYABLE (SyphonOutput)
};

#if ! (JUCE_MAC && LUMEN_SYPHON)
inline SyphonOutput::SyphonOutput() = default;
inline SyphonOutput::~SyphonOutput() = default;
inline bool SyphonOutput::isAvailable()                                       { return false; }
inline bool SyphonOutput::update (void*, bool, const juce::String&)          { return false; }
inline void SyphonOutput::publish (juce::uint32, int, int)                    {}
inline void SyphonOutput::stop()                                              {}
#endif
