#include "ParticleSystem.h"

using namespace juce::gl;

namespace
{
    // Written in legacy GLSL like the rest of Lumen; JUCE translates it for 3.2 core contexts.
    // (Its translation only rewrites texture2D in fragment shaders, so the vertex shaders
    // here use texelFetch, which GLSL 1.50 has.)

    const char* quadVertexShader = R"(
        attribute vec2 position;
        void main()
        {
            gl_Position = vec4 (position, 0.0, 1.0);
        }
    )";

    // Moves every particle one step. One fragment per particle.
    const char* updateFragmentShader = R"(
        uniform sampler2D uState;
        uniform sampler2D uField;      // blurred and mipmapped: r count, gb summed velocity
        uniform vec2  uWorld;          // half the world's size: (aspect, 1)
        uniform float uDt;
        uniform float uTime;
        uniform float uGravity;        // -1 repel .. 1 attract
        uniform float uFlow;
        uniform float uFlowScale;
        uniform float uViscosity;
        uniform float uPush;
        uniform float uLow;
        uniform float uHigh;
        uniform float uOnset;
        uniform float uDensityScale;   // makes the average count 1

        float hash (vec2 p)  { return fract (sin (dot (p, vec2 (12.9898, 78.233))) * 43758.5453); }

        float density (vec2 uv, float lod)  { return textureLod (uField, uv, lod).r * uDensityScale; }

        vec2 gradient (vec2 uv, float lod, float step)
        {
            vec2 e = vec2 (step, 0.0);
            return vec2 (density (uv + e.xy, lod) - density (uv - e.xy, lod),
                         density (uv + e.yx, lod) - density (uv - e.yx, lod));
        }

        // A swirling current with no sources or sinks: the curl of a smooth wavy field.
        vec2 curl (vec2 p, float t)
        {
            float a = p.x * 1.3 + t * 0.7, b = p.y * 1.1 - t * 0.5;
            float c = p.x * 2.7 - p.y * 1.9 + t * 1.1;
            float d = p.x * 0.8 + p.y * 3.1 - t * 0.9;
            float dx = 1.3 * cos (a) * cos (b) + 0.5 * 2.7 * cos (c) + 0.3 * 0.8 * cos (d);
            float dy = -1.1 * sin (a) * sin (b) - 0.5 * 1.9 * cos (c) + 0.3 * 3.1 * cos (d);
            return vec2 (dy, -dx);
        }

        void main()
        {
            vec4 s = texelFetch (uState, ivec2 (gl_FragCoord.xy), 0);
            vec2 p = s.xy;
            vec2 v = s.zw;
            vec2 uv = p / uWorld * 0.5 + 0.5;

            // Gravity: toward where particles are gathered, felt from far away (a coarse
            // level of the field). Pressure: away from crowding close by, rising steeply with
            // the crowd (like a real fluid), so attraction makes swirling blobs, not dots.
            float local = density (uv, 1.0);
            vec2 acc = gradient (uv, 3.5, 8.0 / 128.0) * uGravity * 4.0
                     - gradient (uv, 1.0, 2.0 / 128.0) * (0.4 + local * 0.35);

            // A gentle pull toward the middle keeps the swarm on screen.
            acc -= p * 0.9;

            // Viscosity: drift toward the neighbours' average velocity.
            vec4 around = textureLod (uField, uv, 1.0);
            vec2 average = around.gb / max (around.r, 0.0001);
            v = mix (v, average, clamp (uViscosity * uDt * 8.0, 0.0, 1.0));

            acc += curl (p * uFlowScale, uTime * 0.6) * uFlow * 3.0;

            float strength = length (acc);
            if (strength > 30.0) acc *= 30.0 / strength;   // keeps dense spots from exploding

            // The music: bass breathes the swarm outward, hits kick it, highs make it shimmer.
            float r = max (length (p), 0.0001);
            float kick = uOnset * (0.5 + hash (p * 37.0 + uTime));
            acc += (p / r) * uPush * (uLow * 1.2 + kick * 5.0);
            acc += (vec2 (hash (p * 91.0 + uTime), hash (p * 57.0 - uTime)) - 0.5) * uHigh * uPush * 6.0;

            v += acc * uDt;
            v *= exp (-uDt * 0.5);   // a little friction, so energy doesn't build up forever

            float speed = length (v);
            if (speed > 2.5) v *= 2.5 / speed;

            p += v * uDt;

            // Soft walls at the edges of the screen
            if (abs (p.x) > uWorld.x) { p.x = sign (p.x) * uWorld.x; v.x *= -0.4; }
            if (abs (p.y) > uWorld.y) { p.y = sign (p.y) * uWorld.y; v.y *= -0.4; }

            gl_FragColor = vec4 (p, v);
        }
    )";

    // Counts particles (and sums their velocities) into the field: one point each.
    const char* splatVertexShader = R"(
        uniform sampler2D uState;
        uniform int  uSize;
        uniform vec2 uWorld;
        varying vec2 vVelocity;
        void main()
        {
            vec4 s = texelFetch (uState, ivec2 (gl_VertexID % uSize, gl_VertexID / uSize), 0);
            vVelocity = s.zw;
            gl_Position = vec4 (s.xy / uWorld, 0.0, 1.0);
            gl_PointSize = 1.0;
        }
    )";

    const char* splatFragmentShader = R"(
        varying vec2 vVelocity;
        void main()
        {
            gl_FragColor = vec4 (1.0, vVelocity, 1.0);
        }
    )";

    // Separable blur of the field
    const char* blurFragmentShader = R"(
        uniform sampler2D uImage;
        uniform vec2 uStep;
        void main()
        {
            vec2 uv = gl_FragCoord.xy * abs (uStep.x + uStep.y);
            vec4 sum = texture2D (uImage, uv) * 0.2270;
            sum += (texture2D (uImage, uv + uStep * 1.3846) + texture2D (uImage, uv - uStep * 1.3846)) * 0.3162;
            sum += (texture2D (uImage, uv + uStep * 3.2308) + texture2D (uImage, uv - uStep * 3.2308)) * 0.0703;
            gl_FragColor = sum;
        }
    )";

    // Draws each particle as a soft glowing point, coloured by its speed.
    const char* drawVertexShader = R"(
        uniform sampler2D uState;
        uniform int   uSize;
        uniform vec2  uWorld;
        uniform float uPointSize;
        uniform float uHueOffset;
        uniform vec3  uStops[6];
        varying vec3  vColour;

        vec3 palette (float t)
        {
            t = fract (t) * 6.0;
            int i = int (t);
            int j = i < 5 ? i + 1 : 0;
            return mix (uStops[i], uStops[j], fract (t));
        }

        void main()
        {
            int id = gl_VertexID;
            vec4 s = texelFetch (uState, ivec2 (id % uSize, id / uSize), 0);
            float speed = length (s.zw);
            float tint = fract (float (id) * 0.61803) * 0.12;   // a little variety between particles
            vColour = palette (speed * 0.35 + tint + uHueOffset) * (0.55 + min (speed, 1.5) * 0.6);
            gl_Position = vec4 (s.xy / uWorld, 0.0, 1.0);
            gl_PointSize = uPointSize;
        }
    )";

    const char* drawFragmentShader = R"(
        uniform float uIntensity;
        varying vec3 vColour;
        void main()
        {
            vec2 d = gl_PointCoord * 2.0 - 1.0;
            float glow = exp (-dot (d, d) * 3.0);
            gl_FragColor = vec4 (vColour * glow * uIntensity, 1.0);
        }
    )";

    std::unique_ptr<juce::OpenGLShaderProgram> buildProgram (juce::OpenGLContext& context, const char* vertex, const char* fragment,
                                                             juce::String& error)
    {
        auto program = std::make_unique<juce::OpenGLShaderProgram> (context);

        if (! program->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (vertex))
            || ! program->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (fragment)))
        {
            error << program->getLastError() << "\n";
            return {};
        }

        glBindAttribLocation (program->getProgramID(), 0, "position");

        if (! program->link())
        {
            error << "link: " << program->getLastError() << "\n";
            return {};
        }

        return program;
    }
}

