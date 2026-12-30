#include "CellCulture.h"

using namespace juce::gl;

namespace
{
    // Each behaviour's feed rate F and kill rate k: points on Pearson's map of Gray-Scott
    // patterns where blobs act like dividing cells, coral, worms and so on.
    struct Behaviour { float feed, kill; };
    constexpr Behaviour behaviours[]
    {
        { 0.0367f, 0.0649f },   // Dividing Cells: blobs grow, then pinch in two (mitosis)
        { 0.0545f, 0.0620f },   // Coral: branching growth that fills the dish
        { 0.0780f, 0.0610f },   // Worms: long bodies that crawl and coil
        { 0.0300f, 0.0620f },   // Colonies: round cells that hold their ground and crowd
        { 0.0250f, 0.0600f },   // Pulses: cells that throb, swell and burst into new ones
        { 0.0290f, 0.0570f },   // Maze: membranes folding into a labyrinth
    };

    // Legacy GLSL like the rest of Lumen; JUCE translates it for 3.2 core contexts.
    const char* quadVertexShader = R"(
        attribute vec2 position;
        void main()
        {
            gl_Position = vec4 (position, 0.0, 1.0);
        }
    )";

    // One step of the reaction-diffusion, for every texel. The Laplacian is the usual 3x3
    // stencil (0.2 for the sides, 0.05 for the corners, -1 for the middle) with Du = 1,
    // Dv = 0.5 and a time step of 1, as in Karl Sims's write-up. The state is first carried
    // along a slow swirling current (the curl of a moving field, so it neither piles up nor
    // thins out), then new cells are dropped in where asked.
    const char* updateFragmentShader = R"(
        uniform sampler2D uState;
        uniform float uTexel;        // 1 / grid size
        uniform float uFeed;
        uniform float uKill;
        uniform float uDrift;        // texels per step
        uniform float uTime;
        uniform float uNoise;
        uniform vec4  uSeeds[8];     // x, y (0..1), radius (0..1), unused
        uniform float uNumSeeds;

        const float TAU = 6.28318531;

        // A swirling current: the curl of a stream function made of a few moving waves.
        vec2 current (vec2 p)
        {
            vec2 q = p * TAU;
            float t = uTime;
            // psi = sin(2x + t)·cos(2y - 0.7t) + 0.5·sin(3x - 2y + 1.3t); current = (dpsi/dy, -dpsi/dx)
            float a = 2.0 * q.x + t, b = 2.0 * q.y - 0.7 * t, c = 3.0 * q.x - 2.0 * q.y + 1.3 * t;
            float dx = 2.0 * cos (a) * cos (b) + 1.5 * cos (c);
            float dy = -2.0 * sin (a) * sin (b) - 1.0 * cos (c);
            return vec2 (dy, -dx) * 0.25;
        }

        vec2 at (vec2 p) { return texture2D (uState, p).rg; }

        float hash (vec2 p) { return fract (sin (dot (p, vec2 (12.9898, 78.233))) * 43758.5453); }

        void main()
        {
            vec2 uv = gl_FragCoord.xy * uTexel;
            vec2 p = uv - current (uv) * uDrift * uTexel;
            float e = uTexel;

            vec2 c = at (p);
            vec2 sides = at (p + vec2 (e, 0.0)) + at (p - vec2 (e, 0.0)) + at (p + vec2 (0.0, e)) + at (p - vec2 (0.0, e));
            vec2 corners = at (p + vec2 (e, e)) + at (p + vec2 (-e, e)) + at (p + vec2 (e, -e)) + at (p + vec2 (-e, -e));
            vec2 laplacian = 0.2 * sides + 0.05 * corners - c;

            float reaction = c.x * c.y * c.y;
            vec2 next = c + vec2 (1.0 * laplacian.x - reaction + uFeed * (1.0 - c.x),
                                  0.5 * laplacian.y + reaction - (uFeed + uKill) * c.y);

            // New cells: a drop of life (V) in a hollow of food (U), soft at the edge.
            for (int i = 0; i < 8; ++i)
            {
                if (float (i) >= uNumSeeds) break;
                vec2 d = abs (uv - uSeeds[i].xy);
                d = min (d, 1.0 - d);   // the dish wraps round
                float inside = smoothstep (uSeeds[i].z, uSeeds[i].z * 0.5, length (d));
                next = mix (next, vec2 (0.5, 0.25 + 0.1 * hash (uv + uTime)), inside);
            }

            next.y += (hash (uv * 731.0 + uTime) - 0.5) * uNoise;   // the highs jostle it
            gl_FragColor = vec4 (clamp (next, 0.0, 1.0), 0.0, 1.0);
        }
    )";

    // The culture down a microscope. V (life) is what's seen: cell bodies where it's present,
    // membranes where it changes fastest (its gradient), nuclei where it peaks.
    const char* drawFragmentShader = R"(
        uniform sampler2D uState;
        uniform float uImageSize;    // the image is one tile of the dish, which wraps
        uniform float uTexel;
        uniform float uStain;        // Params::cellStainNames
        uniform float uGlow;
        uniform float uLow;
        uniform float uHueOffset;
        uniform vec3  uStops[6];

        vec3 palette (float t)
        {
            t = fract (t) * 6.0;
            int i = int (t);
            int j = i < 5 ? i + 1 : 0;
            return mix (uStops[i], uStops[j], fract (t));
        }

        float life (vec2 p) { return texture2D (uState, p).g; }

        void main()
        {
            vec2 p = gl_FragCoord.xy / uImageSize;
            float e = uTexel;

            float v = life (p);
            vec2 gradient = vec2 (life (p + vec2 (e, 0.0)) - life (p - vec2 (e, 0.0)),
                                  life (p + vec2 (0.0, e)) - life (p - vec2 (0.0, e))) * 0.5;
            float slope = length (gradient);

            float body = smoothstep (0.06, 0.2, v);
            float membrane = smoothstep (0.004, 0.03, slope);
            float nucleus = smoothstep (0.3, 0.38, v);
            float glow = 0.4 + uGlow * 1.2;
            vec3 col;

            if (uStain < 0.5)        // Fluorescent: glowing membranes and nuclei on black
            {
                col = palette (uHueOffset + 0.1) * membrane * 1.3
                    + palette (uHueOffset + 0.55) * nucleus * (0.7 + uLow * 0.8)
                    + palette (uHueOffset + 0.3) * body * 0.12;
                col *= glow;
            }
            else if (uStain < 1.5)   // Relief (DIC): lit from one side, as if embossed
            {
                float relief = dot (gradient, vec2 (0.7071)) * 14.0 * glow;
                col = vec3 (0.5, 0.49, 0.47) + relief - nucleus * 0.08 + body * 0.03;
            }
            else if (uStain < 2.5)   // Stained slide (H&E): pink cells, purple nuclei, pale glass
            {
                col = vec3 (0.96, 0.91, 0.93);
                col = mix (col, vec3 (0.9, 0.55, 0.72), body * 0.85);
                col = mix (col, vec3 (0.62, 0.32, 0.55), membrane * 0.6);
                col = mix (col, vec3 (0.33, 0.18, 0.55), nucleus);
                col *= 0.75 + 0.25 * glow;
            }
            else                     // Palette: the amount of life through the palette
                col = palette (uHueOffset + v * 2.2) * smoothstep (0.02, 0.3, v) * glow * 1.2;

            gl_FragColor = vec4 (max (col, 0.0), 1.0);
        }
    )";

    std::unique_ptr<juce::OpenGLShaderProgram> buildProgram (juce::OpenGLContext& context, const char* fragment, juce::String& error)
    {
        auto program = std::make_unique<juce::OpenGLShaderProgram> (context);

        if (! program->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (quadVertexShader))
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
bool CellCulture::build (juce::OpenGLContext& context)
{
    if (updateShader != nullptr)
        return true;

    if (buildFailed)
        return false;

    error.clear();
    updateShader = buildProgram (context, updateFragmentShader, error);
    drawShader   = buildProgram (context, drawFragmentShader, error);

    if (updateShader == nullptr || drawShader == nullptr)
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
    glBindVertexArray (0);
    return true;
}

CellCulture::Target CellCulture::makeTarget (int width, int height, bool precise)
{
    Target t;
    glGenTextures (1, &t.texture);
    glBindTexture (GL_TEXTURE_2D, t.texture);
    // 32-bit floats: food changes by tiny amounts near 1, which half floats would lose. Only
    // two channels, food and life, since every step reads and writes them all.
    glTexImage2D (GL_TEXTURE_2D, 0, (GLint) (precise ? GL_RG32F : GL_RGBA16F), width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    glGenFramebuffers (1, &t.framebuffer);
    glBindFramebuffer (GL_FRAMEBUFFER, t.framebuffer);
    glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.texture, 0);
    glClearColor (0.0f, 0.0f, 0.0f, 0.0f);
    glClear (GL_COLOR_BUFFER_BIT);
    return t;
}

void CellCulture::deleteTarget (Target& t)
{
    if (t.framebuffer != 0) glDeleteFramebuffers (1, &t.framebuffer);
    if (t.texture != 0)     glDeleteTextures (1, &t.texture);
    t = {};
}

// A fresh dish: all food, with a few dozen small colonies scattered about.
void CellCulture::seed()
{
    for (auto& t : state)
        deleteTarget (t);

    std::vector<float> data ((size_t) gridSize * gridSize * 4);
    for (size_t i = 0; i < data.size(); i += 4)
    {
        data[i] = 1.0f;
        data[i + 3] = 1.0f;
    }

    for (int colony = 0; colony < 40; ++colony)
    {
        const auto cx = random.nextInt (gridSize), cy = random.nextInt (gridSize);
        const auto radius = 3 + random.nextInt (6);
        for (int y = -radius; y <= radius; ++y)
            for (int x = -radius; x <= radius; ++x)
            {
                if (x * x + y * y > radius * radius)
                    continue;
                const auto gx = (cx + x + gridSize) % gridSize, gy = (cy + y + gridSize) % gridSize;
                const auto i = ((size_t) gy * gridSize + (size_t) gx) * 4;
                data[i] = 0.5f;
                data[i + 1] = 0.25f + random.nextFloat() * 0.1f;
            }
    }

    for (auto& t : state)
    {
        t = makeTarget (gridSize, gridSize, true);
        glBindTexture (GL_TEXTURE_2D, t.texture);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RG32F, gridSize, gridSize, 0, GL_RGBA, GL_FLOAT, data.data());
    }
    current = 0;
}

