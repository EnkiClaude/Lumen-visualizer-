#pragma once

#include <juce_opengl/juce_opengl.h>
#include "PluginProcessor.h"

// Full-screen-quad GLSL renderer driven by the processor's modulated visual parameters.
// Several can exist at once (e.g. the editor view and a pop-out window).
class VisualizerComponent : public juce::Component,
                            private juce::OpenGLRenderer
{
public:
    explicit VisualizerComponent (LumenProcessor&);
    ~VisualizerComponent() override;

    void resized() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    std::function<void()> onDoubleClick;

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;

    LumenProcessor& processor;
    juce::OpenGLContext context;

    std::unique_ptr<juce::OpenGLShaderProgram> shader;
    juce::uint32 vao = 0, vbo = 0;

    std::atomic<int> logicalWidth { 1 }, logicalHeight { 1 };

    // Render-thread state
    double lastFrameTime = 0.0;
    float time = 0.0f, angle = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualizerComponent)
};