//==============================================================================
bool ParticleSystem::build (juce::OpenGLContext& context)
{
    if (updateShader != nullptr)
        return true;

    if (buildFailed)
        return false;

    error.clear();
    updateShader = buildProgram (context, quadVertexShader, updateFragmentShader, error);
    splatShader  = buildProgram (context, splatVertexShader, splatFragmentShader, error);
    blurShader   = buildProgram (context, quadVertexShader, blurFragmentShader, error);
    drawShader   = buildProgram (context, drawVertexShader, drawFragmentShader, error);

    if (updateShader == nullptr || splatShader == nullptr || blurShader == nullptr || drawShader == nullptr)
    {
        buildFailed = true;   // don't retry every frame
        updateShader.reset();
        return false;
    }

    const GLfloat quad[] { -1.0f, -1.0f,  1.0f, -1.0f,  -1.0f, 1.0f,  1.0f, 1.0f };
    glGenVertexArrays (1, &quadVao);
    glBindVertexArray (quadVao);
    glGenBuffers (1, &quadVbo);
    glBindBuffer (GL_ARRAY_BUFFER, quadVbo);
    glBufferData (GL_ARRAY_BUFFER, sizeof (quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray (0);
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glGenVertexArrays (1, &emptyVao);   // points read everything from textures
    glBindVertexArray (0);

    field     = makeTarget (fieldSize, fieldSize, GL_RGBA32F, Filter::linear);
    fieldTemp = makeTarget (fieldSize, fieldSize, GL_RGBA32F, Filter::linear);
    fieldBlur = makeTarget (fieldSize, fieldSize, GL_RGBA32F, Filter::mipmapped);
    return true;
}

ParticleSystem::Target ParticleSystem::makeTarget (int width, int height, juce::uint32 internalFormat, Filter filter)
{
    const auto mipmapped = filter == Filter::mipmapped;
    const auto smooth = filter != Filter::nearest;
    Target t;
    glGenTextures (1, &t.texture);
    glBindTexture (GL_TEXTURE_2D, t.texture);
    glTexImage2D (GL_TEXTURE_2D, 0, (GLint) internalFormat, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mipmapped ? GL_LINEAR_MIPMAP_LINEAR : (smooth ? GL_LINEAR : GL_NEAREST));
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (mipmapped)
        glGenerateMipmap (GL_TEXTURE_2D);

    glGenFramebuffers (1, &t.framebuffer);
    glBindFramebuffer (GL_FRAMEBUFFER, t.framebuffer);
    glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.texture, 0);
    glClearColor (0.0f, 0.0f, 0.0f, 0.0f);
    glClear (GL_COLOR_BUFFER_BIT);
    return t;
}

void ParticleSystem::deleteTarget (Target& t)
{
    if (t.framebuffer != 0) glDeleteFramebuffers (1, &t.framebuffer);
    if (t.texture != 0)     glDeleteTextures (1, &t.texture);
    t = {};
}

// A fresh swirl of particles in a disc, already turning.
void ParticleSystem::seed (int size)
{
    for (auto& t : state)
        deleteTarget (t);

    std::vector<float> data ((size_t) size * (size_t) size * 4);
    juce::Random random (1234);

    for (size_t i = 0; i < data.size(); i += 4)
    {
        const auto angle = random.nextFloat() * juce::MathConstants<float>::twoPi;
        const auto radius = 0.85f * std::sqrt (random.nextFloat());
        data[i]     = std::cos (angle) * radius;
        data[i + 1] = std::sin (angle) * radius;
        data[i + 2] = -std::sin (angle) * radius * 0.6f;
        data[i + 3] =  std::cos (angle) * radius * 0.6f;
    }

    for (auto& t : state)
    {
        t = makeTarget (size, size, GL_RGBA32F, Filter::nearest);   // exact per-particle values
        glBindTexture (GL_TEXTURE_2D, t.texture);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA32F, size, size, 0, GL_RGBA, GL_FLOAT, data.data());
    }

    stateSize = size;
    current = 0;
}