void CellCulture::release()
{
    for (auto& t : state)
        deleteTarget (t);
    deleteTarget (image);
    if (quadVbo != 0) glDeleteBuffers (1, &quadVbo);
    if (quadVao != 0) glDeleteVertexArrays (1, &quadVao);
    quadVbo = quadVao = 0;
    updateShader.reset();
    drawShader.reset();
    imageSize = 0;
    lastResetCount = -1;
    buildFailed = false;
}

//==============================================================================
juce::uint32 CellCulture::render (juce::OpenGLContext& context, const Settings& settings, int width, int height, float dt)
{
    if (! build (context))
        return 0;

    if (state[0].framebuffer == 0 || settings.resetCount != lastResetCount)
    {
        seed();
        lastResetCount = settings.resetCount;
    }

    // The image is one whole tile of the dish, drawn about as sharp as it appears on screen
    // (Cell Size: from about 25 cells across the screen's height to about 4). It wraps like
    // the dish, so the scene can tile it to fill the screen at any zoom or turn.
    juce::ignoreUnused (width);
    const auto size = juce::jlimit (256, 1024, juce::roundToInt ((float) height / getScale (settings)));

    if (size != imageSize || image.framebuffer == 0)
    {
        deleteTarget (image);
        image = makeTarget (size, size, false);
        imageSize = size;
    }

    auto drawQuad = [this]
    {
        glBindVertexArray (quadVao);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray (0);
    };

    dt = juce::jlimit (0.0f, 0.1f, dt);
    time += dt;

    // Steps this frame: Growth sets the pace (about 60 to 1500 a second), and the music's
    // level hurries it along. Counted in real time, so the pace is the same at any frame rate.
    const auto audio = settings.audio;
    // Slow frames ask for more steps each, which makes them slower still, so on a busy graphics
    // chip Auto resolution turns the detail down: fewer steps, and slower growth.
    const auto detail = juce::jlimit (0.1f, 1.0f, settings.detail);
    const auto pace = (60.0f + settings.growth * settings.growth * 1400.0f) * detail;
    stepDebt += dt * pace * (1.0f + audio * settings.level * 0.8f);
    const auto steps = juce::jmin (juce::roundToInt (48.0f * detail), (int) stepDebt);
    stepDebt -= (float) steps;
    stepDebt = juce::jmin (stepDebt, 4.0f);

    // Food: the behaviour's feed rate, nudged by Nutrients, and by the bass.
    const auto& behaviour = behaviours[(size_t) juce::jlimit (0, (int) std::size (behaviours) - 1, settings.behaviour)];
    const auto feed = behaviour.feed + (settings.nutrients - 0.5f) * 0.008f + settings.low * audio * 0.003f;

    // New cells: a few on each hit (more with Sound), and a spore every few seconds anyway.
    std::array<GLfloat, 32> seeds {};
    int numSeeds = 0;
    auto addSeed = [&] (float radiusTexels)
    {
        if (numSeeds >= 8) return;
        seeds[(size_t) numSeeds * 4]     = random.nextFloat();
        seeds[(size_t) numSeeds * 4 + 1] = random.nextFloat();
        seeds[(size_t) numSeeds * 4 + 2] = radiusTexels / (float) gridSize;
        ++numSeeds;
    };

    if (settings.newHit && audio > 0.01f)
        for (int i = 0, n = 1 + juce::roundToInt (audio * 3.0f); i < n; ++i)
            addSeed (4.0f + random.nextFloat() * 4.0f + audio * 4.0f);

    untilSpore -= dt;
    if (untilSpore <= 0.0f)
    {
        addSeed (5.0f);
        untilSpore = 2.0f + random.nextFloat() * 3.0f;
    }

    // --- The simulation steps (seeds land on the first)
    updateShader->use();
    updateShader->setUniform ("uState", 0);
    updateShader->setUniform ("uTexel", 1.0f / (float) gridSize);
    updateShader->setUniform ("uFeed", feed);
    updateShader->setUniform ("uKill", behaviour.kill);
    updateShader->setUniform ("uDrift", settings.drift * settings.drift * 0.6f);
    updateShader->setUniform ("uTime", time * 0.15f);
    updateShader->setUniform ("uNoise", settings.high * audio * 0.02f);
    glUniform4fv (glGetUniformLocation (updateShader->getProgramID(), "uSeeds"), 8, seeds.data());
    glViewport (0, 0, gridSize, gridSize);
    glActiveTexture (GL_TEXTURE0);

    for (int step = 0; step < steps; ++step)
    {
        const auto next = 1 - current;
        glBindFramebuffer (GL_FRAMEBUFFER, state[(size_t) next].framebuffer);
        glBindTexture (GL_TEXTURE_2D, state[(size_t) current].texture);
        updateShader->setUniform ("uNumSeeds", step == 0 ? (float) numSeeds : 0.0f);
        drawQuad();
        current = next;
    }

    if (steps == 0 && numSeeds > 0)
        untilSpore = 0.0f;   // no step this frame: the spore waits for the next

    // --- Draw
    glBindFramebuffer (GL_FRAMEBUFFER, image.framebuffer);
    glViewport (0, 0, imageSize, imageSize);
    drawShader->use();
    glBindTexture (GL_TEXTURE_2D, state[(size_t) current].texture);
    drawShader->setUniform ("uState", 0);
    drawShader->setUniform ("uImageSize", (float) imageSize);
    drawShader->setUniform ("uTexel", 1.0f / (float) gridSize);
    drawShader->setUniform ("uStain", (float) settings.stain);
    drawShader->setUniform ("uGlow", settings.glow);
    drawShader->setUniform ("uLow", settings.low);
    drawShader->setUniform ("uHueOffset", settings.hueOffset);
    if (settings.paletteStops != nullptr)
        glUniform3fv (glGetUniformLocation (drawShader->getProgramID(), "uStops"), 6, settings.paletteStops);
    drawQuad();

    glBindTexture (GL_TEXTURE_2D, 0);
    return image.texture;
}
