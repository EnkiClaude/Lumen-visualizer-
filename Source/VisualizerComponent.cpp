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

    const char* sceneFragmentShader = R"(
        uniform vec2  uResolution;
        uniform float uTime;
        uniform float uAngle;
        uniform float uZoom;
        uniform float uWarp;
        uniform float uSegments;
        uniform float uHueOffset;
        uniform float uSaturation;
        uniform float uBrightness;
        uniform float uComplexity;
        uniform float uLow;
        uniform float uMid;
        uniform float uHigh;
        uniform float uLevel;
        uniform float uSceneA;
        uniform float uSceneB;
        uniform float uSceneMix;
        uniform vec3  uStops[6];
        uniform float uWave[128];
        uniform float uWaveAmount;
        uniform sampler2D uPrev;
        uniform float uTrails;
        uniform float uEchoZoom;
        uniform float uEchoTwist;

        const float PI  = 3.14159265;
        const float TAU = 6.28318531;

        vec3 palette (float t)
        {
            t = fract (t) * 6.0;
            int i = int (t);
            int j = i < 5 ? i + 1 : 0;
            return mix (uStops[i], uStops[j], fract (t));
        }

        float waveAt (float x)
        {
            float f = clamp (x, 0.0, 1.0) * 127.0;
            int i = int (f);
            int j = i < 127 ? i + 1 : 127;
            return mix (uWave[i], uWave[j], fract (f));
        }

        // Each scene returns (palette position, intensity).
        vec2 pattern (float id, vec2 p)
        {
            float r = length (p);
            float a = atan (p.y, p.x);

            if (id < 0.5)   // Kaleido Rings
            {
                float v = 0.0, amp = 1.0;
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
                float sparkle = uHigh * 0.5 * pow (max (0.0, sin (a * 24.0 + uTime * 5.0)), 12.0);
                return vec2 (v * 0.15 + rings * 0.1 + uMid * 0.2,
                             0.25 + 0.75 * smoothstep (-1.0, 1.0, v + rings * 0.5) + sparkle);
            }

            if (id < 1.5)   // Tunnel
            {
                float depth = 0.35 / (r + 0.03) + uTime * 1.5;
                float sides = 2.0 + floor (uComplexity * 6.0);
                float pat = sin (depth * 6.0) * sin (a * sides + uTime * 0.5 + depth * 0.5);
                return vec2 (depth * 0.08 + a / TAU + uMid * 0.2,
                             (0.45 + 0.45 * pat) * smoothstep (0.0, 0.25, r) * (0.5 + uLow * 0.5));
            }

            if (id < 2.5)   // Plasma
            {
                float v = sin (p.x * 3.0 + uTime) + sin (p.y * 3.5 - uTime * 1.2)
                        + sin ((p.x + p.y) * 2.5 + uTime * 0.7) + sin (r * 4.0 - uTime * 1.5);
                v += uComplexity * sin (p.x * 9.0 + sin (p.y * 7.0 + uTime) * 1.5);
                return vec2 (v * 0.12 + uMid * 0.3, 0.55 + 0.45 * sin (v * 2.0 + uLow * 3.0));
            }

            if (id < 3.5)   // Starburst
            {
                float n = 5.0 + floor (uComplexity * 14.0);
                float rays = pow (abs (sin (a * n * 0.5 + uTime * 0.7)), 8.0 - uHigh * 6.0);
                float rings = 0.5 + 0.5 * sin (r * 14.0 - uTime * 4.0);
                float glow = 0.08 / (r + 0.05) * (0.5 + uLow);
                return vec2 (r * 0.4 - uTime * 0.05 + rays * 0.2,
                             rays * (1.2 / (1.0 + r * 2.0)) * (0.6 + 0.4 * rings) + glow);
            }

            if (id < 4.5)   // Wave Ring
            {
                float x = abs (a) / PI;
                float radius = 0.45 + waveAt (x) * (0.25 + uLevel * 0.4);
                float d = abs (r - radius);
                return vec2 (x * 0.5 + r * 0.3, smoothstep (0.035, 0.0, d) * 1.4 + 0.0025 / (d + 0.01));
            }

            if (id < 5.5)   // Scope
            {
                float x = p.x * 0.35 + 0.5;
                float w = waveAt (x) * 0.6 * (0.6 + uLevel);
                float d = abs (p.y - w);
                float fade = smoothstep (0.0, 0.1, x) * smoothstep (1.0, 0.9, x);
                return vec2 (x + uTime * 0.05, (smoothstep (0.03, 0.0, d) * 1.4 + 0.002 / (d + 0.01)) * fade);
            }

            // Julia
            vec2 z = p * 2.2;
            vec2 c = vec2 (-0.745 + 0.06 * sin (uTime * 0.2) + uLow * 0.05,
                            0.113 + 0.05 * cos (uTime * 0.17) + uMid * 0.04);
            float maxIterations = 24.0 + uComplexity * 40.0;
            float n = 0.0;
            for (int k = 0; k < 64; ++k)
            {
                if (float (k) >= maxIterations || dot (z, z) > 16.0) break;
                z = vec2 (z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + c;
                n += 1.0;
            }
            if (n >= maxIterations)
                return vec2 (0.0, 0.08);
            float smoothN = n - log2 (log2 (max (dot (z, z), 1.0001))) + 4.0;
            return vec2 (smoothN * 0.03 - uTime * 0.05, 0.3 + 0.7 * sqrt (clamp (smoothN / maxIterations, 0.0, 1.0)));
        }

        vec3 shade (float id, vec2 p)
        {
            vec2 ti = pattern (id, p);
            return palette (ti.x + uHueOffset) * ti.y;
        }

        void main()
        {
            vec2 uv = (gl_FragCoord.xy - 0.5 * uResolution) / min (uResolution.x, uResolution.y);

            // Rotate and zoom
            float c = cos (uAngle), s = sin (uAngle);
            vec2 p = mat2 (c, -s, s, c) * uv * mix (3.0, 0.4, uZoom);

            // Kaleidoscope fold
            if (uSegments > 1.5)
            {
                float seg = TAU / uSegments;
                float a = mod (atan (p.y, p.x), seg);
                a = abs (a - 0.5 * seg);
                p = length (p) * vec2 (cos (a), sin (a));
            }

            // Domain warp
            p += uWarp * 0.6 * vec2 (sin (p.y * 3.0 + uTime), cos (p.x * 3.0 - uTime * 1.3));

            // Scene, crossfading from the previous one during a transition
            vec3 col = shade (uSceneB, p);
            if (uSceneMix < 0.999)
                col = mix (shade (uSceneA, p), col, uSceneMix);

            // Waveform overlay ring
            if (uWaveAmount > 0.01)
            {
                float x = abs (atan (p.y, p.x)) / PI;
                float d = abs (length (p) - (0.7 + waveAt (x) * 0.3));
                col += palette (x + uHueOffset + 0.5) * uWaveAmount * smoothstep (0.02, 0.0, d) * 1.5;
            }

            float lum = dot (col, vec3 (0.299, 0.587, 0.114));
            col = mix (vec3 (lum), col, uSaturation * 1.5);
            col *= uBrightness * 1.8;

            // Echo: last frame, zoomed/twisted/wobbled and faded, behind the new one
            vec2 st = gl_FragCoord.xy / uResolution;
            float aspect = uResolution.x / uResolution.y;
            vec2 q = st - 0.5;
            q.x *= aspect;
            float tw = (uEchoTwist - 0.5) * 0.08;
            q = mat2 (cos (tw), -sin (tw), sin (tw), cos (tw)) * q;
            q *= 1.0 - (uEchoZoom - 0.5) * 0.06;
            q += uWarp * 0.004 * vec2 (sin (st.y * 12.0 + uTime * 2.0), cos (st.x * 12.0 + uTime * 1.7));
            q.x /= aspect;

            vec3 previous = texture2D (uPrev, q + 0.5).rgb;
            previous = max (previous * (uTrails * 0.96) - 0.003, 0.0);

            gl_FragColor = vec4 (max (col, previous), 1.0);
        }
    )";

    const char* presentFragmentShader = R"(
        uniform sampler2D uImage;
        uniform vec2  uResolution;
        uniform float uFlash;

        void main()
        {
            vec2 st = gl_FragCoord.xy / uResolution;
            vec3 col = texture2D (uImage, st).rgb;

            vec2 uv = st - 0.5;
            uv.x *= uResolution.x / uResolution.y;
            col *= 1.0 - 0.5 * dot (uv, uv);
            col = col * (1.0 + uFlash * 1.5) + uFlash * 0.12;   // brighten what's there, plus a little white

            gl_FragColor = vec4 (col, 1.0);
        }
    )";

    juce::Vector3D<float> toVector (juce::Colour c)
    {
        return { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() };
    }

    std::unique_ptr<juce::OpenGLShaderProgram> buildProgram (juce::OpenGLContext& context, const char* fragment)
    {
        auto program = std::make_unique<juce::OpenGLShaderProgram> (context);

        if (! program->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (vertexShader))
            || ! program->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (fragment)))
        {
            DBG ("Shader error: " << program->getLastError());
            return {};
        }

        glBindAttribLocation (program->getProgramID(), 0, "position");   // both programs share the quad

        if (! program->link())
        {
            DBG ("Shader link error: " << program->getLastError());
            return {};
        }

        return program;
    }
}

