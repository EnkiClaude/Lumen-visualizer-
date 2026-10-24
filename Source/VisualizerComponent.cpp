#include "VisualizerComponent.h"

using namespace juce::gl;

namespace
{
    // Written in legacy GLSL; OpenGLHelpers translates it for 3.2 core contexts (macOS).
    const char* vertexShader = R"(
        attribute vec2 position;
        void main()
        {
            gl_Position = vec4 (position, 0.0, 1.0);
        }
    )";

    const char* fragmentShader = R"(
        uniform vec2  uResolution;
        uniform float uTime;
        uniform float uAngle;
        uniform float uZoom;
        uniform float uWarp;
        uniform float uSegments;
        uniform float uHue;
        uniform float uSaturation;
        uniform float uBrightness;
        uniform float uFlash;
        uniform float uComplexity;
        uniform float uLow;
        uniform float uMid;
        uniform float uHigh;

        vec3 palette (float t)
        {
            return 0.5 + 0.5 * cos (6.28318 * (t + vec3 (0.0, 0.33, 0.67)));
        }

        void main()
        {
            vec2 uv = (gl_FragCoord.xy - 0.5 * uResolution) / min (uResolution.x, uResolution.y);
            float vignette = 1.0 - 0.6 * dot (uv, uv);

            // Rotate and zoom
            float c = cos (uAngle), s = sin (uAngle);
            vec2 p = mat2 (c, -s, s, c) * uv;
            p *= mix (3.0, 0.4, uZoom);

            // Kaleidoscope fold
            float r = length (p);
            float a = atan (p.y, p.x);
            if (uSegments > 1.5)
            {
                float seg = 6.28318 / uSegments;
                a = mod (a, seg);
                a = abs (a - 0.5 * seg);
            }
            p = r * vec2 (cos (a), sin (a));

            // Domain warp
            p += uWarp * 0.6 * vec2 (sin (p.y * 3.0 + uTime), cos (p.x * 3.0 - uTime * 1.3));

            // Layered interference pattern
            float v = 0.0;
            float amp = 1.0;
            vec2 q = p;
            int octaves = int (1.0 + uComplexity * 5.0);
            for (int i = 0; i < 6; ++i)
            {
                if (i >= octaves) break;
                v += amp * sin (length (q) * 6.0 - uTime * 2.0 + float (i) * 1.7);
                q = mat2 (0.45, -0.89, 0.89, 0.45) * q * 1.6 + vec2 (sin (uTime * 0.3), cos (uTime * 0.21));
                amp *= 0.6;
            }

            float rings = sin (r * 10.0 - uTime * 3.0 - uLow * 6.0);
            vec3 col = palette (v * 0.25 + rings * 0.15 + uHue + uMid * 0.25);
            col *= 0.35 + 0.65 * smoothstep (-1.0, 1.0, v + rings * 0.5);

            // High band adds sparkle on the spokes
            col += uHigh * 0.5 * pow (max (0.0, sin (a * 24.0 + uTime * 5.0)), 12.0);

            float lum = dot (col, vec3 (0.299, 0.587, 0.114));
            col = mix (vec3 (lum), col, uSaturation * 1.5);
            col *= uBrightness * 1.8 * vignette;
            col += uFlash * vec3 (0.9, 0.95, 1.0);

            gl_FragColor = vec4 (col, 1.0);
        }
    )";
}

VisualizerComponent::VisualizerComponent (LumenProcessor& p) : processor (p)
{
    setOpaque (true);

    context.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
    context.setRenderer (this);
    context.setContinuousRepainting (true);
    context.setComponentPaintingEnabled (false);
    context.attachTo (*this);
}

VisualizerComponent::~VisualizerComponent()
{
    context.detach();
}

void VisualizerComponent::resized()
{
    logicalWidth.store  (getWidth());
    logicalHeight.store (getHeight());
}

void VisualizerComponent::mouseDoubleClick (const juce::MouseEvent&)
{
    if (onDoubleClick)
        onDoubleClick();
}

void VisualizerComponent::newOpenGLContextCreated()
{
    shader = std::make_unique<juce::OpenGLShaderProgram> (context);

    if (! shader->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (vertexShader))
        || ! shader->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (fragmentShader))
        || ! shader->link())
    {
        DBG ("Shader error: " << shader->getLastError());
        shader.reset();
        return;
    }

    const GLfloat quad[] { -1.0f, -1.0f,  1.0f, -1.0f,  -1.0f, 1.0f,  1.0f, 1.0f };

    glGenVertexArrays (1, &vao);
    glBindVertexArray (vao);
    glGenBuffers (1, &vbo);
    glBindBuffer (GL_ARRAY_BUFFER, vbo);
    glBufferData (GL_ARRAY_BUFFER, sizeof (quad), quad, GL_STATIC_DRAW);

    const auto position = (GLuint) glGetAttribLocation (shader->getProgramID(), "position");
    glEnableVertexAttribArray (position);
    glVertexAttribPointer (position, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindVertexArray (0);

    lastFrameTime = juce::Time::getMillisecondCounterHiRes();
}

void VisualizerComponent::renderOpenGL()
{
    juce::OpenGLHelpers::clear (juce::Colours::black);

    if (shader == nullptr)
        return;

    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto dt  = (float) juce::jlimit (0.0, 0.1, (now - lastFrameTime) * 0.001);
    lastFrameTime = now;

    using namespace Params;
    const auto v = processor.getModulatedVisuals();

    time  += dt * (0.1f + v[speed] * 2.5f);
    angle += dt * (v[rotation] - 0.5f) * 4.0f;   // 0.5 = still, below = counter-clockwise

    const auto scale  = context.getRenderingScale();   // 2.0 on Retina displays
    const auto width  = juce::jmax (1, juce::roundToInt (scale * logicalWidth.load()));
    const auto height = juce::jmax (1, juce::roundToInt (scale * logicalHeight.load()));
    glViewport (0, 0, width, height);

    shader->use();
    shader->setUniform ("uResolution", (GLfloat) width, (GLfloat) height);
    shader->setUniform ("uTime",       time);
    shader->setUniform ("uAngle",      angle);
    shader->setUniform ("uZoom",       v[zoom]);
    shader->setUniform ("uWarp",       v[warp]);
    shader->setUniform ("uSegments",   std::round (1.0f + v[kaleido] * 11.0f));
    shader->setUniform ("uHue",        v[hue]);
    shader->setUniform ("uSaturation", v[saturation]);
    shader->setUniform ("uBrightness", v[brightness]);
    shader->setUniform ("uFlash",      v[flash]);
    shader->setUniform ("uComplexity", v[complexity]);
    shader->setUniform ("uLow",        processor.analyzer.getSource (srcLow));
    shader->setUniform ("uMid",        processor.analyzer.getSource (srcMid));
    shader->setUniform ("uHigh",       processor.analyzer.getSource (srcHigh));

    glBindVertexArray (vao);
    glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray (0);
}

void VisualizerComponent::openGLContextClosing()
{
    if (vbo != 0) glDeleteBuffers (1, &vbo);
    if (vao != 0) glDeleteVertexArrays (1, &vao);
    vbo = vao = 0;
    shader.reset();
}