void ParticleSystem::ensureImage (int width, int height)
{
    if (width == imageWidth && height == imageHeight && image.framebuffer != 0)
        return;

    deleteTarget (image);
    image = makeTarget (width, height, GL_RGBA16F, Filter::linear);
    imageWidth = width;
    imageHeight = height;
}

void ParticleSystem::release()
{
    for (auto& t : state)
        deleteTarget (t);
    for (auto* t : { &field, &fieldTemp, &fieldBlur, &image })
        deleteTarget (*t);

    if (quadVbo != 0)  glDeleteBuffers (1, &quadVbo);
    if (quadVao != 0)  glDeleteVertexArrays (1, &quadVao);
    if (emptyVao != 0) glDeleteVertexArrays (1, &emptyVao);
    quadVbo = quadVao = emptyVao = 0;

    updateShader.reset();
    splatShader.reset();
    blurShader.reset();
    drawShader.reset();
    stateSize = imageWidth = imageHeight = 0;
    buildFailed = false;
}

//==============================================================================
juce::uint32 ParticleSystem::render (juce::OpenGLContext& context, const Settings& settings, int width, int height, float dt)
{
    if (! build (context))
        return 0;

    if (settings.textureSize != stateSize)
        seed (settings.textureSize);
    ensureImage (width, height);

    const auto count = stateSize * stateSize;
    const auto aspect = (float) width / (float) juce::jmax (1, height);
    const auto simDt = juce::jlimit (0.0f, 1.0f / 30.0f, dt) * settings.speed;
    time += simDt;

    auto drawQuad = [this]
    {
        glBindVertexArray (quadVao);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray (0);
    };

    glDisable (GL_DEPTH_TEST);
    glActiveTexture (GL_TEXTURE0);

    // 1. Count the particles into the field.
    glBindFramebuffer (GL_FRAMEBUFFER, field.framebuffer);
    glViewport (0, 0, fieldSize, fieldSize);
    glClearColor (0.0f, 0.0f, 0.0f, 0.0f);
    glClear (GL_COLOR_BUFFER_BIT);
    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE);
    glEnable (GL_PROGRAM_POINT_SIZE);

    splatShader->use();
    glBindTexture (GL_TEXTURE_2D, state[(size_t) current].texture);
    splatShader->setUniform ("uState", 0);
    splatShader->setUniform ("uSize", stateSize);
    splatShader->setUniform ("uWorld", aspect, 1.0f);
    glBindVertexArray (emptyVao);
    glDrawArrays (GL_POINTS, 0, count);
    glBindVertexArray (0);
    glDisable (GL_BLEND);

    // 2. Blur it both ways, then make mipmaps for the long-range pull.
    blurShader->use();
    blurShader->setUniform ("uImage", 0);
    glBindFramebuffer (GL_FRAMEBUFFER, fieldTemp.framebuffer);
    glBindTexture (GL_TEXTURE_2D, field.texture);
    blurShader->setUniform ("uStep", 1.0f / fieldSize, 0.0f);
    drawQuad();
    glBindFramebuffer (GL_FRAMEBUFFER, fieldBlur.framebuffer);
    glBindTexture (GL_TEXTURE_2D, fieldTemp.texture);
    blurShader->setUniform ("uStep", 0.0f, 1.0f / fieldSize);
    drawQuad();
    glBindTexture (GL_TEXTURE_2D, fieldBlur.texture);
    glGenerateMipmap (GL_TEXTURE_2D);

    // 3. Move every particle.
    const auto next = 1 - current;
    glBindFramebuffer (GL_FRAMEBUFFER, state[(size_t) next].framebuffer);
    glViewport (0, 0, stateSize, stateSize);
    updateShader->use();
    glActiveTexture (GL_TEXTURE1);
    glBindTexture (GL_TEXTURE_2D, fieldBlur.texture);
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, state[(size_t) current].texture);
    updateShader->setUniform ("uState", 0);
    updateShader->setUniform ("uField", 1);
    updateShader->setUniform ("uWorld", aspect, 1.0f);
    updateShader->setUniform ("uDt", simDt);
    updateShader->setUniform ("uTime", time);
    updateShader->setUniform ("uGravity", settings.gravity);
    updateShader->setUniform ("uFlow", settings.flow);
    updateShader->setUniform ("uFlowScale", 1.0f + settings.complexity * 3.0f);
    updateShader->setUniform ("uViscosity", settings.viscosity);
    updateShader->setUniform ("uPush", settings.push);
    updateShader->setUniform ("uLow", settings.low);
    updateShader->setUniform ("uHigh", settings.high);
    updateShader->setUniform ("uOnset", settings.onset);
    updateShader->setUniform ("uDensityScale", (float) (fieldSize * fieldSize) / (float) count);
    drawQuad();
    current = next;

    // 4. Draw them as glowing points.
    glBindFramebuffer (GL_FRAMEBUFFER, image.framebuffer);
    glViewport (0, 0, width, height);
    glClearColor (0.0f, 0.0f, 0.0f, 0.0f);
    glClear (GL_COLOR_BUFFER_BIT);
    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE);

    // Point size follows the picture's height; brightness per particle falls as their
    // number rises, so the overall glow stays about the same at any count.
    // With less detail only some are drawn, so none jump when the rest come back. They're in no
    // particular order in the texture, so the first few are as good a sample as any.
    const auto drawn = juce::jlimit (1, count, juce::roundToInt ((float) count * settings.detail));
    const auto pointSize = (1.5f + settings.size * 9.0f) * (float) height / 720.0f;
    const auto intensity = 0.5f * std::sqrt (65536.0f / (float) drawn) * juce::jlimit (0.15f, 1.5f, 4.0f / pointSize);

    drawShader->use();
    glBindTexture (GL_TEXTURE_2D, state[(size_t) current].texture);
    drawShader->setUniform ("uState", 0);
    drawShader->setUniform ("uSize", stateSize);
    drawShader->setUniform ("uWorld", aspect, 1.0f);
    drawShader->setUniform ("uPointSize", juce::jmax (1.0f, pointSize));
    drawShader->setUniform ("uHueOffset", settings.hueOffset);
    drawShader->setUniform ("uIntensity", intensity);
    if (settings.paletteStops != nullptr)
        glUniform3fv (glGetUniformLocation (drawShader->getProgramID(), "uStops"), 6, settings.paletteStops);
    glBindVertexArray (emptyVao);
    glDrawArrays (GL_POINTS, 0, drawn);
    glBindVertexArray (0);

    glDisable (GL_BLEND);
    glDisable (GL_PROGRAM_POINT_SIZE);
    glBindTexture (GL_TEXTURE_2D, 0);
    return image.texture;
}