//==============================================================================
VisualizerComponent::VisualizerComponent (LumenProcessor& p) : processor (p)
{
    setOpaque (false);   // paint() only draws an overlay; OpenGL fills the background
    setWantsKeyboardFocus (true);

    context.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
    context.setRenderer (this);
    context.setContinuousRepainting (true);
    context.setComponentPaintingEnabled (true);   // for the name overlay drawn in paint()
    context.attachTo (*this);

    startTimerHz (15);
}

VisualizerComponent::~VisualizerComponent()
{
    stopTimer();
    context.detach();
}

void VisualizerComponent::resized()
{
    logicalWidth.store  (getWidth());
    logicalHeight.store (getHeight());
}

void VisualizerComponent::mouseDown (const juce::MouseEvent&)
{
    grabKeyboardFocus();
}

void VisualizerComponent::mouseDoubleClick (const juce::MouseEvent&)
{
    if (onDoubleClick)
        onDoubleClick();
}

// MilkDrop-like shortcuts. These work in the pop-out window and the standalone app;
// inside a DAW the host may keep some keys for itself.
bool VisualizerComponent::keyPressed (const juce::KeyPress& key)
{
    const auto code = key.getKeyCode();
    const auto ch   = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());

    if (code == juce::KeyPress::spaceKey || code == juce::KeyPress::rightKey) processor.stepChoice (Params::scene, 1);
    else if (code == juce::KeyPress::leftKey)                                  processor.stepChoice (Params::scene, -1);
    else if (code == juce::KeyPress::upKey   || ch == 'p')                     processor.stepChoice (Params::palette, 1);
    else if (code == juce::KeyPress::downKey)                                  processor.stepChoice (Params::palette, -1);
    else if (ch == 'r')                                                        processor.randomiseLook();
    else if (ch == 'f' && onToggleFullScreen != nullptr)                       onToggleFullScreen();
    else return false;

    return true;
}

