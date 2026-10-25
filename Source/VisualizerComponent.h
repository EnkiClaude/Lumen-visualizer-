#pragma once

#include <juce_opengl/juce_opengl.h>
#include "PluginProcessor.h"

// GLSL renderer driven by the processor's modulated visual parameters.
//
// Each frame is drawn in two passes, MilkDrop-style:
//   1. Scene pass, into an offscreen buffer: draw the current scene, then blend in the
//      previous frame, slightly zoomed/rotated and faded ("echo" trails).
//   2. Present pass: draw that buffer to the screen with vignette and flash.
// Scene and palette changes crossfade over the Transition time.
//
// Several can exist at once (e.g. the editor view and a pop-out window).
class VisualizerComponent : public juce::Component,
                            private juce::OpenGLRenderer,
                            private juce::Timer
{
public:
    explicit VisualizerComponent (LumenProcessor&);
    ~VisualizerComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    std::function<void()> onDoubleClick;
    std::function<void()> onToggleFullScreen;

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;
    void timerCallback() override;

    void updateTransitions (float dt);
    void ensureTargets (int width, int height);
    void releaseTargets();
    void drawQuad();

    LumenProcessor& processor;
    juce::OpenGLContext context;

    std::unique_ptr<juce::OpenGLShaderProgram> sceneShader, presentShader;
    juce::uint32 vao = 0, vbo = 0;

    // Ping-pong offscreen buffers for the feedback trails
    struct Target { juce::uint32 framebuffer = 0, texture = 0; };
    std::array<Target, 2> targets;
    int targetWidth = 0, targetHeight = 0, currentTarget = 0;

    std::atomic<int> logicalWidth { 1 }, logicalHeight { 1 };

    // Render-thread state
    double lastFrameTime = 0.0;
    float time = 0.0f, angle = 0.0f, hueDrift = 0.0f;
    int sceneFrom = -1, sceneTo = -1, paletteTo = -1;
    float sceneMix = 1.0f, paletteMix = 1.0f;
    std::array<juce::Vector3D<float>, 6> paletteFromStops, paletteShown;

    // Name overlay, shown briefly when the scene or palette changes (message thread)
    int shownScene = -1, shownPalette = -1;
    juce::String overlayText;
    double overlayStart = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualizerComponent)
};
