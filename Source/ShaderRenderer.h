#pragma once

#include <juce_opengl/juce_opengl.h>
#include "CustomShaders.h"

// Draws the custom shader slots for one view, on its OpenGL thread: compiles a slot's shader
// when it changes (once, when it's chosen, never mid-show), keeps its pass buffers (persistent
// ones swap between two, so a pass can read its last frame while drawing the next), sets its
// inputs, blends its picture over the one coming in, and times each slot on the graphics chip
// for Auto quality and the safety cut (see CustomShaders).
//
// A slot whose Mix is at 0 costs nothing: it isn't drawn.
class ShaderRenderer
{
public:
    ShaderRenderer() = default;
    ~ShaderRenderer();

    struct Frame
    {
        juce::uint32 picture = 0;   // the picture so far
        int width = 0, height = 0;
        float dt = 0.0f;
        float low = 0.0f, mid = 0.0f, high = 0.0f, level = 0.0f, onset = 0.0f, beat = 0.0f;
        const float* paletteStops = nullptr;                    // 6 colours, rgb
        const float* waveform = nullptr;   int waveformSize = 0;  // -1..1
        const float* spectrum = nullptr;   int spectrumSize = 0;  // 0..1
        std::array<float, Params::numShaderSlots> mix {};
        std::array<std::array<float, 4>, Params::numShaderSlots> sliders {};
        std::array<int, Params::numShaderSlots> blend {};
        double targetFps = 60.0;
        juce::uint32 quadVao = 0;   // a full-screen quad, attribute 0
        bool followSharedTier = false;   // a preview monitoring the stage: use the stage's Auto choice, so both look alike
    };

    struct Result { juce::uint32 texture = 0, framebuffer = 0; };

    // The picture after the slots (the one coming in if none are drawn). Leaves the
    // framebuffer binding wherever it likes: the caller binds what it needs next.
    Result render (juce::OpenGLContext&, CustomShaders&, const Frame&);
    void release();   // GL thread, before the context goes

    // What Auto has chosen here (0 Low .. 2 High)
    int getAutoTier() const noexcept { return autoTier; }

private:
    struct Buffer
    {
        juce::uint32 framebuffer = 0, texture = 0;
        int width = 0, height = 0;
    };
    static void ensure (Buffer&, int width, int height);
    static void releaseBuffer (Buffer&);

    struct PassTarget
    {
        juce::String name;
        std::array<Buffer, 2> buffers;
        int readable = 0;           // the one holding the latest finished picture
        bool persistent = false;
    };

    struct SlotState
    {
        int version = -1, retries = -1;
        std::shared_ptr<const IsfShader> shader;
        std::unique_ptr<juce::OpenGLShaderProgram> program;
        juce::String error;
        std::vector<PassTarget> targets;
        Buffer output, blended;
        float time = 0.0f;
        int frameIndex = 0;
        float gpuMs = 0.0f;
        int heavyFrames = 0;
        bool tooHeavy = false;
    };

    void prepare (juce::OpenGLContext&, SlotState&, const CustomShaders::Slot&);
    void releaseSlot (SlotState&);
    void drawSlot (SlotState&, const CustomShaders::Slot&, const Frame&, int slot, int tier, int width, int height);
    void updateAudioTextures (const Frame&);
    void collectTimings (CustomShaders&, double targetFps);

    std::array<SlotState, Params::numShaderSlots> slots;
    std::unique_ptr<juce::OpenGLShaderProgram> blendProgram;
    juce::uint32 waveformTexture = 0, spectrumTexture = 0;
    bool audioUploaded = false;

    // Timing: a timestamp before the slots and after each, read back two frames later.
    static constexpr int numTimingFrames = 3;
    std::array<std::array<juce::uint32, Params::numShaderSlots + 1>, numTimingFrames> queries {};
    std::array<bool, numTimingFrames> queryPending {};
    std::array<std::array<bool, Params::numShaderSlots>, numTimingFrames> queryDrew {};
    int queryFrame = 0;
    bool timingWorks = true;

    int autoTier = 2;
    bool followingSharedTier = false;
    double lastTierChange = 0.0;
    float loadAverage = 0.0f;

    JUCE_DECLARE_NON_COPYABLE (ShaderRenderer)
};