//==============================================================================
void VisualizerComponent::timerCallback()
{
    const auto scene   = (int) processor.state.getRawParameterValue (Params::scene)->load();
    const auto palette = (int) processor.state.getRawParameterValue (Params::palette)->load();

    if (scene != shownScene || palette != shownPalette)
    {
        if (shownScene >= 0)   // not on first open
        {
            overlayText  = Params::sceneNames[scene] + "  /  " + Palettes::all[palette].name;
            overlayStart = juce::Time::getMillisecondCounterHiRes();
        }

        shownScene   = scene;
        shownPalette = palette;
    }

    if (overlayText.isNotEmpty())
        repaint();
}

void VisualizerComponent::paint (juce::Graphics& g)
{
    // The OpenGL renderer fills the background; this only draws the name overlay on top.
    if (overlayText.isEmpty())
        return;

    const auto age   = (juce::Time::getMillisecondCounterHiRes() - overlayStart) * 0.001;
    const auto alpha = (float) juce::jlimit (0.0, 1.0, 3.0 - age);

    if (alpha <= 0.0f)
    {
        overlayText.clear();
        return;
    }

    auto area = getLocalBounds().removeFromBottom (44).reduced (12, 8);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.setColour (juce::Colours::black.withAlpha (0.6f * alpha));
    g.drawText (overlayText, area.translated (1, 1), juce::Justification::centredLeft);
    g.setColour (juce::Colours::white.withAlpha (alpha));
    g.drawText (overlayText, area, juce::Justification::centredLeft);
}

