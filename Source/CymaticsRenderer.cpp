#include "CymaticsRenderer.h"

using namespace juce::gl;

namespace
{
    // Legacy GLSL like the rest of Lumen; JUCE translates it for 3.2 core contexts.
    const char* quadVertexShader = R"(
        attribute vec2 position;
        void main()
        {
            gl_Position = vec4 (position, 0.0, 1.0);
        }
    )";

    //==========================================================================
    // Pass 1: the surface's height, z, over a square that holds the dish (radius 1).
    //
    // Membrane modes:  z += A · J_m (j_mn · r) · cos (m·θ + φ)
    //   J_m comes from a table (uBessel: one row per order m, J_m sampled over 0..range),
    //   which is both cheaper and more accurate than a polynomial fit at orders up to 12.
    //   j_mn · r reaches j_mn at the rim, J_m's n-th zero, so every mode is still there.
    //
    // Faraday waves:   z += A · Σ_i cos (k · (x·cos θ_i + y·sin θ_i)),  θ_i = π·i / N
    //   N plane waves at evenly spaced angles; standing waves need only half the circle,
    //   since a cosine looks the same both ways. N = 2 squares, 3 hexagons, 4+ quasicrystals.
    //
    // The two are weighed by the Membrane/Faraday crossfade (already in each A), the whole
    // surface "breathes" with uBreath (the slowed-down oscillation), and Edge Damping eases
    // the waves down toward the rim.
    const char* heightFragmentShader = R"(
        uniform sampler2D uBessel;
        uniform float uTableRange;
        uniform float uTableSize;
        uniform float uOrders;
        uniform vec4  uMembrane[8];   // m, j_mn, amplitude, phase
        uniform vec2  uFaraday[8];    // k, amplitude
        uniform float uNumMembrane;
        uniform float uNumFaraday;
        uniform float uSymmetry;
        uniform float uRotation;
        uniform float uBreath;
        uniform float uDamping;
        uniform float uExtent;
        uniform float uSize;

        const float PI = 3.14159265;

        float besselJ (float m, float x)
        {
            float u = (x / uTableRange * (uTableSize - 1.0) + 0.5) / uTableSize;   // texel centres
            return texture2D (uBessel, vec2 (u, (m + 0.5) / uOrders)).r;
        }

        void main()
        {
            vec2 p = (gl_FragCoord.xy / uSize * 2.0 - 1.0) * uExtent;
            float r = length (p);
            if (r > 1.0)
            {
                gl_FragColor = vec4 (0.0, 0.0, 0.0, 1.0);
                return;
            }

            float c = cos (uRotation), s = sin (uRotation);
            vec2 q = mat2 (c, s, -s, c) * p;
            float theta = atan (q.y, q.x);
            float z = 0.0;

            for (int i = 0; i < 8; ++i)
            {
                if (float (i) >= uNumMembrane) break;
                vec4 v = uMembrane[i];
                z += v.z * besselJ (v.x, v.y * r) * cos (v.x * theta + v.w);
            }

            float waves = 0.0;
            for (int i = 0; i < 8; ++i)
            {
                if (float (i) >= uNumFaraday) break;
                vec2 v = uFaraday[i];
                float sum = 0.0;
                for (int j = 0; j < 8; ++j)
                {
                    if (float (j) >= uSymmetry) break;
                    float a = PI * float (j) / uSymmetry;
                    sum += cos (v.x * dot (q, vec2 (cos (a), sin (a))));
                }
                waves += v.y * sum;
            }
            z += waves / (0.5 * uSymmetry + 0.5);   // keeps the tallest peaks near 1 for any N

            float edge = 1.0 - smoothstep (1.0 - (0.04 + 0.5 * uDamping), 1.0, r);
            gl_FragColor = vec4 (z * uBreath * edge, 0.0, 0.0, 1.0);
        }
    )";

    //==========================================================================
    // Pass 2: what the camera sees.
    const char* shadeFragmentShader = R"(
        uniform sampler2D uHeight;
        uniform vec2  uResolution;
        uniform float uExtent;
        uniform float uTexel;         // one height texel, in dish radii
        uniform float uHeightScale;   // height texture units to dish radii
        uniform float uZNorm;         // the height a full-strength pattern peaks at
        uniform float uEnergy;        // 0 when the surface is still
        uniform float uTilt;          // radians
        uniform float uRefraction;
        uniform float uIridescence;
        uniform float uNodal;
        uniform float uReflect;
        uniform float uGrain;
        uniform float uTime;
        uniform float uBlend;         // 0 add, 1 screen
        uniform vec3  uLiquid;
        uniform vec4  uLightA[4];     // x, y, height, shape
        uniform vec4  uLightB[4];     // size x, size y, rotation, softness
        uniform vec4  uLightC[4];     // thickness, count, rows, on
        uniform vec3  uLightColour[4];
        uniform sampler2D uLightImage; // the Custom Image light's picture (premultiplied)
        uniform float uImageAspect;   // its width / height
        uniform float uHasImage;
        uniform float uSupersample;   // 1: four rays a pixel (anti-aliasing)

        const float PI = 3.14159265;

        float heightAt (vec2 p) { return texture2D (uHeight, p / (2.0 * uExtent) + 0.5).r; }

        float sdBox (vec2 p, vec2 b)
        {
            vec2 d = abs (p) - b;
            return length (max (d, 0.0)) + min (max (d.x, d.y), 0.0);
        }

        // A star with n points; m from 2 (spiky) to n (a plain polygon). After Inigo Quilez.
        float sdStar (vec2 p, float r, float n, float m)
        {
            float an = PI / n;
            float en = PI / m;
            vec2 acs = vec2 (cos (an), sin (an));
            vec2 ecs = vec2 (cos (en), sin (en));
            float bn = mod (atan (p.x, p.y), 2.0 * an) - an;
            p = length (p) * vec2 (cos (bn), abs (sin (bn)));
            p -= r * acs;
            p += ecs * clamp (-dot (p, ecs), 0.0, r * acs.y / ecs.y);
            return length (p) * sign (p.x);
        }

        // A light's shape as a signed distance in its own plane (negative inside), for a
        // point p already moved into the light's frame (centred, unrotated). Shapes are made
        // in a unit square, stretched to the light's size.
        float lightShape (float shape, vec2 p, vec2 size, vec4 c)
        {
            vec2 q = p / size;
            float thickness = c.x;
            float d;

            if (shape < 0.5)        // Disc
                d = length (q) - 1.0;
            else if (shape < 1.5)   // Ring: an annulus, like a ring light
                d = abs (length (q) - 1.0 + thickness * 0.25) - (0.02 + thickness * 0.25);
            else if (shape < 2.5)   // Softbox: a box with rounded corners
            {
                float corner = thickness;
                d = sdBox (q, vec2 (1.0 - corner)) - corner;
            }
            else if (shape < 3.5)   // Strip: a capsule, like an LED bar or a tube
                d = length (vec2 (q.x - clamp (q.x, -1.0, 1.0), q.y)) - (0.02 + thickness * 0.3);
            else if (shape < 4.5)   // Window Grid: a box less its dividers
            {
                vec2 cells = vec2 (c.y, c.z);
                vec2 g = (q * 0.5 + 0.5) * cells;
                vec2 toLine = (0.5 - abs (fract (g) - 0.5)) * 2.0 / cells;   // to the nearest divider, in q
                float divider = 0.008 + thickness * 0.12;
                d = max (sdBox (q, vec2 (1.0)), divider - min (toLine.x, toLine.y));
            }
            else if (shape < 5.5)   // Polygon / Star: Thickness 0 is a polygon, up is spikier
                d = sdStar (q, 1.0, c.y, mix (c.y, 2.0, clamp (thickness, 0.0, 1.0)));
            else                    // Concentric Rings
            {
                float spacing = 1.0 / c.y;
                float rr = length (q);
                d = max (abs (mod (rr, spacing) - 0.5 * spacing) - spacing * (0.08 + thickness * 0.35), rr - 1.0);
            }

            return d * min (size.x, size.y);
        }

        // The lights seen along a ray leaving the surface at P in direction R: each light lies
        // in a horizontal plane at its height, so the ray meets it at P + R·t.
        vec3 lightsAlong (vec3 P, vec3 R)
        {
            vec3 sum = vec3 (0.0);
            if (R.z <= 0.001)
                return sum;

            for (int i = 0; i < 4; ++i)
            {
                vec4 a = uLightA[i], b = uLightB[i], c = uLightC[i];
                if (c.w < 0.5) continue;

                vec2 Q = P.xy + R.xy * ((a.z - P.z) / R.z) - a.xy;
                float cr = cos (b.z), sr = sin (b.z);
                vec2 local = mat2 (cr, -sr, sr, cr) * Q;   // undo the light's rotation

                // Custom Image: the picture itself is the light, fitted inside the light's
                // size and drawn the right way round in its reflection. Its colours tint the
                // light's; Softness blurs it (a coarser mipmap level).
                if (a.w > 6.5)
                {
                    if (uHasImage < 0.5) continue;
                    vec2 q = local / b.xy;
                    vec2 st = uImageAspect >= 1.0 ? vec2 (q.x, q.y * uImageAspect) : vec2 (q.x / uImageAspect, q.y);
                    if (abs (st.x) > 1.0 || abs (st.y) > 1.0) continue;
                    vec3 picture = texture2D (uLightImage, vec2 (0.5 + 0.5 * st.x, 0.5 - 0.5 * st.y), b.w * 6.0).rgb;
                    vec3 lit = uLightColour[i] * picture;
                    sum = uBlend < 0.5 ? sum + lit
                                       : 1.0 - (1.0 - clamp (sum, 0.0, 1.0)) * (1.0 - clamp (lit, 0.0, 1.0));
                    continue;
                }

                float d = lightShape (a.w, local, b.xy, c);
                float soft = b.w * 0.5 * min (b.x, b.y) + fwidth (d) * 0.7 + 0.0015;
                vec3 colour = uLightColour[i] * (1.0 - smoothstep (-soft, soft, d));

                sum = uBlend < 0.5 ? sum + colour
                                   : 1.0 - (1.0 - clamp (sum, 0.0, 1.0)) * (1.0 - clamp (colour, 0.0, 1.0));
            }
            return sum;
        }

        float hash (vec2 p) { return fract (sin (dot (p, vec2 (12.9898, 78.233))) * 43758.5453); }

        // The colour seen at uv (the screen's centre is 0; its shorter side spans -0.5..0.5).
        vec3 shadePixel (vec2 uv)
        {
            // The camera: six dish radii up, turned toward the viewer by the tilt, always
            // looking at the dish's centre. Its field of view fits the dish on screen.
            const float distance = 6.0;
            vec3 eye = vec3 (0.0, -distance * sin (uTilt), distance * cos (uTilt));
            vec3 forward = normalize (-eye);
            vec3 right = vec3 (1.0, 0.0, 0.0);
            vec3 up = cross (right, forward);
            vec3 V = normalize (forward + (uv.x * right + uv.y * up) * (2.36 / distance));

            // Where the ray meets the dish's plane. (The waves are far shallower than they
            // are wide, so their height only matters through the normal.)
            vec3 P = eye + V * (-eye.z / V.z);
            float r = length (P.xy);
            vec3 col;

            if (r < 1.0)
            {
                // The normal from the height's slope (central differences)
                float e = uTexel;
                float h = heightAt (P.xy);
                vec2 slope = vec2 (heightAt (P.xy + vec2 (e, 0.0)) - heightAt (P.xy - vec2 (e, 0.0)),
                                   heightAt (P.xy + vec2 (0.0, e)) - heightAt (P.xy - vec2 (0.0, e))) / (2.0 * e) * uHeightScale;

                // The meniscus: the liquid climbs the wall, which catches a bright edge.
                slope += P.xy / max (r, 0.0001) * 0.45 * exp (-(1.0 - r) / 0.02);

                vec3 N = normalize (vec3 (-slope, 1.0));
                P.z = h * uHeightScale;

                // Fresnel (Schlick): more is reflected at grazing angles. Real water reflects
                // only ~2% looking straight down, so Reflectivity raises the base level.
                float cosI = clamp (dot (-V, N), 0.0, 1.0);
                float F0 = mix (0.02, 0.9, uReflect);
                float F = F0 + (1.0 - F0) * pow (1.0 - cosI, 5.0);

                vec3 R = reflect (V, N);
                vec3 reflection = lightsAlong (P, R);

                float zn = h / max (uZNorm, 0.0001);   // -1..1 for a full-strength pattern
                vec3 sheen = vec3 (0.0);

                // Soap film: light reflected from the film's top and bottom interferes. The
                // path difference is 2·n·t·cos θt, plus half a wave from the top reflection,
                // so each wavelength is reflected in proportion to sin² (2π·n·t·cos θt / λ).
                // The film is thicker where the surface is raised and toward the rim, and slow
                // swirls of draining soap band it, as on a real bubble.
                if (uIridescence > 0.001)
                {
                    float angle = atan (P.y, P.x);
                    float swirl = sin (9.0 * r + 1.6 * sin (3.0 * angle + uTime * 0.25) - uTime * 0.4);
                    float thickness = 380.0 + 220.0 * clamp (zn, -1.5, 1.5) + 260.0 * r + 130.0 * swirl;   // nm
                    float cosT = sqrt (max (0.0, 1.0 - (1.0 - cosI * cosI) / (1.33 * 1.33)));
                    vec3 film = 0.5 - 0.5 * cos (4.0 * PI * 1.33 * thickness * cosT / vec3 (650.0, 532.0, 450.0));
                    // Each colour band is broad, so real films look pastel rather than neon:
                    // the colour is kept to two thirds of its saturation.
                    film = mix (vec3 ((film.r + film.g + film.b) / 3.0), film, 0.65) * 1.7;
                    reflection *= mix (vec3 (1.0), film, uIridescence);
                    sheen = film * uIridescence * 0.07;   // the dim room, coloured by the film
                }

                // The dish's floor through the liquid, bent by the surface (a cheap refraction:
                // the lookup moves with the normal). Fine machining rings and the speaker's cap.
                vec2 floorPoint = P.xy + N.xy * uRefraction * 0.3;
                float fr = length (floorPoint);
                float grooves = 0.5 + 0.5 * sin (fr * 110.0);
                float cap = smoothstep (0.23, 0.21, fr) * 0.5 + smoothstep (0.015, 0.0, abs (fr - 0.62)) * 0.5;
                vec3 floorColour = uLiquid * (0.5 + 0.3 * grooves + cap);
                floorColour *= 0.55 + 0.45 * smoothstep (1.0, 0.85, r);   // the wall's shadow

                col = floorColour * (1.0 - F) + reflection * F + sheen;

                // Nodal lines: where the surface doesn't move, as sand gathers on a Chladni plate.
                float nodal = smoothstep (0.1, 0.0, abs (zn)) * clamp (uEnergy * 4.0, 0.0, 1.0) * smoothstep (1.0, 0.95, r);
                col += vec3 (0.95, 0.9, 0.8) * uNodal * nodal;
            }
            else if (r < 1.08)
            {
                // The rim: a rounded lip, its normal turning from inward to outward across it.
                float across = (r - 1.0) / 0.08;
                float bend = (across - 0.5) * 2.6;
                vec3 N = normalize (vec3 (P.xy / r * sin (bend), cos (bend)));
                float cosI = clamp (dot (-V, N), 0.0, 1.0);
                float F = 0.04 + 0.96 * pow (1.0 - cosI, 5.0);
                col = vec3 (0.01) + lightsAlong (P, reflect (V, N)) * (0.12 + F * 0.5);
            }
            else
            {
                // The table, nearly black, a little darker in the dish's shadow.
                col = vec3 (0.006) * smoothstep (1.08, 1.3, r);
            }

            return col * (1.0 - 0.6 * dot (uv, uv));   // the lens's vignette
        }

        void main()
        {
            float pixel = 1.0 / min (uResolution.x, uResolution.y);
            vec2 uv = (gl_FragCoord.xy - 0.5 * uResolution) * pixel;
            vec3 col;

            // Anti-aliasing: four rays through each pixel in a rotated grid, averaged, which
            // calms the shimmer of very busy patterns (at four times the cost).
            if (uSupersample > 0.5)
                col = 0.25 * (shadePixel (uv + vec2 ( 0.125,  0.375) * pixel) + shadePixel (uv + vec2 (-0.375,  0.125) * pixel)
                            + shadePixel (uv + vec2 (-0.125, -0.375) * pixel) + shadePixel (uv + vec2 ( 0.375, -0.125) * pixel));
            else
                col = shadePixel (uv);

            col += (hash (gl_FragCoord.xy + fract (uTime * 7.31) * 100.0) - 0.5) * uGrain * 0.06;   // film grain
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
bool CymaticsRenderer::build (juce::OpenGLContext& context)
{
    if (heightShader != nullptr)
        return true;

    if (buildFailed)
        return false;

    error.clear();
    heightShader = buildProgram (context, heightFragmentShader, error);
    shadeShader  = buildProgram (context, shadeFragmentShader, error);

    if (heightShader == nullptr || shadeShader == nullptr)
    {
        buildFailed = true;   // don't retry every frame
        heightShader.reset();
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

    // J_m (x): one row per order.
    const auto& table = Cymatics::besselTable();
    glGenTextures (1, &besselTexture);
    glBindTexture (GL_TEXTURE_2D, besselTexture);
    glTexImage2D (GL_TEXTURE_2D, 0, GL_R32F, Cymatics::tableSize, Cymatics::numOrders, 0, GL_RED, GL_FLOAT, table.data());
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    heightField = makeTarget (heightSize, heightSize);
    return true;
}

CymaticsRenderer::Target CymaticsRenderer::makeTarget (int width, int height)
{
    Target t;
    glGenTextures (1, &t.texture);
    glBindTexture (GL_TEXTURE_2D, t.texture);
    glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffers (1, &t.framebuffer);
    glBindFramebuffer (GL_FRAMEBUFFER, t.framebuffer);
    glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.texture, 0);
    glClearColor (0.0f, 0.0f, 0.0f, 0.0f);
    glClear (GL_COLOR_BUFFER_BIT);
    return t;
}

void CymaticsRenderer::deleteTarget (Target& t)
{
    if (t.framebuffer != 0) glDeleteFramebuffers (1, &t.framebuffer);
    if (t.texture != 0)     glDeleteTextures (1, &t.texture);
    t = {};
}

void CymaticsRenderer::release()
{
    deleteTarget (heightField);
    deleteTarget (image);
    if (besselTexture != 0) glDeleteTextures (1, &besselTexture);
    if (quadVbo != 0)       glDeleteBuffers (1, &quadVbo);
    if (quadVao != 0)       glDeleteVertexArrays (1, &quadVao);
    besselTexture = quadVbo = quadVao = 0;
    heightShader.reset();
    shadeShader.reset();
    imageWidth = imageHeight = 0;
    buildFailed = false;
}

//==============================================================================
juce::uint32 CymaticsRenderer::render (juce::OpenGLContext& context, const Cymatics::Frame& frame, const Look& look,
                                       int width, int height)
{
    if (! build (context))
        return 0;

    if (width != imageWidth || height != imageHeight || image.framebuffer == 0)
    {
        deleteTarget (image);
        image = makeTarget (width, height);
        imageWidth = width;
        imageHeight = height;
    }

    auto drawQuad = [this]
    {
        glBindVertexArray (quadVao);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray (0);
    };

    // Steeper waves for tighter patterns would turn the reflections to noise, so each mode's
    // height is eased down as its wavenumber rises: slopes grow with detail, but gently.
    auto slopeEase = [] (float k) { return std::pow (10.0f / juce::jmax (10.0f, k), 0.6f); };

    std::array<GLfloat, 4 * Cymatics::maxVoices> membrane {};
    std::array<GLfloat, 2 * Cymatics::maxVoices> faraday {};
    float zNorm = 0.0f;
    for (int i = 0; i < frame.numMembrane; ++i)
    {
        const auto& v = frame.membrane[(size_t) i];
        const auto amp = v.amp * v.c * slopeEase (v.b) * frame.membraneWeight;
        membrane[(size_t) i * 4] = v.a;
        membrane[(size_t) i * 4 + 1] = v.b;
        membrane[(size_t) i * 4 + 2] = amp;
        membrane[(size_t) i * 4 + 3] = v.phase;
        zNorm += amp;
    }
    for (int i = 0; i < frame.numFaraday; ++i)
    {
        const auto& v = frame.faraday[(size_t) i];
        const auto amp = v.amp * slopeEase (v.a) * frame.faradayWeight;
        faraday[(size_t) i * 2] = v.a;
        faraday[(size_t) i * 2 + 1] = amp;
        zNorm += amp;
    }

    // The slowed-down oscillation: Shimmer 0 holds the pattern, 1 swings it fully through
    // flat to its inverse and back.
    const auto breath = 1.0f - frame.shimmer * (1.0f - std::cos (frame.shimmerPhase));

    // --- Pass 1: height
    glBindFramebuffer (GL_FRAMEBUFFER, heightField.framebuffer);
    glViewport (0, 0, heightSize, heightSize);
    heightShader->use();
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, besselTexture);
    heightShader->setUniform ("uBessel", 0);
    heightShader->setUniform ("uTableRange", Cymatics::tableRange);
    heightShader->setUniform ("uTableSize", (float) Cymatics::tableSize);
    heightShader->setUniform ("uOrders", (float) Cymatics::numOrders);
    glUniform4fv (glGetUniformLocation (heightShader->getProgramID(), "uMembrane"), Cymatics::maxVoices, membrane.data());
    glUniform2fv (glGetUniformLocation (heightShader->getProgramID(), "uFaraday"), Cymatics::maxVoices, faraday.data());
    heightShader->setUniform ("uNumMembrane", (float) frame.numMembrane);
    heightShader->setUniform ("uNumFaraday", (float) frame.numFaraday);
    heightShader->setUniform ("uSymmetry", (float) frame.symmetry);
    heightShader->setUniform ("uRotation", frame.rotation);
    heightShader->setUniform ("uBreath", breath);
    heightShader->setUniform ("uDamping", look.damping);
    heightShader->setUniform ("uExtent", heightExtent);
    heightShader->setUniform ("uSize", (float) heightSize);
    drawQuad();

    // --- Pass 2: shade
    std::array<GLfloat, 16> lightA {}, lightB {}, lightC {};
    std::array<GLfloat, 12> lightColour {};
    for (int l = 0; l < Cymatics::numLights; ++l)
    {
        const auto& light = frame.lights[(size_t) l];
        const auto i = (size_t) l * 4;
        lightA[i] = light.x;      lightA[i + 1] = light.y;      lightA[i + 2] = light.height;   lightA[i + 3] = (float) light.shape;
        lightB[i] = light.sizeX;  lightB[i + 1] = light.sizeY;  lightB[i + 2] = light.rotation; lightB[i + 3] = light.softness;
        lightC[i] = light.detail; lightC[i + 1] = light.count;  lightC[i + 2] = light.rows;     lightC[i + 3] = light.on ? 1.0f : 0.0f;
        lightColour[(size_t) l * 3]     = light.red;
        lightColour[(size_t) l * 3 + 1] = light.green;
        lightColour[(size_t) l * 3 + 2] = light.blue;
    }

    const auto liquid = juce::Colour::fromHSV (look.liquidHue, 0.55f, 1.0f, 1.0f);
    const auto tone = look.liquidTone * 0.25f;

    glBindFramebuffer (GL_FRAMEBUFFER, image.framebuffer);
    glViewport (0, 0, width, height);
    shadeShader->use();
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, heightField.texture);
    shadeShader->setUniform ("uHeight", 0);
    shadeShader->setUniform ("uResolution", (float) width, (float) height);
    shadeShader->setUniform ("uExtent", heightExtent);
    shadeShader->setUniform ("uTexel", 2.0f * heightExtent / (float) heightSize);
    shadeShader->setUniform ("uHeightScale", 0.01f + look.waveHeight * 0.07f);
    shadeShader->setUniform ("uZNorm", juce::jmax (1.0e-3f, zNorm));
    shadeShader->setUniform ("uEnergy", frame.energy);
    shadeShader->setUniform ("uTilt", look.tilt * juce::degreesToRadians (40.0f));
    shadeShader->setUniform ("uRefraction", look.refraction);
    shadeShader->setUniform ("uIridescence", look.iridescence);
    shadeShader->setUniform ("uNodal", look.nodal);
    shadeShader->setUniform ("uReflect", look.reflectivity);
    shadeShader->setUniform ("uGrain", look.grain);
    shadeShader->setUniform ("uTime", look.time);
    shadeShader->setUniform ("uBlend", (float) look.lightBlend);
    shadeShader->setUniform ("uLiquid", liquid.getFloatRed() * tone, liquid.getFloatGreen() * tone, liquid.getFloatBlue() * tone);
    glUniform4fv (glGetUniformLocation (shadeShader->getProgramID(), "uLightA"), 4, lightA.data());
    glUniform4fv (glGetUniformLocation (shadeShader->getProgramID(), "uLightB"), 4, lightB.data());
    glUniform4fv (glGetUniformLocation (shadeShader->getProgramID(), "uLightC"), 4, lightC.data());
    glUniform3fv (glGetUniformLocation (shadeShader->getProgramID(), "uLightColour"), 4, lightColour.data());
    glActiveTexture (GL_TEXTURE1);
    glBindTexture (GL_TEXTURE_2D, look.lightImage);
    shadeShader->setUniform ("uLightImage", 1);
    shadeShader->setUniform ("uHasImage", look.lightImage != 0 ? 1.0f : 0.0f);
    shadeShader->setUniform ("uImageAspect", juce::jmax (0.01f, look.lightImageAspect));
    shadeShader->setUniform ("uSupersample", look.supersample ? 1.0f : 0.0f);
    drawQuad();
    glBindTexture (GL_TEXTURE_2D, 0);
    glActiveTexture (GL_TEXTURE0);

    glBindTexture (GL_TEXTURE_2D, 0);
    return image.texture;
}