//==============================================================================
void VisualizerComponent::newOpenGLContextCreated()
{
    sceneShader   = buildProgram (context, sceneFragmentShader);
    presentShader = buildProgram (context, presentFragmentShader);

    const GLfloat quad[] { -1.0f, -1.0f,  1.0f, -1.0f,  -1.0f, 1.0f,  1.0f, 1.0f };

    glGenVertexArrays (1, &vao);
    glBindVertexArray (vao);
    glGenBuffers (1, &vbo);
    glBindBuffer (GL_ARRAY_BUFFER, vbo);
    glBufferData (GL_ARRAY_BUFFER, sizeof (quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray (0);
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindVertexArray (0);

    lastFrameTime = juce::Time::getMillisecondCounterHiRes();
}

void VisualizerComponent::openGLContextClosing()
{
    releaseTargets();

    if (vbo != 0) glDeleteBuffers (1, &vbo);
    if (vao != 0) glDeleteVertexArrays (1, &vao);
    vbo = vao = 0;

    sceneShader.reset();
    presentShader.reset();
}

void VisualizerComponent::ensureTargets (int width, int height)
{
    if (width == targetWidth && height == targetHeight && targets[0].framebuffer != 0)
        return;

    releaseTargets();
    targetWidth = width;
    targetHeight = height;

    for (auto& target : targets)
    {
        // 16-bit float so long trails fade smoothly instead of leaving 8-bit "ghosts".
        glGenTextures (1, &target.texture);
        glBindTexture (GL_TEXTURE_2D, target.texture);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glGenFramebuffers (1, &target.framebuffer);
        glBindFramebuffer (GL_FRAMEBUFFER, target.framebuffer);
        glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
        glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
        glClear (GL_COLOR_BUFFER_BIT);
    }

    glBindTexture (GL_TEXTURE_2D, 0);
}

void VisualizerComponent::releaseTargets()
{
    for (auto& target : targets)
    {
        if (target.framebuffer != 0) glDeleteFramebuffers (1, &target.framebuffer);
        if (target.texture != 0)     glDeleteTextures (1, &target.texture);
        target = {};
    }

    targetWidth = targetHeight = 0;
}

void VisualizerComponent::drawQuad()
{
    glBindVertexArray (vao);
    glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray (0);
}

//==============================================================================
void VisualizerComponent::updateTransitions (float dt)
{
    const auto scene      = (int) processor.state.getRawParameterValue (Params::scene)->load();
    const auto palette    = juce::jlimit (0, Palettes::numPalettes - 1,
                                          (int) processor.state.getRawParameterValue (Params::palette)->load());
    const auto fadeTime   = processor.state.getRawParameterValue (Params::transition)->load();
    const auto fadeAmount = fadeTime > 0.01f ? dt / fadeTime : 1.0f;

    if (sceneTo < 0)   // first frame: no transition
    {
        sceneFrom = sceneTo = scene;
        paletteTo = palette;
        for (int i = 0; i < Palettes::numStops; ++i)
            paletteShown[(size_t) i] = paletteFromStops[(size_t) i] = toVector (Palettes::stopColour (palette, i));
    }

    if (scene != sceneTo)
    {
        // If a fade is still running, start the new one from whichever scene dominates.
        sceneFrom = sceneMix < 0.5f ? sceneFrom : sceneTo;
        sceneTo   = scene;
        sceneMix  = 0.0f;
    }

    if (palette != paletteTo)
    {
        paletteFromStops = paletteShown;
        paletteTo  = palette;
        paletteMix = 0.0f;
    }

    sceneMix   = juce::jmin (1.0f, sceneMix + fadeAmount);
    paletteMix = juce::jmin (1.0f, paletteMix + fadeAmount);

    const auto t = paletteMix * paletteMix * (3.0f - 2.0f * paletteMix);   // smoothstep
    for (int i = 0; i < Palettes::numStops; ++i)
    {
        const auto& from = paletteFromStops[(size_t) i];
        const auto to = toVector (Palettes::stopColour (paletteTo, i));
        paletteShown[(size_t) i] = from + (to - from) * t;
    }
}

void VisualizerComponent::renderOpenGL()
{
    if (sceneShader == nullptr || presentShader == nullptr)
    {
        juce::OpenGLHelpers::clear (juce::Colours::black);
        return;
    }

    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto dt  = (float) juce::jlimit (0.0, 0.1, (now - lastFrameTime) * 0.001);
    lastFrameTime = now;

    using namespace Params;
    const auto v = processor.getModulatedVisuals();
    auto& analyzer = processor.analyzer;

    time     += dt * (0.1f + v[speed] * 2.5f);
    angle    += dt * (v[rotation] - 0.5f) * 4.0f;   // 0.5 = still, below = counter-clockwise
    hueDrift += dt * v[colourCycle] * v[colourCycle] * 0.5f;
    hueDrift -= std::floor (hueDrift);
    updateTransitions (dt);

    const auto scale  = context.getRenderingScale();   // 2.0 on Retina displays
    const auto width  = juce::jmax (1, juce::roundToInt (scale * logicalWidth.load()));
    const auto height = juce::jmax (1, juce::roundToInt (scale * logicalHeight.load()));

    GLint screenFramebuffer = 0;
    glGetIntegerv (GL_FRAMEBUFFER_BINDING, &screenFramebuffer);
    ensureTargets (width, height);

    const auto& source = targets[(size_t) (1 - currentTarget)];
    const auto& dest   = targets[(size_t) currentTarget];

    // --- Pass 1: scene + echo into the offscreen buffer
    glBindFramebuffer (GL_FRAMEBUFFER, dest.framebuffer);
    glViewport (0, 0, width, height);
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, source.texture);

    sceneShader->use();
    sceneShader->setUniform ("uPrev",       0);
    sceneShader->setUniform ("uResolution", (GLfloat) width, (GLfloat) height);
    sceneShader->setUniform ("uTime",       time);
    sceneShader->setUniform ("uAngle",      angle);
    sceneShader->setUniform ("uZoom",       v[zoom]);
    sceneShader->setUniform ("uWarp",       v[warp]);
    sceneShader->setUniform ("uSegments",   std::round (1.0f + v[kaleido] * 11.0f));
    sceneShader->setUniform ("uHueOffset",  v[hue] + hueDrift);
    sceneShader->setUniform ("uSaturation", v[saturation]);
    sceneShader->setUniform ("uBrightness", v[brightness]);
    sceneShader->setUniform ("uComplexity", v[complexity]);
    sceneShader->setUniform ("uTrails",     v[trails]);
    sceneShader->setUniform ("uEchoZoom",   v[echoZoom]);
    sceneShader->setUniform ("uEchoTwist",  v[echoTwist]);
    sceneShader->setUniform ("uWaveAmount", v[wave]);
    sceneShader->setUniform ("uLow",        analyzer.getSource (srcLow));
    sceneShader->setUniform ("uMid",        analyzer.getSource (srcMid));
    sceneShader->setUniform ("uHigh",       analyzer.getSource (srcHigh));
    sceneShader->setUniform ("uLevel",      analyzer.getSource (srcLevel));
    sceneShader->setUniform ("uSceneA",     (GLfloat) sceneFrom);
    sceneShader->setUniform ("uSceneB",     (GLfloat) sceneTo);
    sceneShader->setUniform ("uSceneMix",   sceneMix);

    std::array<float, AudioAnalyzer::waveformSize> waveform;
    analyzer.getWaveform (waveform.data());
    sceneShader->setUniform ("uWave", waveform.data(), (GLsizei) waveform.size());

    std::array<GLfloat, Palettes::numStops * 3> stops;
    for (size_t i = 0; i < (size_t) Palettes::numStops; ++i)
    {
        stops[i * 3]     = paletteShown[i].x;
        stops[i * 3 + 1] = paletteShown[i].y;
        stops[i * 3 + 2] = paletteShown[i].z;
    }
    glUniform3fv (glGetUniformLocation (sceneShader->getProgramID(), "uStops"), Palettes::numStops, stops.data());

    drawQuad();

    // --- Pass 2: offscreen buffer to the screen
    glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) screenFramebuffer);
    glViewport (0, 0, width, height);
    glBindTexture (GL_TEXTURE_2D, dest.texture);

    presentShader->use();
    presentShader->setUniform ("uImage",      0);
    presentShader->setUniform ("uResolution", (GLfloat) width, (GLfloat) height);
    presentShader->setUniform ("uFlash",      v[flash]);
    drawQuad();

    glBindTexture (GL_TEXTURE_2D, 0);
    currentTarget = 1 - currentTarget;
}
