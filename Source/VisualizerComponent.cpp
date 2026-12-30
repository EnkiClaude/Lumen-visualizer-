#include "VisualizerComponent.h"
#include "FilePromises.h"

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
        uniform float uFrameScale;      // this frame's length in 60ths of a second: echo moves per frame
        uniform float uEchoZoom;
        uniform float uEchoTwist;
        uniform sampler2D uMedia;
        uniform float uMediaMode;     // 0 off (or nothing loaded), 1 media only, 2 media over scene
        uniform float uMediaAspect;   // displayed width / height
        uniform float uMediaTurns;    // clockwise quarter turns
        uniform float uFxType[6];
        uniform float uFxAmount[6];
        uniform sampler2D uParticles;   // the Particle Fluid scene's image (ParticleSystem)
        uniform sampler2D uCymatics;    // the Cymatics scene's image (CymaticsRenderer)
        uniform sampler2D uCells;       // the Cell Culture scene's image: one tile (CellCulture)
        uniform float uCellScale;       // tiles across the screen's height
        uniform float uCellEyepiece;

        // MilkDrop-style feedback motion (the warp mesh) and scene transitions
        uniform float uEchoCurve;       // MilkDrop zoomexp: 1 = even, else centre and edges zoom differently
        uniform vec2  uEchoStretch;     // sx, sy
        uniform vec2  uEchoCentre;      // cx, cy, 0..1 of the screen
        uniform vec2  uEchoDrift;       // dx, dy per frame
        uniform float uEchoWarp;        // warp amount
        uniform float uWarpTime;
        uniform float uWarpScaleInverse;
        uniform vec4  uWarpFactors;
        uniform float uDarkenCentre;
        uniform float uTransitionStyle; // 0 crossfade, 1 circle, 2 sweep, 3 plasma
        uniform vec2  uTransitionSeed;
        uniform float uWaveShape;       // Params::waveShapeNames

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

        // This source builds two programs: the scene pass, and (with MEDIA_PASS defined) the
        // media pass, which draws the loaded picture, video or model through its effect layers
        // with its own zoom, spin, position, warp, trails and colour. The composite shader then
        // blends the two, so the scene's controls never move the media and vice versa.
#ifndef MEDIA_PASS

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

        //----------------------------------------------------------------------
        // 3D scenes: raymarched distance fields, lit and fogged, so they have real depth.
        // Zoom sets the field of view, Rotation rolls the camera, Speed is how fast it
        // travels, Complexity adds detail, Warp twists space, and Kaleido folds space around
        // the direction of travel.

        mat2 rot2 (float a)  { float c = cos (a), s = sin (a); return mat2 (c, -s, s, c); }
        float h21 (vec2 c)   { return fract (sin (dot (c, vec2 (12.9898, 78.233))) * 43758.5453); }
        float h31 (vec3 c)   { return fract (sin (dot (c, vec3 (12.9898, 78.233, 37.719))) * 43758.5453); }

        float valueNoise (vec2 x)
        {
            vec2 i = floor (x), f = fract (x);
            f = f * f * (3.0 - 2.0 * f);
            return mix (mix (h21 (i), h21 (i + vec2 (1.0, 0.0)), f.x),
                        mix (h21 (i + vec2 (0.0, 1.0)), h21 (i + vec2 (1.0, 1.0)), f.x), f.y);
        }

        vec2 fold3 (vec2 p)
        {
            if (uSegments < 1.5) return p;
            float seg = TAU / uSegments;
            float a = mod (atan (p.y, p.x), seg);
            a = abs (a - 0.5 * seg);
            return length (p) * vec2 (cos (a), sin (a));
        }

        float smin (float a, float b, float k)
        {
            float h = clamp (0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
            return mix (b, a, h) - k * h * (1.0 - h);
        }

        float sdBox (vec3 p, vec3 b)
        {
            vec3 d = abs (p) - b;
            return length (max (d, 0.0)) + min (max (d.x, max (d.y, d.z)), 0.0);
        }

        vec2 cavePath (float z)  { return vec2 (sin (z * 0.15) * 1.5, cos (z * 0.11)); }

        float terrainHeight (vec2 xz)
        {
            float h = 0.0, amp = 1.0;
            vec2 q = xz * 0.22;
            int octaves = 2 + int (uComplexity * 3.0);
            for (int i = 0; i < 5; ++i)
            {
                if (i >= octaves) break;
                h += amp * valueNoise (q);
                q = mat2 (1.6, -1.2, 1.2, 1.6) * q;
                amp *= 0.5;
            }
            float valley = smoothstep (0.8, 5.0, abs (xz.x));   // a flat road down the middle
            return h * h * 3.2 * valley * (0.6 + uLow * 1.2) - 1.0;
        }

        // Buildings by the street are driven by the bass, further out the mids, then the highs.
        float cityHeight (vec2 cell)
        {
            float side = abs (cell.x + 0.5);
            if (side < 1.0) return 0.0;   // the street
            float base = h21 (cell);
            float band = side < 3.0 ? uLow : (side < 6.0 ? uMid : uHigh);
            return 0.25 + base * (0.6 + uComplexity * 1.2) + band * (0.5 + base) * 2.4;
        }

        vec3 gRd;   // the current ray's direction, for the city's cell-by-cell stepping

        // Distance to the nearest surface, plus a value used for colouring.
        vec2 map3D (float id, vec3 q)
        {
            if (id < 7.5)   // Orb Field
            {
                q.xy = fold3 (q.xy - 1.0);
                q.xy = rot2 (q.z * uWarp * 0.15) * q.xy + 1.0;
                vec3 cell = floor ((q + 1.0) * 0.5);
                vec3 r = mod (q + 1.0, 2.0) - 1.0;
                float h = h31 (cell);
                float radius = 0.16 + 0.2 * h + (h > 0.6 ? uLow * 0.32 : uMid * 0.14);
                return vec2 (length (r) - radius, h);
            }

            if (id < 8.5)   // Metaballs
            {
                q.xy = fold3 (q.xy);
                q.xz = rot2 (q.y * uWarp * 0.6) * q.xz;
                float d = 1e5;
                int count = 3 + int (uComplexity * 4.0);
                for (int i = 0; i < 7; ++i)
                {
                    if (i >= count) break;
                    float fi = float (i);
                    vec3 c = vec3 (sin (uTime * 0.7 + fi * 1.7), cos (uTime * 0.53 + fi * 2.3) * 0.8,
                                   sin (uTime * 0.61 + fi * 0.9)) * (0.9 + uMid * 0.6);
                    float band = i == 0 ? uLow : (i == 1 ? uMid : (i == 2 ? uHigh : uLevel));
                    d = smin (d, length (q - c) - (0.6 + band * 0.45), 1.0);
                }
                return vec2 (d, 0.0);
            }

            if (id < 9.5)   // Terrain
            {
                float h = terrainHeight (q.xz);
                return vec2 ((q.y - h) * 0.5, h);
            }

            if (id < 10.5)   // Gyroid Cave
            {
                q.xy = fold3 (q.xy - cavePath (q.z));
                q.xy = rot2 (q.z * uWarp * 0.25) * q.xy;
                float scale = 1.4 + uComplexity * 1.8;
                vec3 g3 = q * scale;
                float g = abs (dot (sin (g3), cos (g3.yzx))) / scale - 0.05 - uLow * 0.1;
                float tunnel = 1.0 - length (q.xy);   // keeps a passage open for the camera
                return vec2 (max (g, tunnel) * 0.7, dot (sin (g3 * 0.37), vec3 (0.33)));
            }

            if (id < 11.5)   // Fractal Sponge (Menger), repeated forever
            {
                q.xy = fold3 (q.xy);   // the camera flies down a tunnel through the cell centres
                q.xy = rot2 (q.z * uWarp * 0.12) * q.xy;
                vec3 r = mod (q + 1.0, 2.0) - 1.0;
                float d = sdBox (r, vec3 (1.0));
                float s = 1.0, trap = 0.0;
                int iterations = 2 + int (uComplexity * 2.5);
                for (int i = 0; i < 5; ++i)
                {
                    if (i >= iterations) break;
                    vec3 a = mod (r * s, 2.0) - 1.0;
                    s *= 3.0;
                    vec3 t = abs (1.0 - 3.0 * abs (a));
                    float c = (min (max (t.x, t.y), min (max (t.y, t.z), max (t.z, t.x))) - 1.0) / s;
                    if (c > d) { d = c; trap = float (i); }
                }
                return vec2 (d, trap);
            }

            // Equalizer City: one building per grid cell
            vec2 cell = floor (q.xz);
            vec2 local = fract (q.xz) - 0.5;
            float h = cityHeight (cell);
            float d = sdBox (vec3 (local.x, q.y + 1.0 - h * 0.5, local.y), vec3 (0.34, h * 0.5, 0.34));
            d = min (d, q.y + 1.0);

            // Never step past the edge of this cell: the next building may be taller.
            vec2 dir = vec2 (gRd.x >= 0.0 ? 1.0 : -1.0, gRd.z >= 0.0 ? 1.0 : -1.0);
            vec2 exit = (cell + 0.5 + 0.5 * dir - q.xz) / (gRd.xz + dir * 0.0001);
            return vec2 (min (d, min (exit.x, exit.y) + 0.01), h);
        }

        vec3 normal3D (float id, vec3 q)
        {
            vec2 e = vec2 (0.002, -0.002);
            return normalize (e.xyy * map3D (id, q + e.xyy).x + e.yyx * map3D (id, q + e.yyx).x
                            + e.yxy * map3D (id, q + e.yxy).x + e.xxx * map3D (id, q + e.xxx).x);
        }

        // Returns (distance, steps taken), or a negative distance for a miss. Near misses add glow.
        vec2 march3D (float id, vec3 ro, vec3 rd, out float material, out float glow)
        {
            gRd = rd;
            float t = 0.05;
            glow = 0.0;
            material = 0.0;
            for (int i = 0; i < 110; ++i)
            {
                vec2 h = map3D (id, ro + rd * t);
                glow += exp (-max (h.x, 0.0) * 10.0) * 0.012;
                if (h.x < 0.001 * t) { material = h.y; return vec2 (t, float (i)); }
                t += h.x;
                if (t > 60.0) break;
            }
            return vec2 (-1.0, 110.0);
        }

        mat3 lookAt (vec3 from, vec3 to)
        {
            vec3 fw = normalize (to - from);
            vec3 right = normalize (cross (vec3 (0.0, 1.0, 0.0), fw));
            return mat3 (right, cross (fw, right), fw);
        }

        // Synthwave sky: a glowing horizon and a striped sun that swells with the bass.
        vec3 sky (vec3 rd)
        {
            float y = max (rd.y, 0.0);
            vec3 col = mix (palette (uHueOffset + 0.75) * 0.45, palette (uHueOffset + 0.55) * 0.03, pow (y, 0.45));
            vec2 sp = vec2 (rd.x, rd.y - 0.14);
            float radius = 0.2 + uLow * 0.03;
            float sun = smoothstep (radius, radius - 0.006, length (sp));
            if (sp.y < 0.0)
                sun *= step (0.35 + sp.y * 3.0, fract (sp.y * 30.0 - uTime * 0.3));
            col += sun * mix (palette (uHueOffset + 0.05), palette (uHueOffset + 0.3), clamp (sp.y * 4.0 + 0.6, 0.0, 1.0)) * 1.6;
            return col;
        }

        vec3 scene3D (float id, vec2 p)
        {
            vec3 rd = normalize (vec3 (p * 0.55, 1.0));
            float travel = uTime * 2.0;
            vec3 ro = vec3 (1.0, 1.0, travel);   // Orb Field: between the rows
            float fogDensity = 0.006;
            bool headlight = false;

            if (id > 7.5 && id < 8.5)   // Metaballs: orbit the blobs
            {
                float a = uTime * 0.25;
                ro = vec3 (sin (a) * 4.2, 0.8 * sin (uTime * 0.13), -cos (a) * 4.2);
                rd = lookAt (ro, vec3 (0.0)) * rd;
                fogDensity = 0.0;
            }
            else if (id > 8.5 && id < 9.5)   // Terrain: low over the road, looking slightly down
            {
                ro = vec3 (0.0, -0.55, travel);
                rd.yz = rot2 (-0.12) * rd.yz;
                fogDensity = 0.0009;
            }
            else if (id > 9.5 && id < 10.5)   // Cave: follow the winding passage
            {
                float z = travel * 0.6;
                ro = vec3 (cavePath (z), z);
                rd = lookAt (ro, vec3 (cavePath (z + 2.0), z + 2.0)) * rd;
                fogDensity = 0.018;
                headlight = true;
            }
            else if (id > 10.5 && id < 11.5)   // Sponge
            {
                ro = vec3 (0.0, 0.0, travel);
                fogDensity = 0.035;
                headlight = true;
            }
            else if (id > 11.5)   // City: down the street
            {
                ro = vec3 (0.0, -0.35, travel * 0.8);
                rd.yz = rot2 (0.06) * rd.yz;
                fogDensity = 0.0035;
            }

            float material, glow;
            vec2 hit = march3D (id, ro, rd, material, glow);

            vec3 fogColour = (id > 8.5 && id < 9.5) ? sky (rd) : palette (uHueOffset + 0.6) * 0.05;
            if (id > 7.5 && id < 8.5)   // a soft backdrop behind the blobs
                fogColour = palette (rd.y * 0.3 + uHueOffset + 0.5) * (0.06 + 0.06 * rd.y);
            vec3 col = fogColour;

            if (hit.x > 0.0)
            {
                vec3 pos = ro + rd * hit.x;
                vec3 n = normal3D (id, pos);
                vec3 light = headlight ? normalize (ro + vec3 (0.0, 0.3, 0.0) - pos) : normalize (vec3 (0.5, 0.8, -0.4));
                float diff = max (dot (n, light), 0.0);
                float spec = pow (max (dot (reflect (rd, n), light), 0.0), 32.0);
                float fres = pow (1.0 - max (dot (n, -rd), 0.0), 3.0);
                float ao = clamp (1.0 - hit.y / 80.0, 0.2, 1.0);   // many steps: a tight corner
                float atten = headlight ? 2.2 / (1.0 + hit.x * hit.x * 0.05) : 1.0;

                if (id < 7.5)   // Orbs: glossy, each its own colour, the big ones pulse
                {
                    vec3 base = palette (material + uHueOffset);
                    col = base * (0.15 + 0.85 * diff) * ao + spec * 0.8 + fres * palette (uHueOffset + 0.5) * 0.5;
                    col += base * step (0.85, material) * uLow * 1.5;   // a few light up on the kick
                }
                else if (id < 8.5)   // Metaballs: chrome-like, reflecting the palette
                {
                    vec3 r = reflect (rd, n);
                    vec3 env = palette (r.y * 0.35 + r.x * 0.15 + uHueOffset + uTime * 0.02);
                    vec3 base = palette (dot (n, vec3 (0.3, 0.5, 0.2)) * 0.4 + uHueOffset + 0.1);
                    col = base * (0.1 + 0.6 * diff) + env * (0.35 + 0.65 * fres) + spec;
                }
                else if (id < 9.5)   // Terrain: dark hills with a neon grid
                {
                    vec2 g = abs (fract (pos.xz) - 0.5);
                    float edge = 0.5 - max (g.x, g.y);
                    float line = smoothstep (0.04 + hit.x * 0.004, 0.0, edge);
                    col = palette (uHueOffset + 0.6) * 0.06 * diff
                        + line * palette (pos.z * 0.015 + material * 0.1 + uHueOffset) * (1.0 + uLow * 1.2);
                }
                else if (id < 10.5)   // Cave
                {
                    vec3 base = palette (pos.z * 0.025 + material * 0.4 + uHueOffset);
                    float vein = smoothstep (0.08, 0.0, abs (fract (material * 3.0 + uTime * 0.1) - 0.5) - 0.38);
                    col = base * (0.18 + diff) * atten * ao + spec * atten * 0.6
                        + palette (material + uHueOffset + 0.5) * vein * (0.35 + uLow * 0.8);
                }
                else if (id < 11.5)   // Sponge
                {
                    vec3 base = palette (material * 0.2 + pos.z * 0.01 + uHueOffset);
                    col = base * (0.12 + diff) * atten * ao * (0.8 + uLow * 0.6) + spec * atten * 0.4;
                }
                else   // City: lit windows, glowing roof edges
                {
                    vec3 base = palette (material * 0.12 + uHueOffset);
                    float roof = step (0.98, n.y) * step (-0.95, pos.y);
                    vec2 w = vec2 (fract ((pos.x + pos.z) * 5.0), fract (pos.y * 6.0));
                    float window = step (0.45, w.x) * step (0.5, w.y) * step (0.1, abs (n.y - 1.0))
                                 * step (0.55 - uHigh * 0.4, h31 (floor (pos * vec3 (5.0, 6.0, 5.0))));
                    vec2 local = abs (fract (pos.xz) - 0.5);
                    float rim = roof * smoothstep (0.3, 0.34, max (local.x, local.y));
                    col = base * (0.06 + 0.3 * diff) * ao + window * palette (uHueOffset + 0.15) * 1.2 + rim * base * 2.0;
                    if (pos.y < -0.99)   // the street: a faint grid
                    {
                        vec2 g = abs (fract (pos.xz * 2.0) - 0.5);
                        col = base * 0.04 + palette (uHueOffset + 0.5) * smoothstep (0.04, 0.0, 0.5 - max (g.x, g.y)) * 0.35;
                    }
                }

                col = mix (col, fogColour, 1.0 - exp (-fogDensity * hit.x * hit.x));
            }

            col += glow * palette (uHueOffset + 0.25) * (0.15 + uHigh * 0.6);
            return col;
        }

        // Particle Fluid: the simulation's image, seen through the zoom, rotation, warp and
        // kaleidoscope like any flat scene. At the default zoom the screen is two units high.
        vec3 particleScene (vec2 p)
        {
            vec2 q = p / 1.7 * 2.0;
            vec2 st = vec2 (q.x / (uResolution.x / uResolution.y), q.y) * 0.5 + 0.5;
            if (st.x < 0.0 || st.y < 0.0 || st.x > 1.0 || st.y > 1.0)
                return vec3 (0.0);
            vec3 c = texture2D (uParticles, st).rgb;
            return 1.0 - exp (-c * 1.6);   // soft highlights where many overlap
        }

        // Cymatics: drawn by its own passes, shown the same way.
        vec3 cymaticsScene (vec2 p)
        {
            vec2 q = p / 1.7 * 2.0;
            vec2 st = vec2 (q.x / (uResolution.x / uResolution.y), q.y) * 0.5 + 0.5;
            if (st.x < 0.0 || st.y < 0.0 || st.x > 1.0 || st.y > 1.0)
                return vec3 (0.0);
            return texture2D (uCymatics, st).rgb;
        }

        // Cell Culture: its own image too, a tile of the dish repeated to fill the screen, and
        // folded and warped like a flat scene. The eyepiece stays put on the screen.
        vec3 cellScene (vec2 p, vec2 p3)
        {
            vec3 col = texture2D (uCells, p / 1.7 * uCellScale + 0.5).rgb;
            if (uCellEyepiece > 0.5)
                col *= smoothstep (0.49, 0.46, length (p3 / 1.7));
            return col;
        }

        vec3 shade (float id, vec2 p, vec2 p3)
        {
            if (id > 14.5)
                return cellScene (p, p3);

            if (id > 13.5)
                return cymaticsScene (p3);   // a real dish: zoomed and turned, never folded or warped

            if (id > 12.5)
                return particleScene (p);

            if (id > 6.5)
                return scene3D (id, p3);

            vec2 ti = pattern (id, p);
            return palette (ti.x + uHueOffset) * ti.y;
        }

#endif   // scene functions

#ifdef MEDIA_PASS
        //----------------------------------------------------------------------
        // Media: an image/video run through the effect layers. Effect type numbers
        // match Params::effectNames.

        float hash (float x)  { return fract (sin (x * 12.9898) * 43758.5453); }
        float luma (vec3 c)   { return dot (c, vec3 (0.299, 0.587, 0.114)); }

        vec3 hueRotate (vec3 c, float turns)
        {
            mat3 toYIQ = mat3 (0.299, 0.596, 0.211,  0.587, -0.274, -0.523,  0.114, -0.322, 0.312);
            mat3 toRGB = mat3 (1.0, 1.0, 1.0,  0.956, -0.272, -1.106,  0.621, -0.647, 1.703);
            vec3 yiq = toYIQ * c;
            float a = turns * TAU;
            yiq.yz = mat2 (cos (a), sin (a), -sin (a), cos (a)) * yiq.yz;
            return toRGB * yiq;
        }

        float hash2 (vec2 p)               { return fract (sin (dot (p, vec2 (12.9898, 78.233))) * 43758.5453); }
        bool isType (float type, float n)  { return abs (type - n) < 0.5; }

        // Shape effects move the point the image is sampled from, in layer order.
        vec2 shapeEffects (vec2 c)
        {
            for (int i = 0; i < 6; ++i)
            {
                float type = uFxType[i];
                float a = uFxAmount[i];
                if (type < 0.5 || a < 0.001) continue;

                if (type < 1.5)        // Zoom Pulse
                    c /= 1.0 + a;
                else if (type < 2.5)   // Ripple
                {
                    float r = length (c);
                    c += a * 0.04 * sin (r * 28.0 - uTime * 8.0) * c / max (r, 0.0001);
                }
                else if (type < 3.5)   // Swirl
                {
                    float angle = a * 4.0 * max (0.0, 1.0 - length (c) * 1.2);
                    c = mat2 (cos (angle), sin (angle), -sin (angle), cos (angle)) * c;
                }
                else if (type < 4.5)   // Kaleidoscope
                {
                    float seg = TAU / (2.0 + floor (a * 10.0));
                    float angle = mod (atan (c.y, c.x), seg);
                    angle = abs (angle - 0.5 * seg);
                    c = length (c) * vec2 (cos (angle), sin (angle));
                }
                else if (type < 5.5)   // Mirror: left/right, then also top/bottom past halfway
                {
                    c.x = abs (c.x);
                    if (a > 0.5) c.y = abs (c.y);
                }
                else if (type < 6.5)   // Tile
                    c *= 1.0 + a * 4.0;
                else if (type < 7.5)   // Pixelate
                {
                    float cells = mix (160.0, 6.0, a);
                    c = (floor (c * cells) + 0.5) / cells;
                }
                else if (type < 8.5)   // Glitch: random horizontal slices jump sideways
                {
                    float slice = floor (c.y * 18.0 + hash (floor (uTime * 10.0)) * 5.0);
                    if (hash (slice + floor (uTime * 14.0)) > 1.0 - a * 0.8)
                        c.x += (hash (slice * 1.7 + floor (uTime * 14.0)) - 0.5) * a * 0.6;
                }
                else if (type < 9.5)   // Shake
                {
                    float tick = floor (uTime * 24.0);
                    c += a * 0.05 * vec2 (hash (tick) - 0.5, hash (tick + 7.0) - 0.5);
                }
                else if (isType (type, 21.0))   // VHS: wobbly lines and a rolling tracking band
                {
                    c.x += a * (0.004 * sin (c.y * 60.0 + uTime * 6.0)
                                + 0.004 * (hash (floor (c.y * 120.0) + floor (uTime * 20.0)) - 0.5));
                    float band = fract (uTime * 0.15);
                    if (abs (fract (0.5 - c.y) - band) < 0.03 * a)
                        c.x += 0.03 * a;
                }
            }
            return c;
        }

        uniform float uMediaFit;     // 0 Fill (cover, cropping), 1 Fit (all of it), 2 Stretch
        uniform float uMediaEdges;   // Params::MediaEdges: what's around the picture
        uniform vec4  uMediaCrop;    // the picture inside any black bars: left, top, right, bottom (0..1)
        float gMediaWrap = 0.0;      // 0 none, 1 mirror, 2 repeat (set by mediaColour)

        // Screen position -> position on the picture: -0.5..0.5 where the picture is.
        vec2 mediaLocal (vec2 c, float fit)
        {
            vec2 extent = uResolution / min (uResolution.x, uResolution.y);
            vec2 size = extent;   // Stretch
            if (fit < 1.5)
            {
                float height = fit < 0.5 ? max (extent.x / uMediaAspect, extent.y)
                                         : min (extent.x / uMediaAspect, extent.y);
                size = vec2 (height * uMediaAspect, height);
            }
            return c / size;
        }

        // Position on the picture -> texture coordinate: wrap past the edges, turn it the right
        // way up, skip any black bars, top row first.
        vec2 pictureUV (vec2 d)
        {
            if (gMediaWrap > 1.5)      d = fract (d + 0.5) - 0.5;
            else if (gMediaWrap > 0.5) d = 0.5 - abs (mod (d + 0.5, 2.0) - 1.0);
            else                       d = clamp (d, -0.5, 0.5);

            for (int i = 0; i < 3; ++i)
                if (float (i) < uMediaTurns - 0.5)
                    d = vec2 (-d.y, d.x);

            return mix (uMediaCrop.xy, uMediaCrop.zw, vec2 (d.x + 0.5, 0.5 - d.y));
        }

        vec2 mediaUV (vec2 c)  { return pictureUV (mediaLocal (c, uMediaFit)); }

        vec3 sampleMedia (vec2 c, float split)
        {
            vec3 col = texture2D (uMedia, mediaUV (c)).rgb;

            if (split > 0.001)   // RGB Split (and VHS colour bleed)
            {
                vec2 offset = vec2 (split * 0.025, 0.0);
                col.r = texture2D (uMedia, mediaUV (c + offset)).r;
                col.b = texture2D (uMedia, mediaUV (c - offset)).b;
            }

            return col;
        }

        float gMediaAlpha = 1.0;      // set by mediaColour: 0 outside the picture

        vec3 mediaColour (vec2 c)
        {
            c = shapeEffects (c);

            // Past the picture's edges: mirrored or repeated copies, or see-through (the scene,
            // or the blurred copy, shows there).
            bool tileEffect = false;
            for (int i = 0; i < 6; ++i)
                if (isType (uFxType[i], 6.0) && uFxAmount[i] > 0.001) tileEffect = true;
            gMediaWrap = abs (uMediaEdges - 2.0) < 0.5 ? 2.0
                       : (abs (uMediaEdges - 1.0) < 0.5 || tileEffect) ? 1.0 : 0.0;

            vec2 d = mediaLocal (c, uMediaFit);
            float border = 0.5 - max (abs (d.x), abs (d.y));
            gMediaAlpha = gMediaWrap > 0.5 ? 1.0 : smoothstep (-0.0015, 0.0015, border);

            // Lens effects need extra texture reads, so they're summed up front.
            float split = 0.0, edge = 0.0, zoomBlur = 0.0, bloom = 0.0;
            for (int i = 0; i < 6; ++i)
            {
                float type = uFxType[i];
                float a = uFxAmount[i];
                if (isType (type, 10.0)) split    += a;
                if (isType (type, 11.0)) edge     += a;
                if (isType (type, 16.0)) zoomBlur += a;
                if (isType (type, 17.0)) bloom    += a;
                if (isType (type, 21.0)) split    += a * 0.35;
            }

            vec3 col;
            if (zoomBlur > 0.001)   // Zoom Blur: average along the line to the centre
            {
                col = vec3 (0.0);
                for (int k = 0; k < 12; ++k)
                    col += sampleMedia (c * (1.0 - min (zoomBlur, 1.5) * 0.04 * float (k)), split);
                col /= 12.0;
            }
            else
            {
                col = sampleMedia (c, split);
            }

            if (edge > 0.001)    // Edge Glow: outlines lit in palette colours
            {
                vec2 e = vec2 (0.003, 0.0);
                float gx = luma (texture2D (uMedia, mediaUV (c + e.xy)).rgb) - luma (texture2D (uMedia, mediaUV (c - e.xy)).rgb);
                float gy = luma (texture2D (uMedia, mediaUV (c + e.yx)).rgb) - luma (texture2D (uMedia, mediaUV (c - e.yx)).rgb);
                float g = clamp (length (vec2 (gx, gy)) * 14.0, 0.0, 1.0);
                col = mix (col, col * 0.2, min (edge, 1.0) * 0.8) + g * edge * palette (luma (col) + uHueOffset) * 2.5;
            }

            if (bloom > 0.001)   // Bloom: bright areas glow outward
            {
                vec3 glow = vec3 (0.0);
                for (int k = 0; k < 12; ++k)
                {
                    float angle = float (k) * TAU / 12.0;
                    float radius = mod (float (k), 2.0) < 0.5 ? 0.012 : 0.028;
                    glow += max (texture2D (uMedia, mediaUV (c + radius * vec2 (cos (angle), sin (angle)))).rgb - 0.55, 0.0);
                }
                col += glow / 12.0 * bloom * 4.0;
            }

            // Colour and overlay effects, in layer order
            vec2 st = gl_FragCoord.xy / uResolution;

            for (int i = 0; i < 6; ++i)
            {
                float type = uFxType[i];
                float a = uFxAmount[i];
                if (type < 11.5 || a < 0.001) continue;

                if (isType (type, 12.0))        // Hue Shift
                    col = hueRotate (col, a);
                else if (isType (type, 13.0))   // Palette Map
                    col = mix (col, palette (luma (col) * 0.9 + uHueOffset), a);
                else if (isType (type, 14.0))   // Posterize
                {
                    float levels = mix (12.0, 2.0, a);
                    col = floor (col * levels + 0.5) / levels;
                }
                else if (isType (type, 15.0))   // Invert
                    col = mix (col, 1.0 - col, a);
                else if (isType (type, 18.0))   // Halftone: dark areas become big ink dots
                {
                    vec2 grid = mat2 (0.707, -0.707, 0.707, 0.707) * (gl_FragCoord.xy / uResolution.y * 90.0);
                    float radius = sqrt (1.0 - clamp (luma (col), 0.0, 1.0)) * 0.62;
                    float ink = smoothstep (radius, radius - 0.12, length (fract (grid) - 0.5));
                    col = mix (col, mix (col * 1.15 + 0.08, vec3 (0.04), ink), a);
                }
                else if (isType (type, 19.0))   // Scanlines
                {
                    float line = 0.5 + 0.5 * sin ((st.y * uResolution.y / 3.0 + uTime * 2.0) * PI);
                    col *= (1.0 - a * 0.6 * (1.0 - line)) * (1.0 + a * 0.15);
                }
                else if (isType (type, 20.0))   // Film Grain
                    col += (hash2 (gl_FragCoord.xy + floor (uTime * 24.0) * vec2 (17.0, 31.0)) - 0.5) * a * 0.4;
                else if (isType (type, 21.0))   // VHS: washed-out colour, noise and a bright tracking band
                {
                    float noise = hash2 (vec2 (floor (st.y * uResolution.y / 2.0), floor (uTime * 30.0)));
                    col = mix (col, vec3 (luma (col)), a * 0.25) + (noise - 0.5) * a * 0.12;
                    col += a * 0.25 * smoothstep (0.03, 0.0, abs (st.y - (1.0 - fract (uTime * 0.15))));
                }
                else if (isType (type, 22.0))   // Vignette
                {
                    vec2 v = st - 0.5;
                    v.x *= uResolution.x / uResolution.y;
                    col *= mix (1.0, smoothstep (0.85, 0.25, length (v)), a);
                }
                else if (isType (type, 23.0))   // Duotone: shadows and highlights from the palette
                {
                    vec3 shadows = palette (uHueOffset) * 0.35;
                    vec3 highlights = palette (uHueOffset + 0.5) * 1.1 + 0.1;
                    col = mix (col, mix (shadows, highlights, smoothstep (0.05, 0.95, luma (col))), a);
                }
                else if (isType (type, 24.0))   // Threshold
                    col = mix (col, vec3 (step (0.5, luma (col))), a);
                else if (isType (type, 25.0))   // Strobe
                    col = mix (col, vec3 (step (0.5, fract (uTime * 4.0))), a * 0.85);
                else if (isType (type, 26.0))   // Light Leak: warm drifting glows, screen-blended
                {
                    vec2 q = vec2 (st.x * uResolution.x / uResolution.y, st.y);
                    vec2 p1 = vec2 (0.3 + 0.3 * sin (uTime * 0.4), 0.8 + 0.1 * cos (uTime * 0.3));
                    vec2 p2 = vec2 (1.2 + 0.2 * sin (uTime * 0.27 + 1.0), 0.25 + 0.2 * sin (uTime * 0.33));
                    vec3 leak = vec3 (1.0, 0.45, 0.15) * smoothstep (0.8, 0.0, distance (q, p1))
                              + vec3 (1.0, 0.2, 0.5) * smoothstep (0.7, 0.0, distance (q, p2)) * 0.8;
                    col = 1.0 - (1.0 - clamp (col, 0.0, 1.0)) * (1.0 - clamp (leak * a, 0.0, 1.0));
                }
                else if (isType (type, 27.0))   // Scope: the live waveform drawn across the picture
                {
                    float d = abs (st.y - 0.5 - waveAt (st.x) * 0.3);
                    float line = smoothstep (0.006, 0.0, d) + 0.001 / (d + 0.004);
                    col += palette (st.x + uHueOffset) * line * a;
                }
            }

            return clamp (col, 0.0, 1.0);
        }

        // The media channel's own controls
        uniform float uMediaZoom;         // 0.5 fills the screen; lower zooms out, higher in
        uniform float uMediaAngle;        // radians, from its own Spin
        uniform vec2  uMediaOffset;       // Position, -0.5..0.5 of the screen
        uniform float uMediaWarp;
        uniform float uMediaTrails;
        uniform float uMediaBrightness;   // 0.5 = as is
        uniform float uMediaSaturation;   // 0.5 = as is

        void main()
        {
            vec2 extent = uResolution / min (uResolution.x, uResolution.y);
            vec2 uv = (gl_FragCoord.xy - 0.5 * uResolution) / min (uResolution.x, uResolution.y);

            vec2 c = uv - uMediaOffset * extent;
            float ca = cos (uMediaAngle), sa = sin (uMediaAngle);
            c = mat2 (ca, -sa, sa, ca) * c;
            c /= pow (4.0, (uMediaZoom - 0.5) * 2.0);   // a quarter to four times the size
            c += uMediaWarp * 0.1 * vec2 (sin (c.y * 5.0 + uTime), cos (c.x * 5.0 - uTime * 1.3));

            vec3 col = mediaColour (c);
            float alpha = gMediaAlpha;

            // Blurred Copy: behind the picture, the same picture filling the screen, softened
            // and dimmed, the way TV shows vertical phone video.
            if (uMediaEdges > 2.5 && alpha < 0.999)
            {
                vec2 behind = mediaLocal (c, 0.0) * 0.9;
                vec3 blur = vec3 (0.0);
                for (int k = 0; k < 16; ++k)
                {
                    float angle = float (k) * 2.39996;   // golden-angle spiral
                    float radius = 0.07 * sqrt ((float (k) + 0.5) / 16.0);
                    blur += texture2D (uMedia, pictureUV (behind + radius * vec2 (cos (angle), sin (angle)))).rgb;
                }
                col = mix (blur / 16.0 * 0.55, col, alpha);
                alpha = 1.0;
            }

            float lum = dot (col, vec3 (0.299, 0.587, 0.114));
            col = max (mix (vec3 (lum), col, uMediaSaturation * 2.0), 0.0);
            col *= uMediaBrightness * 2.0;

            // Its own trails, separate from the scene's (nothing to read with trails off)
            vec4 previous = vec4 (0.0);
            if (uMediaTrails > 0.001)
                previous = max (texture2D (uPrev, gl_FragCoord.xy / uResolution) * pow (uMediaTrails * 0.96, uFrameScale) - 0.003 * uFrameScale, 0.0);

            gl_FragColor = vec4 (max (col * alpha, previous.rgb), max (alpha, previous.a));
        }

#else   // scene pass

        // How far a pixel is through a scene change (0 old, 1 new), in the transition's pattern.
        // After projectM's transition shaders: crossfade, circle, sweep and fractal plasma.
        float transitionAmount (float progress)
        {
            float p = 0.5 - 0.5 * cos (clamp (progress, 0.0, 1.0) * PI);   // eased
            vec2 st = gl_FragCoord.xy / uResolution;
            vec2 aspect = vec2 (uResolution.x / uResolution.y, 1.0);

            if (uTransitionStyle < 0.5)
                return p;

            if (uTransitionStyle < 1.5)   // Circle: the new scene grows from the centre, or closes in from the edges
            {
                float w = 0.08;
                float r = length ((st - 0.5) * aspect) / length (aspect * 0.5);
                bool outward = uTransitionSeed.x < 0.5;
                float edge = (outward ? p : 1.0 - p) * (1.0 + w) - w;
                float inside = 1.0 - smoothstep (edge, edge + w, r);
                return outward ? inside : 1.0 - inside;
            }

            if (uTransitionStyle < 2.5)   // Sweep: a soft edge crossing the screen at a random angle
            {
                float angle = uTransitionSeed.x * TAU;
                float w = 0.1 + uTransitionSeed.y * 0.2;
                float x = dot ((st - 0.5) * aspect, vec2 (cos (angle), sin (angle))) / length (aspect) + 0.5;
                return 1.0 - smoothstep (p * (1.0 + w) - w, p * (1.0 + w), x);
            }

            // Plasma: a fractal noise pattern dissolves one scene into the other
            vec2 q = st * aspect * (3.0 + uTransitionSeed.y * 6.0) + uTransitionSeed * 37.0;
            float n = 0.0, amp = 0.5;
            for (int i = 0; i < 5; ++i)
            {
                n += valueNoise (q) * amp;
                q *= 2.03;
                amp *= 0.5;
            }
            n = clamp ((n - 0.5) * 1.6 + 0.5, 0.0, 1.0);
            return smoothstep (n - 0.08, n + 0.08, p * 1.16 - 0.08);
        }

        // The live waveform drawn over the scene, in one of several shapes.
        float waveOverlay (vec2 p, out float position)
        {
            float a = atan (p.y, p.x);
            position = abs (a) / PI;

            if (uWaveShape < 0.5)        // Ring
                return abs (length (p) - (0.7 + waveAt (position) * 0.3));

            if (uWaveShape < 1.5)        // Line, like an oscilloscope
            {
                position = clamp (p.x * 0.3 + 0.5, 0.0, 1.0);
                return abs (p.y - waveAt (position) * 0.5) + (1.0 - smoothstep (0.0, 0.08, min (position, 1.0 - position))) * 0.05;
            }

            if (uWaveShape < 2.5)        // Double line, the second mirrored
            {
                position = clamp (p.x * 0.3 + 0.5, 0.0, 1.0);
                float top = abs (p.y - 0.45 - waveAt (position) * 0.35);
                float bottom = abs (p.y + 0.45 - waveAt (1.0 - position) * 0.35);
                return min (top, bottom) + (1.0 - smoothstep (0.0, 0.08, min (position, 1.0 - position))) * 0.05;
            }

            // Spiro: a turning, petalled loop (after MilkDrop's centred spiro)
            position = fract (a / TAU + uTime * 0.05);
            float radius = 0.55 + waveAt (position) * 0.35 + 0.08 * sin (a * 5.0 - uTime * 1.3);
            return abs (length (p) - radius);
        }

        void main()
        {
            vec2 uv = (gl_FragCoord.xy - 0.5 * uResolution) / min (uResolution.x, uResolution.y);

            // Rotate and zoom
            float c = cos (uAngle), s = sin (uAngle);
            vec2 p = mat2 (c, -s, s, c) * uv * mix (3.0, 0.4, uZoom);
            vec2 p3 = p;   // 3D scenes fold and twist in 3D instead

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
            vec3 col = shade (uSceneB, p, p3);
            if (uSceneMix < 0.999)
                col = mix (shade (uSceneA, p, p3), col, transitionAmount (uSceneMix));

            // Waveform overlay ring
            if (uWaveAmount > 0.01)
            {
                float x;
                float d = waveOverlay (p, x);
                col += palette (x + uHueOffset + 0.5) * uWaveAmount * smoothstep (0.02, 0.0, d) * 1.5;
            }

            float lum = dot (col, vec3 (0.299, 0.587, 0.114));
            col = mix (vec3 (lum), col, uSaturation * 1.5);
            col *= uBrightness * 1.8;

            // Echo: the last frame, moved the way MilkDrop's warp mesh moves it (after projectM's
            // PresetWarpVertexShader): zoom with a curve, stretch about the centre, the warp
            // field, rotation about the centre, then drift. Then faded, behind the new frame.
            // With trails off there's nothing to bring back, so all of it is skipped.
            // Each move is a 60th of a second's worth, scaled by this frame's length
            // (uFrameScale), so the echo looks the same at any frame rate: on a 120 Hz screen
            // and a 60 Hz projector alike.
            vec3 previous = vec3 (0.0);
            if (uTrails > 0.001)
            {
                vec2 st = gl_FragCoord.xy / uResolution;
                vec2 aspect = vec2 (uResolution.x / uResolution.y, 1.0);
                vec2 pos = st * 2.0 - 1.0;
                vec2 centre = (uEchoCentre - 0.5) * aspect;

                float rad = length (pos * aspect) / length (aspect);   // 0 in the middle, 1 in the corners
                float zoom = 1.0 + (uEchoZoom - 0.5) * 0.06;
                vec2 q = (st - 0.5) * aspect / pow (zoom, pow (uEchoCurve, rad * 2.0 - 1.0) * uFrameScale);

                q = (q - centre) / pow (uEchoStretch, vec2 (uFrameScale)) + centre;

                vec4 f = uWarpFactors;
                q.x += uEchoWarp * uFrameScale * 0.0035 * sin (uWarpTime * 0.333 + uWarpScaleInverse * (pos.x * f.x - pos.y * f.w));
                q.y += uEchoWarp * uFrameScale * 0.0035 * cos (uWarpTime * 0.375 - uWarpScaleInverse * (pos.x * f.z + pos.y * f.y));
                q.x += uEchoWarp * uFrameScale * 0.0035 * cos (uWarpTime * 0.753 - uWarpScaleInverse * (pos.x * f.y - pos.y * f.z));
                q.y += uEchoWarp * uFrameScale * 0.0035 * sin (uWarpTime * 0.825 + uWarpScaleInverse * (pos.x * f.x + pos.y * f.w));

                float tw = (uEchoTwist - 0.5) * 0.08 * uFrameScale;
                q = mat2 (cos (tw), -sin (tw), sin (tw), cos (tw)) * (q - centre) + centre;
                q -= uEchoDrift * uFrameScale;
                q += uWarp * uFrameScale * 0.004 * vec2 (sin (st.y * 12.0 + uTime * 2.0), cos (st.x * 12.0 + uTime * 1.7));

                previous = texture2D (uPrev, q / aspect + 0.5).rgb;
                previous = max (previous * pow (uTrails * 0.96, uFrameScale) - 0.003 * uFrameScale, 0.0);

                // Darken Centre: a faint dark diamond in the middle each frame, so zooming in
                // doesn't burn a bright spot there (MilkDrop's darken_center).
                if (uDarkenCentre > 0.5)
                {
                    vec2 d = abs ((st - 0.5) * aspect) / 0.035;
                    previous *= 1.0 - min (1.0, (3.0 / 32.0) * uFrameScale) * max (0.0, 1.0 - (d.x + d.y));
                }
            }

            gl_FragColor = vec4 (max (col, previous), 1.0);
        }
#endif
    )";

    // Lays the media channel over the scene channel.
    const char* compositeFragmentShader = R"(
        uniform sampler2D uScene;
        uniform sampler2D uMediaImage;   // premultiplied by its coverage (alpha)
        uniform vec2  uResolution;
        uniform float uSceneOn;          // 0 in Media-only mode
        uniform float uOpacity;
        uniform float uBlend;            // Params::mediaBlendNames

        void main()
        {
            vec2 st = gl_FragCoord.xy / uResolution;
            vec3 s = uSceneOn > 0.5 ? texture2D (uScene, st).rgb : vec3 (0.0);
            vec4 m = texture2D (uMediaImage, st);
            float a = clamp (m.a * uOpacity, 0.0, 1.0);
            vec3 c = m.a > 0.0001 ? m.rgb / m.a : vec3 (0.0);   // un-premultiply for blending

            vec3 blended;
            if (uBlend < 0.5)      blended = 1.0 - (1.0 - clamp (s, 0.0, 1.0)) * (1.0 - clamp (c, 0.0, 1.0));   // Screen
            else if (uBlend < 1.5) blended = s + c;            // Add
            else if (uBlend < 2.5) blended = c;                // Normal
            else if (uBlend < 3.5) blended = s * c;            // Multiply
            else if (uBlend < 4.5) blended = abs (s - c);      // Difference
            else                   blended = max (s, c);       // Lighten

            gl_FragColor = vec4 (mix (s, blended, a), 1.0);
        }
    )";

    // Layer B: a second picture mixed into layer A's, in A's own frame (upright, any black bars
    // cropped away), so the media channel's zoom, spin, effects and trails then move both
    // together. B fills the frame, keeping its proportions, at its own zoom and position.
    const char* layerMixFragmentShader = R"(
        uniform sampler2D uA;
        uniform sampler2D uB;
        uniform vec2  uSize;        // this picture's size in pixels (A's proportions)
        uniform float uATurns;      // clockwise quarter turns to stand A upright
        uniform vec4  uACrop;       // A without its black bars: left, top, right, bottom (0..1)
        uniform float uBTurns;
        uniform float uBAspect;     // B's width / height, upright
        uniform float uBZoom;       // 0.5 fills the frame
        uniform vec2  uBOffset;     // -0.5..0.5 of the frame
        uniform float uBOpacity;
        uniform float uBBlend;      // Params::layerBBlendNames

        // Upright position (-0.5..0.5, y up) -> texture coordinate, as the media pass does.
        vec2 turned (vec2 d, float turns)
        {
            for (int i = 0; i < 3; ++i)
                if (float (i) < turns - 0.5)
                    d = vec2 (-d.y, d.x);
            return d;
        }

        float luma (vec3 c) { return dot (c, vec3 (0.299, 0.587, 0.114)); }

        void main()
        {
            // Top row first, like the textures the media pass reads: y up, from the top.
            vec2 st = gl_FragCoord.xy / uSize;
            vec2 d = vec2 (st.x - 0.5, 0.5 - st.y);

            vec2 da = turned (d, uATurns);
            vec3 a = texture2D (uA, mix (uACrop.xy, uACrop.zw, vec2 (da.x + 0.5, 0.5 - da.y))).rgb;

            float aspect = uSize.x / uSize.y;
            vec2 p = (d - uBOffset) * vec2 (aspect, 1.0);
            p /= pow (4.0, (uBZoom - 0.5) * 2.0);
            float h = max (aspect / uBAspect, 1.0);   // B covers the frame
            vec2 db = p / vec2 (h * uBAspect, h);
            float inside = step (abs (db.x), 0.5) * step (abs (db.y), 0.5);
            db = turned (db, uBTurns);
            vec3 b = texture2D (uB, vec2 (db.x + 0.5, 0.5 - db.y)).rgb;

            vec3 blended;
            if (uBBlend < 0.5)      blended = b;                                   // Normal
            else if (uBBlend < 1.5) blended = a + b;                               // Add
            else if (uBBlend < 2.5) blended = 1.0 - (1.0 - a) * (1.0 - b);         // Screen
            else if (uBBlend < 3.5) blended = a * b;                               // Multiply
            else if (uBBlend < 4.5) blended = mix (2.0 * a * b, 1.0 - 2.0 * (1.0 - a) * (1.0 - b), step (0.5, a));   // Overlay
            else if (uBBlend < 5.5) blended = abs (a - b);                         // Difference
            else if (uBBlend < 6.5) blended = max (a, b);                          // Lighten
            else if (uBBlend < 7.5) blended = min (a, b);                          // Darken
            else                    blended = b;                                   // Luma Key: B's bright parts only

            float alpha = clamp (uBOpacity, 0.0, 1.0) * inside;
            if (uBBlend > 7.5)
                alpha *= smoothstep (0.12, 0.4, luma (b));

            gl_FragColor = vec4 (mix (a, clamp (blended, 0.0, 1.0), alpha), 1.0);
        }
    )";

    // The final picture: MilkDrop's composite stage (video echo, corner tint, filters), then
    // vignette and flash. This only changes what's shown, not the feedback.
    const char* presentFragmentShader = R"(
        uniform sampler2D uImage;
        uniform vec2  uResolution;
        uniform float uFlash;
        uniform float uVideoEcho;       // 0..1: how much of the zoomed, flipped copy
        uniform float uVideoEchoZoom;
        uniform float uVideoEchoOrient; // 0 normal, 1 flip x, 2 flip y, 3 both
        uniform float uCornerTint;
        uniform vec3  uShade[4];        // corner tints: top left, top right, bottom left, bottom right
        uniform vec4  uFilters;         // brighten, darken, solarize, invert (0 or 1)
        uniform float uPunch;           // Perform pads: Zoom Punch 0..1
        uniform float uInvert;          //   Invert 0 or 1
        uniform float uWhite;           //   White Flash 0..1
        uniform float uDark;            //   strobe and blackout: 1 = black

        void main()
        {
            vec2 st = gl_FragCoord.xy / uResolution;
            vec2 uv = (st - 0.5) / (1.0 + uPunch * 0.35) + 0.5;   // Zoom Punch: a quick push in
            vec3 col = texture2D (uImage, uv).rgb;

            if (uVideoEcho > 0.001)
            {
                vec2 e = (uv - 0.5) / uVideoEchoZoom + 0.5;
                if (mod (uVideoEchoOrient, 2.0) > 0.5) e.x = 1.0 - e.x;
                if (uVideoEchoOrient > 1.5)            e.y = 1.0 - e.y;
                col = mix (col, texture2D (uImage, e).rgb, uVideoEcho);
            }

            if (uCornerTint > 0.001)
            {
                vec3 shade = mix (mix (uShade[2], uShade[3], st.x), mix (uShade[0], uShade[1], st.x), st.y);
                col *= mix (vec3 (1.0), shade, uCornerTint);
            }

            vec2 vig = st - 0.5;
            vig.x *= uResolution.x / uResolution.y;
            col *= 1.0 - 0.5 * dot (vig, vig);
            col = col * (1.0 + uFlash * 1.5) + uFlash * 0.12;   // brighten what's there, plus a little white

            // MilkDrop's filters, as its blend passes compute them
            if (dot (uFilters, vec4 (1.0)) > 0.5)
            {
                col = clamp (col, 0.0, 1.0);
                if (uFilters.x > 0.5) col = 1.0 - (1.0 - col) * (1.0 - col);   // brighten
                if (uFilters.y > 0.5) col = col * col;                         // darken
                if (uFilters.z > 0.5) col = 2.0 * col * (1.0 - col);           // solarize
                if (uFilters.w > 0.5) col = 1.0 - col;                         // invert
            }

            col = mix (col, 1.0 - clamp (col, 0.0, 1.0), uInvert);
            col = mix (col, vec3 (1.0), uWhite);
            col *= 1.0 - uDark;

            gl_FragColor = vec4 (col, 1.0);
        }
    )";

    // Launch transitions (see Launcher): the picture kept when a launch went gives way to the
    // live one, in a pattern.
    const char* transitionFragmentShader = R"(
        uniform sampler2D uImage;      // the new look, live
        uniform sampler2D uSnapshot;   // the old one, kept when the launch went
        uniform vec2  uResolution;
        uniform float uProgress;       // 0 old .. 1 new
        uniform float uStyle;          // Params::launchTransitionNames: 1 Fade .. 7 Plasma
        uniform vec2  uSeed;

        const float TAU = 6.2831853;

        float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
        float noise (vec2 p)
        {
            vec2 i = floor (p), f = fract (p);
            f = f * f * (3.0 - 2.0 * f);
            return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), f.x),
                        mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), f.x), f.y);
        }

        // Where a 0..1 field has been passed by the progress, with a soft edge.
        float reveal (float field, float soft)
        {
            return smoothstep (field - soft, field + soft, uProgress * (1.0 + 2.0 * soft) - soft);
        }

        void main()
        {
            vec2 st = gl_FragCoord.xy / uResolution;
            vec2 aspect = vec2 (uResolution.x / uResolution.y, 1.0);
            float p = clamp (uProgress, 0.0, 1.0);
            vec3 oldCol = texture2D (uSnapshot, st).rgb;
            vec3 newCol = texture2D (uImage, st).rgb;
            float m = p;

            if (uStyle < 1.5)        // Fade
            {
                m = smoothstep (0.0, 1.0, p);
            }
            else if (uStyle < 2.5)   // Wipe: a soft edge crossing the screen at a random angle
            {
                float a = uSeed.x * TAU;
                vec2 dir = vec2 (cos (a), sin (a));
                float field = dot (st - 0.5, dir) / (abs (dir.x) + abs (dir.y)) + 0.5;
                m = reveal (field, 0.05);
            }
            else if (uStyle < 3.5)   // Circle: grows from the middle, or closes in from the edges
            {
                float d = length ((st - 0.5) * aspect) / length (0.5 * aspect);
                m = reveal (uSeed.x < 0.5 ? d : 1.0 - d, 0.04);
            }
            else if (uStyle < 4.5)   // Dissolve: speckles in clumps
            {
                float field = mix (noise (st * aspect * 9.0 + uSeed * 40.0), hash (floor (gl_FragCoord.xy / 2.0) + uSeed * 97.0), 0.55);
                m = reveal (field, 0.06);
            }
            else if (uStyle < 5.5)   // Zoom: the old look rushes past, the new one settles in
            {
                float e = smoothstep (0.0, 1.0, p);
                oldCol = texture2D (uSnapshot, (st - 0.5) / (1.0 + e * 0.9) + 0.5).rgb;
                newCol = texture2D (uImage, (st - 0.5) / (0.8 + 0.2 * e) + 0.5).rgb;
                m = smoothstep (0.2, 0.8, p);
            }
            else if (uStyle < 6.5)   // Glitch: bands jump to the new look, shifted, with split colour
            {
                float rows = 14.0 + floor (uSeed.y * 30.0);
                float band = floor (st.y * rows);
                float jitter = floor (p * 12.0);
                float shift = (hash (vec2 (band, jitter + 7.0) + uSeed) - 0.5) * 0.12 * sin (p * 3.14159);
                vec2 g = vec2 (st.x + shift, st.y);
                float split = 0.012 * sin (p * 3.14159);
                oldCol = texture2D (uSnapshot, g).rgb;
                newCol = vec3 (texture2D (uImage, g + vec2 (split, 0.0)).r, texture2D (uImage, g).g, texture2D (uImage, g - vec2 (split, 0.0)).b);
                m = step (hash (vec2 (band, jitter) + uSeed * 53.0), p * 1.15 - 0.05);
                if (p > 0.97) { newCol = texture2D (uImage, st).rgb; m = 1.0; }
            }
            else                     // Plasma: a cloudy edge
            {
                vec2 q = st * aspect * 3.0 + uSeed * 37.0;
                float field = 0.5 * noise (q) + 0.3 * noise (q * 2.1) + 0.2 * noise (q * 4.3);
                m = reveal (clamp ((field - 0.2) / 0.6, 0.0, 1.0), 0.05);
            }

            gl_FragColor = vec4 (mix (oldCol, newCol, m), 1.0);
        }
    )";

    // Logo and text overlays: a textured rectangle, premultiplied alpha.
    const char* overlayVertexShader = R"(
        attribute vec2 position;
        uniform vec4 uRect;     // left, bottom, right, top in clip space
        uniform float uAngle;   // turned about its centre (text Wobble)
        uniform float uAspect;  // the screen's width / height, so turning keeps its shape
        varying vec2 vUv;
        void main()
        {
            vec2 t = position * 0.5 + 0.5;
            vUv = vec2 (t.x, 1.0 - t.y);   // pictures are stored top row first
            vec2 p = mix (uRect.xy, uRect.zw, t);
            vec2 centre = (uRect.xy + uRect.zw) * 0.5;
            vec2 q = (p - centre) * vec2 (uAspect, 1.0);
            q = mat2 (cos (uAngle), sin (uAngle), -sin (uAngle), cos (uAngle)) * q;
            gl_Position = vec4 (centre + q / vec2 (uAspect, 1.0), 0.0, 1.0);
        }
    )";

    const char* overlayFragmentShader = R"(
        uniform sampler2D uImage;
        uniform float uOpacity;
        uniform vec3  uTint;     // text: drawn white, so this is its colour (shadows stay dark)
        uniform float uGlitch;   // text Glitch: slices jump sideways, colours split
        uniform float uSeed;
        varying vec2 vUv;
        void main()
        {
            vec2 uv = vUv;
            vec4 c;
            if (uGlitch > 0.001)
            {
                float slice = floor (uv.y * 14.0);
                float h = fract (sin (slice * 12.9898 + uSeed * 78.233) * 43758.5453);
                if (h > 0.55)
                    uv.x += (h - 0.775) * uGlitch * 0.6;
                float split = uGlitch * 0.025;
                c = texture2D (uImage, uv);
                vec4 r = texture2D (uImage, uv + vec2 (split, 0.0));
                vec4 b = texture2D (uImage, uv - vec2 (split, 0.0));
                c = vec4 (r.r, c.g, b.b, max (c.a, max (r.a, b.a)));
            }
            else
            {
                c = texture2D (uImage, uv);
            }
            gl_FragColor = vec4 (c.rgb * uTint, c.a) * uOpacity;
        }
    )";

    // Pictures are stored B, G, R, A in memory. Described this way, macOS copies them to and
    // from the GPU directly instead of converting each pixel (the same bytes on any Mac).
    constexpr GLenum bgraPixels = GL_UNSIGNED_INT_8_8_8_8_REV;

    // Uploads an overlay picture when it has changed (its id), with mipmaps so it's smooth
    // when shown small.
    void uploadPicture (juce::uint32& texture, juce::uint32& textureId, juce::uint32 id, const Overlays::Picture* picture)
    {
        if (textureId == id)
            return;

        textureId = id;
        if (picture == nullptr)
            return;

        if (texture == 0)
            glGenTextures (1, &texture);

        glBindTexture (GL_TEXTURE_2D, texture);
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, picture->frame.width, picture->frame.height, 0,
                      GL_BGRA, bgraPixels, picture->frame.pixels.data());
        glGenerateMipmap (GL_TEXTURE_2D);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    // Projection mapping: the finished picture drawn onto each surface's mesh (ProjectionMap
    // builds them), each showing its part of the picture. While editing, grids show over them:
    // bright on the selected surface, faint on the others, and hidden surfaces dimmed.
    const char* mapVertexShader = R"(
        attribute vec4 position;   // xy: stage pixels (y downward); zw: place on the picture
        attribute vec2 local;      // place on this surface (0..1), for its grid
        uniform vec2 uView;
        varying vec2 vUv;
        varying vec2 vLocal;
        void main()
        {
            vUv = position.zw;
            vLocal = local;
            gl_Position = vec4 (position.x / uView.x * 2.0 - 1.0, 1.0 - position.y / uView.y * 2.0, 0.0, 1.0);
        }
    )";

    const char* mapFragmentShader = R"(
        uniform sampler2D uImage;
        uniform float uEditing;    // 1: grids and borders
        uniform float uSelected;   // 1: this is the selected surface
        uniform float uHidden;     // 1: switched off (only drawn while editing)
        uniform float uMask;       // 1: a mask, drawn black over the picture
        uniform vec4  uSoft;       // soft edges: left, right, bottom, top (0..0.5 of the surface)
        uniform float uSoftCurve;  // the fade's curve
        varying vec2 vUv;
        varying vec2 vLocal;

        float ramp (float d, float width) { return width > 0.0005 ? clamp (d / width, 0.0, 1.0) : 1.0; }

        void main()
        {
            // Soft edges: the picture (or a mask's black) fades out toward its edges.
            float edge = ramp (vLocal.x, uSoft.x) * ramp (1.0 - vLocal.x, uSoft.y)
                       * ramp (vLocal.y, uSoft.z) * ramp (1.0 - vLocal.y, uSoft.w);
            edge = pow (smoothstep (0.0, 1.0, edge), uSoftCurve);

            vec3 col = uMask > 0.5 ? vec3 (0.0) : texture2D (uImage, vUv).rgb * (uHidden > 0.5 ? 0.15 : 1.0);
            float alpha = edge;

            if (uEditing > 0.5)
            {
                vec2 cells = vLocal * 8.0;
                vec2 g = abs (fract (cells + 0.5) - 0.5) / max (fwidth (cells), vec2 (1.0e-4));
                float line = 1.0 - clamp (min (g.x, g.y), 0.0, 1.0);
                vec2 e = min (vLocal, 1.0 - vLocal) / max (fwidth (vLocal), vec2 (1.0e-6));
                float border = 1.0 - clamp (min (e.x, e.y) - 1.5, 0.0, 1.0);
                vec3 tint = uSelected > 0.5 ? vec3 (0.24, 0.55, 1.0) : vec3 (0.75, 0.78, 0.85);
                if (uMask > 0.5)
                {
                    tint = uSelected > 0.5 ? vec3 (1.0, 0.35, 0.3) : vec3 (0.85, 0.45, 0.45);
                    col = vec3 (0.25, 0.02, 0.03) * (0.4 + 0.6 * edge);   // see-through red, so it can be placed
                    alpha = 0.7;
                }
                float strength = uSelected > 0.5 ? 0.7 : 0.25;
                float mark = max (line * strength, border * (uSelected > 0.5 ? 1.0 : 0.6));
                col = mix (col * (uSelected > 0.5 ? 0.55 : 0.8), tint, mark);
                alpha = max (alpha, mark);
            }

            gl_FragColor = vec4 (col * alpha, alpha);   // premultiplied: drawn over what's below
        }
    )";

    // The handles over the stage while editing. The selected surface's corners (white, larger)
    // and edge points (pale blue); the other surfaces' corners small and grey; the selected
    // handle amber.
    const char* handleFragmentShader = R"(
        uniform vec2  uHandles[64];   // screen pixels (bottom-up)
        uniform float uStyles[64];    // 0: corner, 1: edge point, 2: another surface's corner
        uniform float uCount;
        uniform float uSelected;

        void main()
        {
            vec4 col = vec4 (0.0);
            for (int i = 0; i < 64; ++i)
            {
                if (float (i) >= uCount)
                    break;

                float style = uStyles[i];
                bool selected = abs (float (i) - uSelected) < 0.5;
                float r = style < 0.5 ? (selected ? 15.0 : 11.0) : (style < 1.5 ? (selected ? 12.0 : 8.0) : 7.0);
                float d = length (gl_FragCoord.xy - uHandles[i]);
                vec3 tint = selected ? vec3 (1.0, 0.7, 0.25)
                          : (style < 0.5 ? vec3 (1.0) : (style < 1.5 ? vec3 (0.55, 0.8, 1.0) : vec3 (0.6, 0.62, 0.68)));
                float ring = smoothstep (r + 1.0, r, d);
                float hole = smoothstep (r - 3.0, r - 4.0, d);
                col = mix (col, vec4 (mix (tint, vec3 (0.06), hole), 1.0), ring);
            }
            gl_FragColor = col;
        }
    )";

    juce::Vector3D<float> toVector (juce::Colour c)
    {
        return { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() };
    }

    // 3D models: drawn into their own buffer, which then becomes the media picture, so
    // the effect layers, trails and blending all apply to them.
    const char* modelVertexShader = R"(
        attribute vec3 position;
        attribute vec3 normal;
        attribute vec2 uv;
        attribute vec4 colour;
        uniform mat4  uProjection;
        uniform mat4  uModelView;
        uniform float uScale;
        uniform float uTime;
        uniform float uWobble;
        uniform float uLow;
        uniform float uPointSize;
        varying vec3  vNormal;
        varying vec3  vView;
        varying float vHeight;
        varying vec2  vUV;
        varying vec4  vColour;

        void main()
        {
            vUV = uv;
            vColour = colour;

            // Wobble: the surface ripples along its normals, harder with the bass.
            float ripple = sin (dot (position, vec3 (7.1, 5.3, 6.7)) + uTime * 4.0)
                         * sin (dot (position, vec3 (-3.7, 8.9, 2.3)) - uTime * 3.1);
            vec3 p = position + normal * ripple * uWobble * 0.18 * (0.35 + uLow * 1.3);

            vec4 viewPosition = uModelView * vec4 (p * uScale, 1.0);
            vNormal = (uModelView * vec4 (normal, 0.0)).xyz;
            vView = -viewPosition.xyz;
            vHeight = p.y;
            gl_Position = uProjection * viewPosition;
            gl_PointSize = uPointSize;
        }
    )";

    const char* modelFragmentShader = R"(
        uniform vec3  uStops[6];
        uniform float uHueOffset;
        uniform float uStyle;     // 0 shaded, 1 wireframe, 2 points, 3 x-ray, 4 original
        uniform float uHigh;
        uniform sampler2D uTexture;
        uniform float uHasTexture;
        uniform vec4  uBaseColour;
        varying vec3  vNormal;
        varying vec3  vView;
        varying float vHeight;
        varying vec2  vUV;
        varying vec4  vColour;

        vec3 palette (float t)
        {
            t = fract (t) * 6.0;
            int i = int (t);
            int j = i < 5 ? i + 1 : 0;
            return mix (uStops[i], uStops[j], fract (t));
        }

        void main()
        {
            vec3 n = normalize (vNormal);
            vec3 v = normalize (vView);
            if (dot (n, v) < 0.0) n = -n;   // light both sides of thin surfaces

            vec3 light = normalize (vec3 (0.5, 0.8, 0.6));
            float diffuse = max (dot (n, light), 0.0);
            float rim = pow (1.0 - max (dot (n, v), 0.0), 3.0);
            float specular = pow (max (dot (reflect (-light, n), v), 0.0), 24.0);

            vec3 col;
            if (uStyle > 3.5)        // Original: the file's own colours and textures, gently lit
            {
                vec3 albedo = uBaseColour.rgb * vColour.rgb;
                if (uHasTexture > 0.5)
                    albedo *= texture2D (uTexture, vUV).rgb;
                col = albedo * (0.35 + 0.65 * diffuse) + specular * 0.2 + rim * albedo * 0.25;
            }
            else if (uStyle > 2.5)   // X-Ray: glowing edges, added together
                col = palette (rim * 0.5 + uHueOffset + 0.3) * (rim * 1.4 + 0.03);
            else if (uStyle > 0.5)   // Wireframe / Points: bright lines
                col = palette (vHeight * 0.3 + uHueOffset) * 1.3;
            else                     // Shaded with the palette, a highlight and a rim light
                col = palette (vHeight * 0.25 + diffuse * 0.2 + uHueOffset) * (0.18 + 0.82 * diffuse)
                    + specular * 0.5 + rim * palette (uHueOffset + 0.5) * (0.35 + uHigh);

            gl_FragColor = vec4 (col, 1.0);
        }
    )";

    // Compile errors from this thread's last shader builds, shown on screen if anything fails.
    thread_local juce::String shaderErrorLog;

    std::unique_ptr<juce::OpenGLShaderProgram> buildModelProgram (juce::OpenGLContext& context)
    {
        auto program = std::make_unique<juce::OpenGLShaderProgram> (context);

        if (! program->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (modelVertexShader))
            || ! program->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (modelFragmentShader)))
        {
            shaderErrorLog << "Model shader: " << program->getLastError() << "\n";
            return {};
        }

        glBindAttribLocation (program->getProgramID(), 0, "position");
        glBindAttribLocation (program->getProgramID(), 1, "normal");
        glBindAttribLocation (program->getProgramID(), 2, "uv");
        glBindAttribLocation (program->getProgramID(), 3, "colour");

        if (! program->link())
        {
            shaderErrorLog << "Model shader link: " << program->getLastError() << "\n";
            return {};
        }

        return program;
    }

    std::unique_ptr<juce::OpenGLShaderProgram> buildProgram (juce::OpenGLContext& context, const char* fragment,
                                                             const char* vertex = vertexShader)
    {
        auto program = std::make_unique<juce::OpenGLShaderProgram> (context);

        if (! program->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (vertex))
            || ! program->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (fragment)))
        {
            shaderErrorLog << "Shader: " << program->getLastError() << "\n";
            return {};
        }

        glBindAttribLocation (program->getProgramID(), 0, "position");   // both programs share the quad

        if (! program->link())
        {
            shaderErrorLog << "Shader link: " << program->getLastError() << "\n";
            return {};
        }

        return program;
    }
}

//==============================================================================
VisualizerComponent::VisualizerComponent (LumenProcessor& p, bool isStageView)
    : processor (p), stageView (isStageView)
{
    setOpaque (false);   // paint() only draws an overlay; OpenGL fills the background
    setWantsKeyboardFocus (true);

    context.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
    context.setRenderer (this);
    context.setContinuousRepainting (true);
    context.setComponentPaintingEnabled (! stageView);   // overlays from paint(); never on stage
    context.attachTo (*this);

    lastMouseMove = juce::Time::getMillisecondCounterHiRes();

    startTimerHz (15);
}

VisualizerComponent::~VisualizerComponent()
{
    stopTimer();
    context.detach();
}

void VisualizerComponent::resized()
{
    if (stageView && getHeight() > 0)
        processor.stageAspect.store ((float) getWidth() / (float) getHeight());   // new mapping surfaces come out square

    logicalWidth.store  (getWidth());
    logicalHeight.store (getHeight());
}

void VisualizerComponent::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    mouseMove (e);

    // Projection mapping: grab a handle of the selected surface, or a corner of another one
    // (which selects it), or failing that the body of a surface, to move it as a whole.
    if (isEditingMap())
    {
        const auto layout = processor.getProjectionLayout();
        const juce::Point<float> size ((float) getWidth(), (float) getHeight());
        const auto current = juce::jlimit (0, (int) layout.surfaces.size() - 1, processor.mapSurface.load());
        auto toPixels = [&] (juce::Point<float> p) { return juce::Point<float> (p.x * size.x, p.y * size.y); };

        dragHandle = -1;
        dragSurface = -1;
        auto best = 40.0f;   // pixels: further than this, no handle is grabbed

        const auto& shape = layout.surfaces[(size_t) current].shape;
        for (int i = 0; i < shape.numHandles(); ++i)
        {
            const auto at = toPixels (shape.getHandle (i));
            const auto distance = e.position.getDistanceFrom (at) - (ProjectionMap::isCorner (i) ? 4.0f : 0.0f);   // corners win ties
            if (distance < best) { best = distance; dragSurface = current; dragHandle = i; dragOffset = at - e.position; }
        }

        if (dragSurface < 0)
        {
            best = 24.0f;
            for (int k = 0; k < (int) layout.surfaces.size(); ++k)
            {
                for (int i = 0; i < 4 && k != current; ++i)
                {
                    const auto at = toPixels (layout.surfaces[(size_t) k].shape.corners[(size_t) i]);
                    if (const auto distance = e.position.getDistanceFrom (at); distance < best)
                    {
                        best = distance; dragSurface = k; dragHandle = i; dragOffset = at - e.position;
                    }
                }
            }
        }

        if (dragSurface < 0)   // the body: the selected surface if it's under the pointer, else the one on top
        {
            const juce::Point<float> at (e.position.x / size.x, e.position.y / size.y);
            dragSurface = shape.contains (at) ? current : layout.surfaceAt (at);
            dragHandle = -1;
            lastDragPosition = e.position;
        }

        if (dragSurface >= 0)
        {
            if (dragSurface != current)
                ++processor.mapVersion;   // the handles change
            processor.mapSurface.store (dragSurface);
            processor.mapSelected.store (dragHandle);
        }
        return;
    }

    if (showingPaused)   // click the paused preview to bring it back
        processor.previewPaused.store (false);
}

void VisualizerComponent::mouseMove (const juce::MouseEvent&)
{
    lastMouseMove = juce::Time::getMillisecondCounterHiRes();

    if (cursorHidden)
    {
        cursorHidden = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
    }
}

void VisualizerComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEditingMap() || dragSurface < 0)
        return;

    if (dragHandle >= 0)
    {
        moveMapHandle (dragSurface, dragHandle, e.position + dragOffset);
        return;
    }

    // The whole surface, by however far the pointer has moved.
    auto layout = processor.getProjectionLayout();
    if (! juce::isPositiveAndBelow (dragSurface, (int) layout.surfaces.size()))
        return;

    const auto delta = e.position - lastDragPosition;
    lastDragPosition = e.position;
    layout.surfaces[(size_t) dragSurface].shape.translate ({ delta.x / (float) juce::jmax (1, getWidth()),
                                                             delta.y / (float) juce::jmax (1, getHeight()) });
    processor.setProjectionLayout (layout);
}

void VisualizerComponent::mouseUp (const juce::MouseEvent&)
{
    dragHandle = -1;
    dragSurface = -1;
}

bool VisualizerComponent::isEditingMap() const
{
    return stageView && processor.mapEnabled.load() && processor.mapEditing.load();
}

// Moves one surface's handle to a point in this component's coordinates.
void VisualizerComponent::moveMapHandle (int surface, int handle, juce::Point<float> position)
{
    auto layout = processor.getProjectionLayout();
    if (! juce::isPositiveAndBelow (surface, (int) layout.surfaces.size()))
        return;

    auto& shape = layout.surfaces[(size_t) surface].shape;
    if (! juce::isPositiveAndBelow (handle, shape.numHandles()))
        return;

    shape.moveHandle (handle, { position.x / (float) juce::jmax (1, getWidth()), position.y / (float) juce::jmax (1, getHeight()) });
    processor.setProjectionLayout (layout);
}

void VisualizerComponent::mouseDoubleClick (const juce::MouseEvent& e)
{
    // Projection mapping: double-click an edge to add a point there (the selected surface's
    // edges first, then the others').
    if (isEditingMap())
    {
        auto layout = processor.getProjectionLayout();
        const auto width = (float) juce::jmax (1, getWidth()), height = (float) juce::jmax (1, getHeight());
        const auto current = juce::jlimit (0, (int) layout.surfaces.size() - 1, processor.mapSurface.load());

        std::vector<int> order { current };
        for (int k = 0; k < (int) layout.surfaces.size(); ++k)
            if (k != current)
                order.push_back (k);

        for (auto k : order)
        {
            const auto added = layout.surfaces[(size_t) k].shape.addPointNear ({ e.position.x / width, e.position.y / height }, 24.0f, width, height);
            if (added >= 0)
            {
                processor.setProjectionLayout (layout);
                processor.mapSurface.store (k);
                processor.mapSelected.store (added);
                break;
            }
        }
        return;
    }

    if (onDoubleClick)
        onDoubleClick();
}

// MilkDrop-like shortcuts. These work in the pop-out window and the standalone app;
// inside a DAW the host may keep some keys for itself.
bool VisualizerComponent::keyPressed (const juce::KeyPress& key)
{
    const auto code = key.getKeyCode();
    const auto ch   = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());

    // Projection mapping: arrows nudge the selected handle, or the whole surface when no handle
    // is selected (Shift: further). Tab picks the next handle, Shift-Tab the next surface,
    // Delete removes an edge point, Return finishes.
    if (isEditingMap())
    {
        const auto shift = key.getModifiers().isShiftDown();
        const auto step = shift ? 10.0f : 1.0f;
        auto layout = processor.getProjectionLayout();
        const auto surface = juce::jlimit (0, (int) layout.surfaces.size() - 1, processor.mapSurface.load());
        auto& shape = layout.surfaces[(size_t) surface].shape;
        const auto selected = juce::jlimit (-1, shape.numHandles() - 1, processor.mapSelected.load());
        juce::Point<float> move;

        if      (code == juce::KeyPress::leftKey)   move = { -step, 0.0f };
        else if (code == juce::KeyPress::rightKey)  move = { step, 0.0f };
        else if (code == juce::KeyPress::upKey)     move = { 0.0f, -step };
        else if (code == juce::KeyPress::downKey)   move = { 0.0f, step };
        else if (code == juce::KeyPress::returnKey) { processor.mapEditing.store (false); return true; }
        else if (code == juce::KeyPress::tabKey)
        {
            if (shift)
            {
                processor.mapSurface.store ((surface + 1) % (int) layout.surfaces.size());
                processor.mapSelected.store (-1);
                ++processor.mapVersion;
            }
            else
            {
                processor.mapSelected.store ((selected + 1) % shape.numHandles());
            }
            return true;
        }
        else if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
        {
            if (selected >= 0 && shape.removeHandle (selected))
            {
                processor.setProjectionLayout (layout);
                processor.mapSelected.store (selected - 1 >= 4 ? selected - 1 : -1);
            }
            return true;
        }

        if (! move.isOrigin())
        {
            if (selected < 0)
            {
                shape.translate ({ move.x / (float) juce::jmax (1, getWidth()), move.y / (float) juce::jmax (1, getHeight()) });
                processor.setProjectionLayout (layout);
            }
            else
            {
                const auto h = shape.getHandle (selected);
                moveMapHandle (surface, selected, juce::Point<float> (h.x * (float) getWidth(), h.y * (float) getHeight()) + move);
            }
            return true;
        }
    }

    if (code == juce::KeyPress::spaceKey || code == juce::KeyPress::rightKey) processor.stepChoice (Params::scene, 1);
    else if (code == juce::KeyPress::leftKey)                                  processor.stepChoice (Params::scene, -1);
    else if (code == juce::KeyPress::upKey   || ch == 'p')                     processor.stepChoice (Params::palette, 1);
    else if (code == juce::KeyPress::downKey)                                  processor.stepChoice (Params::palette, -1);
    else if (ch == 'r')                                                        processor.launchRandomise();
    else if (ch == 'm')                                                        processor.launchMutate();
    else if (ch == 'b')   // blackout on / off
    {
        if (auto* param = processor.state.getParameter (Params::blackout))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    }
    else if (ch == 'f' && onToggleFullScreen != nullptr)                       onToggleFullScreen();
    else if (code == juce::KeyPress::escapeKey && onExitFullScreen != nullptr) onExitFullScreen();
    else if (ch >= '0' && ch <= '9')   // 1-9 and 0: the first ten scenes
    {
        if (auto* param = processor.state.getParameter (Params::scene))
        {
            const auto index = ch == '0' ? 9 : (int) (ch - '1');
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
            param->endChangeGesture();
        }
    }
    else if (ch == 'l' || ch == 't')   // show / hide the logo or the text overlay
    {
        if (auto* param = processor.state.getParameter (ch == 'l' ? Params::logoShow : Params::textShow))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    }
    else return false;

    return true;
}

//==============================================================================
bool VisualizerComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& path : files)
        if (MediaSource::isSupported (juce::File (path)))
            return true;

    return false;
}

void VisualizerComponent::fileDragEnter (const juce::StringArray&, int, int)
{
    draggingFile = true;
    repaint();

    // If the drag comes from Photos, ask it for the original instead of the preview.
    // Originals are copied into ~/Library/Application Support/Lumen/Imports.
    const auto importFolder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                  .getChildFile ("Application Support/Lumen/Imports");

    FilePromises::beginDrag (getPeer(), importFolder,
                             [weakProcessor = juce::WeakReference<LumenProcessor> (&processor),
                              safeThis = juce::Component::SafePointer<VisualizerComponent> (this)] (const juce::File& file, const juce::String& error)
    {
        if (weakProcessor == nullptr)
            return;

        juce::String message;
        if (file == juce::File())
            message = "Couldn't import: " + error;
        else if (weakProcessor->loadMedia (file))
            message = file.getFileName();
        else
            message = "Couldn't load " + file.getFileName() + ": " + weakProcessor->media.getLastError();

        if (safeThis != nullptr)
            safeThis->showMessage (message);
    });
}

void VisualizerComponent::fileDragExit (const juce::StringArray&)
{
    draggingFile = false;
    FilePromises::endDrag();
    repaint();
}

void VisualizerComponent::filesDropped (const juce::StringArray& files, int, int)
{
    draggingFile = false;
    FilePromises::endDrag();

    if (FilePromises::takePendingImport())
    {
        showMessage ("Importing the original...");   // loads when the other app has exported it
        return;
    }

    // Several files: they become clips, and the first one plays.
    if (files.size() > 1)
    {
        juce::Array<juce::File> supported;
        for (auto& path : files)
            if (MediaSource::isSupported (juce::File (path)))
                supported.add (juce::File (path));

        processor.addClips (supported);
        processor.playClip (processor.getClips().indexOf (supported.getFirst()));
        showMessage ("Added " + juce::String (supported.size()) + " clips");
        return;
    }

    const juce::File file (files[0]);

    // Held Option (Alt): onto layer B instead.
    if (juce::ModifierKeys::getCurrentModifiersRealtime().isAltDown())
    {
        if (processor.loadLayerB (file))
            showMessage ("Layer B: " + file.getFileName());
        else
            showMessage ("Couldn't load " + file.getFileName() + " on layer B: " + processor.layerB.getLastError());
        return;
    }

    if (processor.loadMedia (file))
        showMessage (file.getFileName());
    else
        showMessage ("Couldn't load " + file.getFileName() + ": " + processor.media.getLastError());
}

void VisualizerComponent::showMessage (const juce::String& text)
{
    overlayText  = text;
    overlayStart = juce::Time::getMillisecondCounterHiRes();
    repaint();
}

//==============================================================================
void VisualizerComponent::timerCallback()
{
    // On stage, the pointer disappears once it's been still for two seconds.
    if (stageView)
    {
        if (! cursorHidden && ! isEditingMap() && juce::Time::getMillisecondCounterHiRes() - lastMouseMove > 2000.0)
        {
            cursorHidden = true;
            setMouseCursor (juce::MouseCursor::NoCursor);
        }
        return;   // nothing else is drawn over a stage view
    }

    // Paused preview: stop redrawing continuously, show a note instead.
    if (const auto paused = processor.previewPaused.load(); paused != showingPaused)
    {
        showingPaused = paused;
        context.setContinuousRepainting (! paused);
        context.triggerRepaint();
        repaint();
    }

    if (showingPaused)
    {
        if (const auto stageOpen = processor.outputOwnerIsPreferred.load(); stageOpen != shownStageOpen)
        {
            shownStageOpen = stageOpen;
            repaint();
        }
        return;
    }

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


    // Recording badge: only redraw when the seconds tick over
    const auto recordSeconds = processor.recorder.isRecording() && processor.outputOwner.load() == this
                                   ? (int) processor.recorder.getElapsedSeconds() : -1;

    if (overlayText.isNotEmpty() || recordSeconds != shownRecordSeconds)
        repaint();

    shownRecordSeconds = recordSeconds;
}

void VisualizerComponent::setShaderError (const juce::String& error)
{
    {
        const juce::ScopedLock sl (shaderErrorLock);
        if (error == shaderError)
            return;
        shaderError = error;
    }

    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VisualizerComponent> (this)]
    {
        if (safe != nullptr)
            safe->repaint();
    });
}

void VisualizerComponent::paint (juce::Graphics& g)
{
    // If a shader didn't compile on this computer, say so rather than showing nothing.
    if (const auto error = [this] { const juce::ScopedLock sl (shaderErrorLock); return shaderError; }(); error.isNotEmpty())
    {
        auto area = getLocalBounds().reduced (16).removeFromTop (juce::jmin (getHeight() - 32, 260)).toFloat();
        g.setColour (juce::Colour (0xe0200a0a));
        g.fillRoundedRectangle (area, 10.0f);
        area = area.reduced (14.0f);
        g.setColour (juce::Colour (0xffff6b61));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText ("The visuals couldn't start on this computer", area.removeFromTop (22.0f), juce::Justification::centredLeft);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::plain));
        g.drawFittedText (error.trim(), area.toNearestInt(), juce::Justification::topLeft, 14, 1.0f);
    }

    if (showingPaused)
    {
        auto area = getLocalBounds().toFloat().withSizeKeepingCentre (360.0f, 96.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (area, 14.0f);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("Preview paused", area.removeFromTop (52.0f).withTrimmedTop (14.0f), juce::Justification::centred);
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.setFont (juce::FontOptions (13.0f));
        const auto stageOpen = processor.outputOwnerIsPreferred.load();
        g.drawText (stageOpen ? "The stage window keeps running. Click to resume."
                              : "Syphon and recording need the stage window. Click to resume.",
                    area.withTrimmedBottom (10.0f), juce::Justification::centred);
        return;
    }

    // The OpenGL renderer fills the background; this only draws hints and messages on top.
    // While a file is dragged over (no "load media" prompt otherwise: the picture stays clean)
    if (draggingFile)
    {
        auto area = getLocalBounds().toFloat().reduced (14.0f);
        g.setColour (juce::Colour (0xff0a84ff));
        g.drawRoundedRectangle (area, 14.0f, 3.0f);

        const auto text = juce::String ("Drop to load");
        auto label = area.withSizeKeepingCentre (300.0f, 44.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (label, 10.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
        g.drawText (text, label, juce::Justification::centred);
    }

    // Drawn over the view, not into the recording itself.
    if (shownRecordSeconds >= 0)
    {
        const auto text = juce::String::formatted ("REC  %d:%02d", shownRecordSeconds / 60, shownRecordSeconds % 60);
        const auto badge = juce::Rectangle<float> (12.0f, 12.0f, 104.0f, 28.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (badge, 14.0f);
        g.setColour (juce::Colour (0xffff3b30));
        g.fillEllipse (badge.getX() + 11.0f, badge.getCentreY() - 5.0f, 10.0f, 10.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (text, badge.withTrimmedLeft (28.0f), juce::Justification::centredLeft);
    }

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
    shaderErrorLog.clear();
    sceneShader   = buildProgram (context, sceneFragmentShader);
    presentShader = buildProgram (context, presentFragmentShader);
    modelShader   = buildModelProgram (context);
    overlayShader = buildProgram (context, overlayFragmentShader, overlayVertexShader);
    mapShader     = buildProgram (context, mapFragmentShader, mapVertexShader);
    handleShader  = buildProgram (context, handleFragmentShader);
    mediaShader   = buildProgram (context, (juce::String ("#define MEDIA_PASS 1\n") + sceneFragmentShader).toRawUTF8());
    compositeShader = buildProgram (context, compositeFragmentShader);
    layerMixShader  = buildProgram (context, layerMixFragmentShader);
    transitionShader = buildProgram (context, transitionFragmentShader);
    setShaderError (shaderErrorLog);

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

    // A launch that went before this view opened isn't one to show.
    seenLaunchId = processor.launcher.getTransition().id;
}

void VisualizerComponent::openGLContextClosing()
{
    releaseTargets();

    if (gpuQueries[0] != 0)
        glDeleteQueries ((GLsizei) gpuQueries.size(), gpuQueries.data());
    gpuQueries = {};
    gpuQueryPending = {};

    if (vbo != 0) glDeleteBuffers (1, &vbo);
    if (vao != 0) glDeleteVertexArrays (1, &vao);
    vbo = vao = 0;

    if (mediaTexture != 0) glDeleteTextures (1, &mediaTexture);
    mediaTexture = 0;
    mediaFrameId = 0;
    mediaWidth = mediaHeight = 0;

    if (layerBTexture != 0) glDeleteTextures (1, &layerBTexture);
    if (layerMixTexture != 0) glDeleteTextures (1, &layerMixTexture);
    if (layerMixFramebuffer != 0) glDeleteFramebuffers (1, &layerMixFramebuffer);
    layerBTexture = layerMixTexture = layerMixFramebuffer = 0;
    layerBFrameId = 0;
    layerBWidth = layerBHeight = layerMixWidth = layerMixHeight = 0;
    layerMixShader.reset();

    if (stageView)
        processor.stageMirror.stop();   // the preview draws for itself again
    releaseMirror();

    syphon.stop();
    releaseReadback();
    releaseOutputTarget();
    const void* self = this;
    if (processor.outputOwner.compare_exchange_strong (self, nullptr))
    {
        processor.outputOwnerIsPreferred.store (false);
        processor.syphonHasClients.store (false);
    }

    releaseModelTarget();
    if (modelVao != 0) glDeleteVertexArrays (1, &modelVao);
    if (modelVbo != 0) glDeleteBuffers (1, &modelVbo);
    if (modelIbo != 0) glDeleteBuffers (1, &modelIbo);
    modelVao = modelVbo = modelIbo = 0;
    releaseModelTextures();
    modelParts.clear();
    modelIndexCount = 0;
    modelShader.reset();

    for (auto* texture : { &logoTexture, &textTexture, &previousTextTexture, &cymImageTexture })
    {
        if (*texture != 0)
            glDeleteTextures (1, texture);
        *texture = 0;
    }
    logoTextureId = textTextureId = cymImageTextureId = 0;
    shownTextPicture.reset();
    previousTextPicture.reset();
    shownTextCue = -1;
    cueFade = 1.0f;
    overlayShader.reset();
    mapShader.reset();
    handleShader.reset();
    if (meshVao != 0) glDeleteVertexArrays (1, &meshVao);
    if (meshVbo != 0) glDeleteBuffers (1, &meshVbo);
    if (meshIbo != 0) glDeleteBuffers (1, &meshIbo);
    meshVao = meshVbo = meshIbo = 0;
    meshVersion = -1;
    mediaShader.reset();
    compositeShader.reset();
    releaseMediaTargets();
    transitionShader.reset();
    releaseTarget (snapshotTarget, snapshotSize);
    releaseTarget (transitionTarget, transitionTargetSize);
    shownFramebuffer = 0;
    launchRunning = false;
    shaderRenderer.release();
    particles.release();
    cymaticsRenderer.release();
    cellCulture.release();

    sceneShader.reset();
    presentShader.reset();
}

void VisualizerComponent::uploadModel (const ModelMesh& mesh)
{
    if (modelVao == 0)
    {
        glGenVertexArrays (1, &modelVao);
        glGenBuffers (1, &modelVbo);
        glGenBuffers (1, &modelIbo);
    }

    glBindVertexArray (modelVao);

    glBindBuffer (GL_ARRAY_BUFFER, modelVbo);
    glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (mesh.vertices.size() * sizeof (float)), mesh.vertices.data(), GL_STATIC_DRAW);
    const auto stride = (GLsizei) (ModelMesh::floatsPerVertex * sizeof (float));
    auto attribute = [stride] (GLuint location, GLint size, int offsetInFloats)
    {
        glEnableVertexAttribArray (location);
        glVertexAttribPointer (location, size, GL_FLOAT, GL_FALSE, stride,
                               reinterpret_cast<const void*> ((size_t) offsetInFloats * sizeof (float)));
    };
    attribute (0, 3, 0);
    attribute (1, 3, ModelMesh::normalOffset);
    attribute (2, 2, ModelMesh::uvOffset);
    attribute (3, 4, ModelMesh::colourOffset);

    glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, modelIbo);
    glBufferData (GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) (mesh.indices.size() * sizeof (juce::uint32)), mesh.indices.data(), GL_STATIC_DRAW);

    glBindVertexArray (0);
    modelIndexCount = (GLsizei) mesh.indices.size();

    // The file's textures, and its parts (one plain part if it has none)
    releaseModelTextures();
    for (auto& texture : mesh.textures)
    {
        juce::uint32 id = 0;
        glGenTextures (1, &id);
        glBindTexture (GL_TEXTURE_2D, id);
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, texture.width, texture.height, 0, GL_BGRA, bgraPixels, texture.pixels.data());
        glGenerateMipmap (GL_TEXTURE_2D);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        modelTextures.push_back (id);
    }
    glBindTexture (GL_TEXTURE_2D, 0);

    modelParts = mesh.parts;
    if (modelParts.empty())
    {
        ModelMesh::Part whole;
        whole.indexCount = (juce::uint32) mesh.indices.size();
        modelParts.push_back (whole);
    }
}

void VisualizerComponent::releaseModelTextures()
{
    if (! modelTextures.empty())
        glDeleteTextures ((GLsizei) modelTextures.size(), modelTextures.data());
    modelTextures.clear();
}

void VisualizerComponent::ensureModelTarget (int width, int height)
{
    if (width == modelTargetWidth && height == modelTargetHeight && modelTarget.framebuffer != 0)
        return;

    releaseModelTarget();
    modelTargetWidth = width;
    modelTargetHeight = height;

    glGenTextures (1, &modelTarget.texture);
    glBindTexture (GL_TEXTURE_2D, modelTarget.texture);
    glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
    glBindTexture (GL_TEXTURE_2D, 0);

    glGenRenderbuffers (1, &modelDepth);
    glBindRenderbuffer (GL_RENDERBUFFER, modelDepth);
    glRenderbufferStorage (GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glBindRenderbuffer (GL_RENDERBUFFER, 0);

    glGenFramebuffers (1, &modelTarget.framebuffer);
    glBindFramebuffer (GL_FRAMEBUFFER, modelTarget.framebuffer);
    glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, modelTarget.texture, 0);
    glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, modelDepth);
}

void VisualizerComponent::releaseModelTarget()
{
    if (modelTarget.framebuffer != 0) glDeleteFramebuffers (1, &modelTarget.framebuffer);
    if (modelTarget.texture != 0)     glDeleteTextures (1, &modelTarget.texture);
    if (modelDepth != 0)              glDeleteRenderbuffers (1, &modelDepth);
    modelTarget = {};
    modelDepth = 0;
    modelTargetWidth = modelTargetHeight = 0;
}

// Draws the 3D model into its own buffer. Leaves that buffer bound.
// The Cymatics scene: its inputs gathered (pitch from MIDI, the input or by hand; drive from
// the level), the shared physics moved on, and the surface drawn.
juce::uint32 VisualizerComponent::renderCymatics (int width, int height, const std::array<float, Params::numVisuals>& v)
{
    using namespace Params;
    auto raw = [this] (const juce::String& id) { return processor.state.getRawParameterValue (id)->load(); };
    auto& analyzer = processor.analyzer;

    Cymatics::Inputs in;
    const auto pitchSource = juce::roundToInt (raw (cymPitchSource));
    const auto level = analyzer.getSource (srcLevel);

    // How hard the speaker pushes: the input's level, eased in so quiet noise leaves the
    // surface still. A held MIDI key pushes at its velocity too. Idle Motion keeps it moving
    // a little in silence.
    auto drive = juce::jlimit (0.0f, 1.0f, (level - 0.08f) / 0.75f);
    if (pitchSource == pitchMidi)
        drive = juce::jmax (drive, processor.midiNoteVelocity.load());
    in.drive = juce::jmax (drive, raw (cymIdle));

    in.pitchHz = pitchSource == pitchMidi  ? processor.midiNoteHz.load()
               : pitchSource == pitchAudio ? analyzer.getPitchHz()
                                           : raw (cymManualHz);
    in.mode = juce::roundToInt (raw (cymMode));
    in.mix = v[cymMix];
    in.complexity = raw (cymComplexity);
    in.symmetry = 2 + juce::roundToInt (raw (cymSymmetry));
    in.responseMs = raw (cymResponse);
    in.decayMs = raw (cymDecay);
    in.spin = raw (cymSpin);
    in.shimmer = raw (cymShimmer);
    in.beats = analyzer.getBeatsNow();
    in.level = level;
    in.onset = analyzer.getSource (srcOnset);

    // Harmonics: a chord's other keys (MIDI), or the sound's strongest peaks (Audio).
    in.harmonics = raw (cymHarmonics);
    if (pitchSource == pitchMidi)
        for (int i = 0; i < Cymatics::maxPartials; ++i)
        {
            in.partialHz[(size_t) i] = processor.midiChordHz[(size_t) i].load();
            in.partialAmp[(size_t) i] = juce::jmin (1.0f, processor.midiChordVelocity[(size_t) i].load() / juce::jmax (0.05f, processor.midiNoteVelocity.load()));
        }
    else if (pitchSource == pitchAudio)
    {
        static_assert (AudioAnalyzer::numPartials == Cymatics::maxPartials);
        analyzer.getPartials (in.partialHz.data(), in.partialAmp.data());
    }

    for (int l = 0; l < numCymLights; ++l)
    {
        auto& light = in.lights[(size_t) l];
        light.on = raw (cymLightId (l, "On")) > 0.5f;
        light.shape = juce::roundToInt (raw (cymLightId (l, "Shape")));
        light.x = (v[(size_t) cymLightVisual (l, 0)] - 0.5f) * 3.0f;   // ±1.5 dish radii
        light.y = (v[(size_t) cymLightVisual (l, 1)] - 0.5f) * 3.0f;
        light.size = 0.03f + std::pow (v[(size_t) cymLightVisual (l, 2)], 1.5f) * 1.5f;
        light.intensity = v[(size_t) cymLightVisual (l, 3)] * 4.0f;
        light.height = raw (cymLightId (l, "Height"));
        light.aspect = raw (cymLightId (l, "Aspect"));
        light.rotationDegrees = raw (cymLightId (l, "Rotation"));
        light.detail = raw (cymLightId (l, "Detail"));
        light.count = juce::roundToInt (raw (cymLightId (l, "Count")));
        light.rows = juce::roundToInt (raw (cymLightId (l, "Rows")));
        light.softness = raw (cymLightId (l, "Softness"));
        light.hue = raw (cymLightId (l, "Hue"));
        light.saturation = raw (cymLightId (l, "Sat"));
        light.kelvin = raw (cymLightId (l, "Kelvin"));
        light.motion = juce::roundToInt (raw (cymLightId (l, "Motion")));
        light.motionBeats = divisionBeats[juce::jlimit (0, (int) std::size (divisionBeats) - 1, juce::roundToInt (raw (cymLightId (l, "Rate"))))];
        light.travel = raw (cymLightId (l, "Travel"));
        light.react = raw (cymLightId (l, "React"));
    }

    const auto frame = processor.cymatics.advance (juce::Time::getMillisecondCounterHiRes(), in);

    CymaticsRenderer::Look look;
    look.waveHeight = v[cymHeight];
    look.refraction = v[cymRefraction];
    look.iridescence = v[cymIridescence];
    look.nodal = v[cymNodal];
    look.tilt = v[cymTilt];
    look.damping = raw (cymDamping);
    look.reflectivity = raw (cymReflect);
    look.liquidHue = raw (cymLiquidHue);
    look.liquidTone = raw (cymLiquidTone);
    look.grain = raw (cymGrain);
    look.lightBlend = juce::roundToInt (raw (cymLightBlend));
    look.time = (float) realTime;
    look.supersample = raw (cymSmooth) > 0.5f;

    // The Custom Image light's picture, uploaded when it changes
    {
        const auto snapshot = processor.overlays.get();
        uploadPicture (cymImageTexture, cymImageTextureId, snapshot.lightImageId, snapshot.lightImage.get());
        if (snapshot.lightImage != nullptr)
        {
            cymImageAspect = (float) snapshot.lightImage->frame.width / (float) juce::jmax (1, snapshot.lightImage->frame.height);
            look.lightImage = cymImageTexture;
            look.lightImageAspect = cymImageAspect;
        }
    }

    const auto texture = cymaticsRenderer.render (context, frame, look, width, height);
    if (texture == 0 && cymaticsRenderer.getError().isNotEmpty())
        setShaderError ("Cymatics: " + cymaticsRenderer.getError());
    return texture;
}

void VisualizerComponent::renderModel (int width, int height, const std::array<float, Params::numVisuals>& v, float)
{
    using namespace Params;

    const auto tilt  = (v[modelTilt] - 0.5f) * juce::MathConstants<float>::pi;
    const auto style = (int) processor.state.getRawParameterValue (Params::modelStyle)->load();

    ensureModelTarget (width, height);
    glBindFramebuffer (GL_FRAMEBUFFER, modelTarget.framebuffer);
    glViewport (0, 0, width, height);
    glClearColor (0.0f, 0.0f, 0.0f, 0.0f);
    glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // The media sampler reads pictures top row first, so draw upside down (top/bottom swapped).
    const auto h = 0.42f;
    const auto w = h * (float) width / (float) height;
    const auto projection = juce::Matrix3D<float>::fromFrustum (-w, w, h, -h, 2.0f, 30.0f);
    const auto modelView  = juce::Matrix3D<float>::fromTranslation ({ 0.0f, 0.0f, -5.0f })
                          * juce::Matrix3D<float>::rotation ({ tilt, modelAngle, 0.0f });

    if (style == Params::styleXRay)   // additive, no depth
    {
        glEnable (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE);
    }
    else
    {
        glEnable (GL_DEPTH_TEST);
        glDepthFunc (GL_LESS);
    }

    if (style == Params::styleWireframe) glPolygonMode (GL_FRONT_AND_BACK, GL_LINE);
    if (style == Params::stylePoints) glEnable (GL_PROGRAM_POINT_SIZE);

    modelShader->use();
    modelShader->setUniformMat4 ("uProjection", projection.mat, 1, GL_FALSE);
    modelShader->setUniformMat4 ("uModelView", modelView.mat, 1, GL_FALSE);
    modelShader->setUniform ("uScale",     0.3f + v[modelSize] * 0.9f);   // 0.75 at the default size
    modelShader->setUniform ("uTime",      time);
    modelShader->setUniform ("uWobble",    v[modelWobble]);
    modelShader->setUniform ("uLow",       processor.analyzer.getSource (srcLow));
    modelShader->setUniform ("uHigh",      processor.analyzer.getSource (srcHigh));
    modelShader->setUniform ("uPointSize", 2.5f * (float) context.getRenderingScale());
    modelShader->setUniform ("uStyle",     (GLfloat) style);
    modelShader->setUniform ("uHueOffset", v[hue] + hueDrift);
    glUniform3fv (glGetUniformLocation (modelShader->getProgramID(), "uStops"), Palettes::numStops, paletteStopsFlat().data());

    modelShader->setUniform ("uTexture", 0);
    glActiveTexture (GL_TEXTURE0);
    glBindVertexArray (modelVao);

    for (auto& part : modelParts)
    {
        const auto hasTexture = juce::isPositiveAndBelow (part.texture, (int) modelTextures.size());
        glBindTexture (GL_TEXTURE_2D, hasTexture ? modelTextures[(size_t) part.texture] : 0);
        modelShader->setUniform ("uHasTexture", hasTexture ? 1.0f : 0.0f);
        modelShader->setUniform ("uBaseColour", part.colour[0], part.colour[1], part.colour[2], part.colour[3]);
        glDrawElements (style == Params::stylePoints ? GL_POINTS : GL_TRIANGLES, (GLsizei) part.indexCount, GL_UNSIGNED_INT,
                        reinterpret_cast<const void*> ((size_t) part.firstIndex * sizeof (juce::uint32)));
    }

    glBindVertexArray (0);
    glBindTexture (GL_TEXTURE_2D, 0);

    glPolygonMode (GL_FRONT_AND_BACK, GL_FILL);
    glDisable (GL_PROGRAM_POINT_SIZE);
    glDisable (GL_DEPTH_TEST);
    glDisable (GL_BLEND);
}

std::array<float, Palettes::numStops * 3> VisualizerComponent::paletteStopsFlat() const
{
    std::array<float, Palettes::numStops * 3> stops;
    for (size_t i = 0; i < (size_t) Palettes::numStops; ++i)
    {
        stops[i * 3]     = paletteShown[i].x;
        stops[i * 3 + 1] = paletteShown[i].y;
        stops[i * 3 + 2] = paletteShown[i].z;
    }
    return stops;
}

void VisualizerComponent::updateMediaTexture()
{
    auto& media = processor.media;
    media.update();

    media.uploadIfChanged (mediaFrameId, [this, &media] (const MediaFrame& frame)
    {
        modelIndexCount = 0;

        if (auto model = media.getModel())
        {
            uploadModel (*model);
            mediaWidth = mediaHeight = 0;
            return;
        }

        if (frame.width == 0 || frame.pixels.empty())
        {
            mediaWidth = mediaHeight = 0;
            return;
        }

        if (mediaTexture == 0)
        {
            glGenTextures (1, &mediaTexture);
            glBindTexture (GL_TEXTURE_2D, mediaTexture);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT);   // zoom out / Tile shows mirrored copies
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
        }

        glBindTexture (GL_TEXTURE_2D, mediaTexture);
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);

        if (frame.width == mediaWidth && frame.height == mediaHeight)
            glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height, GL_BGRA, bgraPixels, frame.pixels.data());
        else
            glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, frame.width, frame.height, 0, GL_BGRA, bgraPixels, frame.pixels.data());

        mediaWidth = frame.width;
        mediaHeight = frame.height;
        mediaFileTurns = frame.quarterTurns;
        glBindTexture (GL_TEXTURE_2D, 0);

        updateBarDetection (frame, media.getLoadCount());
    });
}

void VisualizerComponent::updateLayerBTexture()
{
    auto& layer = processor.layerB;
    layer.update();

    layer.uploadIfChanged (layerBFrameId, [this] (const MediaFrame& frame)
    {
        if (frame.width == 0 || frame.pixels.empty())
        {
            layerBWidth = layerBHeight = 0;
            return;
        }

        if (layerBTexture == 0)
        {
            glGenTextures (1, &layerBTexture);
            glBindTexture (GL_TEXTURE_2D, layerBTexture);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
        }

        glBindTexture (GL_TEXTURE_2D, layerBTexture);
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
        if (frame.width == layerBWidth && frame.height == layerBHeight)
            glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height, GL_BGRA, bgraPixels, frame.pixels.data());
        else
            glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, frame.width, frame.height, 0, GL_BGRA, bgraPixels, frame.pixels.data());

        layerBWidth = frame.width;
        layerBHeight = frame.height;
        layerBTurns = frame.quarterTurns;
        glBindTexture (GL_TEXTURE_2D, 0);
    });
}

// A 16-bit float buffer (so long trails fade smoothly instead of leaving 8-bit "ghosts").
// When it replaces one of another size, the old picture is scaled into it, so trails carry
// on through a change of resolution instead of starting again from black.
void VisualizerComponent::resizeTarget (Target& target, int width, int height, int oldWidth, int oldHeight, float clearAlpha)
{
    Target fresh;
    glGenTextures (1, &fresh.texture);
    glBindTexture (GL_TEXTURE_2D, fresh.texture);
    glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffers (1, &fresh.framebuffer);
    glBindFramebuffer (GL_FRAMEBUFFER, fresh.framebuffer);
    glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fresh.texture, 0);

    if (target.framebuffer != 0 && oldWidth > 0 && oldHeight > 0)
    {
        glBindFramebuffer (GL_READ_FRAMEBUFFER, target.framebuffer);
        glBindFramebuffer (GL_DRAW_FRAMEBUFFER, fresh.framebuffer);
        glBlitFramebuffer (0, 0, oldWidth, oldHeight, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glDeleteFramebuffers (1, &target.framebuffer);
        glDeleteTextures (1, &target.texture);
    }
    else
    {
        glClearColor (0.0f, 0.0f, 0.0f, clearAlpha);
        glClear (GL_COLOR_BUFFER_BIT);
    }

    target = fresh;
    glBindTexture (GL_TEXTURE_2D, 0);
}

void VisualizerComponent::ensureTargets (int width, int height)
{
    if (width == targetWidth && height == targetHeight && targets[0].framebuffer != 0)
        return;

    for (auto& target : targets)
        resizeTarget (target, width, height, targetWidth, targetHeight, 1.0f);

    lastFinalTexture = 0;   // Freeze can't hold a picture that's gone
    targetWidth = width;
    targetHeight = height;
}

void VisualizerComponent::releaseTargets()
{
    lastFinalTexture = 0;   // Freeze can't hold a picture that's gone
    for (auto& target : targets)
    {
        if (target.framebuffer != 0) glDeleteFramebuffers (1, &target.framebuffer);
        if (target.texture != 0)     glDeleteTextures (1, &target.texture);
        target = {};
    }

    targetWidth = targetHeight = 0;
}

// The media channel's ping-pong buffers (for its trails) and the composite of both channels.
void VisualizerComponent::ensureMediaTargets (int width, int height)
{
    if (width == mediaTargetWidth && height == mediaTargetHeight && compositeTarget.framebuffer != 0)
        return;

    for (auto* target : { &mediaTargets[0], &mediaTargets[1], &compositeTarget })
        resizeTarget (*target, width, height, mediaTargetWidth, mediaTargetHeight, 0.0f);   // transparent: no media yet

    lastFinalTexture = 0;
    mediaTargetWidth = width;
    mediaTargetHeight = height;
}

void VisualizerComponent::releaseMediaTargets()
{
    lastFinalTexture = 0;   // Freeze can't hold a picture that's gone
    for (auto* target : { &mediaTargets[0], &mediaTargets[1], &compositeTarget })
    {
        if (target->framebuffer != 0) glDeleteFramebuffers (1, &target->framebuffer);
        if (target->texture != 0)     glDeleteTextures (1, &target->texture);
        *target = {};
    }

    mediaTargetWidth = mediaTargetHeight = 0;
}

// A buffer of a fixed size, made (or remade) when the size changes, then left alone.
void VisualizerComponent::ensureTarget (Target& target, juce::Point<int>& size, int width, int height)
{
    if (target.framebuffer != 0 && size == juce::Point<int> { width, height })
        return;

    releaseTarget (target, size);
    resizeTarget (target, width, height, 0, 0, 1.0f);
    size = { width, height };
}

void VisualizerComponent::releaseTarget (Target& target, juce::Point<int>& size)
{
    if (target.framebuffer != 0) glDeleteFramebuffers (1, &target.framebuffer);
    if (target.texture != 0)     glDeleteTextures (1, &target.texture);
    target = {};
    size = {};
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

        // Each change gets its own pattern (and, for Random, its own style), the same in both views.
        transitionStyle = sharedTransitionStyle;
        transitionSeed = sharedTransitionSeed;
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
    // A paused preview draws nothing and hands Syphon and recording to the stage window.
    if (! stageView && processor.previewPaused.load())
    {
        syphon.stop();
        releaseReadback();
        const void* self = this;
        if (processor.outputOwner.compare_exchange_strong (self, nullptr))
        {
            processor.outputOwnerIsPreferred.store (false);
            processor.syphonHasClients.store (false);
            processor.renderWidth.store (0);
        }

        juce::OpenGLHelpers::clear (juce::Colour (0xff0b0b0d));
        lastFrameTime = juce::Time::getMillisecondCounterHiRes();
        return;
    }

    if (sceneShader == nullptr || presentShader == nullptr)
    {
        juce::OpenGLHelpers::clear (juce::Colours::black);
        return;
    }

    // JUCE draws the overlay messages with the same context and leaves blending (and
    // sometimes scissoring) on. Every pass here writes its pixels outright, including
    // see-through ones, so start each frame from a known state.
    glDisable (GL_BLEND);
    glDisable (GL_SCISSOR_TEST);
    glDisable (GL_DEPTH_TEST);

    // While the stage window is open, this preview shows its picture instead of drawing the
    // visuals a second time.
    if (! stageView && showMirror())
        return;

    // Frame rate limit: until the next frame is due, show the last one again (a single copy)
    // instead of drawing a new one. Frames are due on a steady beat; a few ms of slack keeps
    // the limit from dropping frames when the display already runs at it.
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto frameRateLimit = processor.getFrameRateLimit();
    if (frameRateLimit > 0.0)
    {
        if (now < nextFrameDue - 4.0 && showLastFrame())
            return;

        nextFrameDue = juce::jmax (nextFrameDue + 1000.0 / frameRateLimit, now);   // no catching up after a stall
    }

    const auto dt  = (float) juce::jlimit (0.0, 0.1, (now - lastFrameTime) * 0.001);
    lastFrameTime = now;

    // A launch is about to go (see Launcher): keep the picture shown last, and reveal the
    // new look over it once the change is made.
    {
        const auto view = stageView ? 1 : 0;
        const auto launch = processor.launcher.getTransition();
        if (launch.id != seenLaunchId)
        {
            seenLaunchId = launch.id;
            if (shownFramebuffer != 0 && transitionShader != nullptr && launch.id > 0)
            {
                GLint screen = 0;   // JUCE's own framebuffer: put back afterwards
                glGetIntegerv (GL_FRAMEBUFFER_BINDING, &screen);
                ensureTarget (snapshotTarget, snapshotSize, shownSize.x, shownSize.y);
                glBindFramebuffer (GL_READ_FRAMEBUFFER, shownFramebuffer);
                glBindFramebuffer (GL_DRAW_FRAMEBUFFER, snapshotTarget.framebuffer);
                glBlitFramebuffer (0, 0, shownSize.x, shownSize.y, 0, 0, shownSize.x, shownSize.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) screen);
                launchRunning = true;
                launchStart = now;
                launchSeconds = launch.seconds;
                launchStyle = launch.style;
                launchSeed = { launch.seedX, launch.seedY };
            }
            processor.launcher.acknowledge (view, launch.id);
        }
        processor.launcher.viewRendered (view);
    }

    // Auto resolution: time this frame's drawing on the graphics chip.
    const auto autoScaleOn = processor.isAutoRenderScale();
    if (autoScaleOn)
        beginGpuTiming();

    using namespace Params;
    const auto v = processor.getModulatedVisuals();
    auto& analyzer = processor.analyzer;

    // The running clocks are shared with the other view (see VisualClock), so the preview and
    // the stage window show the same moment.
    {
        // Spin speeds: 0.5 = still, below = anticlockwise. Close to the middle counts as still,
        // so a slider left a hair off centre doesn't slowly turn the picture.
        auto spinSpeed = [] (float control) { return std::abs (control - 0.5f) < 0.02f ? 0.0f : (control - 0.5f) * 4.0f; };

        VisualClock::Rates rates;
        rates.time       = 0.1f + v[speed] * 2.5f;
        rates.angle      = spinSpeed (v[rotation]);
        rates.mediaAngle = spinSpeed (v[mediaSpin]);   // the media's own spin
        rates.warpTime   = std::pow (4.0f, (v[echoWarpSpeed] - 0.5f) * 2.0f);   // MilkDrop's warp field, at Echo Warp Speed
        rates.hueDrift   = v[colourCycle] * v[colourCycle] * 0.5f;
        rates.modelAngle = (v[modelSpin] - 0.5f) * 4.0f;   // 0.5 = still
        rates.recenterCount     = processor.mediaRecenterCount.load();   // Recenter: upright again
        rates.scene             = (int) processor.state.getRawParameterValue (Params::scene)->load();
        rates.transitionSetting = (int) processor.state.getRawParameterValue (Params::transitionStyle)->load();

        const auto clock = processor.visualClock.advance (now, rates);
        time = clock.time;
        angle = clock.angle;
        mediaAngle = clock.mediaAngle;
        warpTime = clock.warpTime;
        realTime = clock.realTime;
        hueDrift = clock.hueDrift;
        modelAngle = clock.modelAngle;
        sharedTransitionStyle = clock.transitionStyle;
        sharedTransitionSeed = clock.transitionSeed;
    }
    updateTransitions (dt);

    // Trails and echo move once per frame: scale each frame's move by its length, so they look
    // the same at any frame rate. Capped, so a stall doesn't throw the picture.
    const auto frameScale = juce::jlimit (0.25f, 3.0f, dt * 60.0f);
    updateMediaTexture();
    updateLayerBTexture();

    // Perform pads and blackout. The pads act on the finished picture, so they hit the scene,
    // media and trails alike; Zoom Punch and White Flash ease off when released.
    auto held = [this] (const juce::String& id) { return processor.state.getRawParameterValue (id)->load() > 0.5f; };
    const auto punchHeld = held (perfPunch);
    punchLevel += ((punchHeld ? 1.0f : 0.0f) - punchLevel) * (1.0f - std::exp (-dt / (punchHeld ? 0.035f : 0.18f)));
    flashLevel  = held (perfFlash) ? 1.0f : flashLevel * std::exp (-dt / 0.12f);

    const auto fadeTime = processor.state.getRawParameterValue (blackoutFade)->load();
    const auto blackoutTarget = held (blackout) ? 1.0f : 0.0f;
    blackoutLevel = fadeTime < 0.01f ? blackoutTarget
                                     : blackoutLevel + juce::jlimit (-dt / fadeTime, dt / fadeTime, blackoutTarget - blackoutLevel);

    // Strobe: black on the off half of each step, in time with the beat.
    const auto strobeIndex = juce::jlimit (0, (int) std::size (strobeRatePerBeat) - 1,
                                           (int) processor.state.getRawParameterValue (strobeRate)->load());
    const auto limitFlashing = FlashSafety::isLimited();
    const auto strobePerBeat = limitFlashing ? FlashLimiter::limitStrobe (strobeRatePerBeat[strobeIndex], analyzer.getBpm())
                                             : strobeRatePerBeat[strobeIndex];
    const auto strobePhase = analyzer.getBeatsNow() * strobePerBeat;
    strobeDark = held (perfStrobe) && strobePhase - std::floor (strobePhase) >= 0.5 ? 1.0f : 0.0f;

    // Everything that flashes, as it's shown: slowed to a safer rate when Limit flashing is on.
    FlashLimiter::Values flashes { strobeDark > 0.5f, held (perfInvert), flashLevel, v[flash] };
    if (limitFlashing)
        flashes = flashLimiter.apply (flashes, now);

    const auto scale      = context.getRenderingScale();   // 2.0 on Retina displays
    const auto viewWidth  = juce::jmax (1, juce::roundToInt (scale * logicalWidth.load()));
    const auto viewHeight = juce::jmax (1, juce::roundToInt (scale * logicalHeight.load()));

    // One view sends Syphon and records. While recording, everything renders at the
    // recording's size, and the screen shows it letterboxed if the shapes differ.
    const auto ownsOutput = claimOutput();
    if (! ownsOutput)
        syphon.stop();

    // Render Resolution: draw at a fraction (or multiple) of the window's pixels, then scale
    // to fit. A fixed-size recording overrides it.
    // While the stage window is open, this preview is only a monitor: it's drawn at the
    // screen's point size instead of every Retina pixel (a quarter of the work), leaving
    // the graphics chip to the stage.
    const auto monitorOnly  = ! stageView && ! ownsOutput && processor.outputOwnerIsPreferred.load();
    const auto baseScale    = autoScaleOn ? (double) autoScale : (double) processor.getRenderScale();
    const auto renderScale  = baseScale / (monitorOnly ? juce::jmax (1.0, scale) : 1.0);
    const auto scaledWidth  = juce::jlimit (16, 8192, juce::roundToInt (viewWidth  * renderScale));
    const auto scaledHeight = juce::jlimit (16, 8192, juce::roundToInt (viewHeight * renderScale));

    const auto recordSize = ownsOutput ? processor.recorder.getFrameSize ({ scaledWidth, scaledHeight })
                                       : std::optional<juce::Point<int>>();
    const auto recording = recordSize.has_value();
    if (! recording)
        releaseReadback();

    const auto width  = recording ? recordSize->x : scaledWidth;
    const auto height = recording ? recordSize->y : scaledHeight;

    if (ownsOutput)
    {
        ++framesCounted;
        if (now - fpsWindowStart >= 500.0)
        {
            processor.renderFps.store ((float) (framesCounted * 1000.0 / (now - fpsWindowStart)));
            processor.renderWidth.store (width);
            processor.renderHeight.store (height);
            processor.renderDetailPercent.store (autoScaleOn && (showsCells || showsParticles) ? juce::roundToInt (autoDetail * 100.0f) : 100);
            processor.renderAutoPercent.store (autoScaleOn ? juce::roundToInt (autoScale * 100.0f) : 0);
            framesCounted = 0;
            fpsWindowStart = now;
        }
    }

    GLint screenFramebuffer = 0;
    glGetIntegerv (GL_FRAMEBUFFER_BINDING, &screenFramebuffer);
    ensureTargets (width, height);

    const auto& source = targets[(size_t) (1 - currentTarget)];
    const auto& dest   = targets[(size_t) currentTarget];

    // Freeze: hold the last picture (the pads, blackout and overlays still work over it).
    // A resize while frozen draws afresh, since the held picture went with the old buffers.
    const auto frozen = held (perfFreeze) && lastFinalTexture != 0 && lastFinalSize == juce::Point<int> { width, height };
    auto finalTexture = lastFinalTexture;
    auto finalFramebuffer = lastFinalFramebuffer;

    if (! frozen)
    {
        // --- Pass 0: a loaded 3D model is drawn first and used as the media picture
        const auto showModel = processor.media.isModel() && modelIndexCount > 0 && modelShader != nullptr;
        if (showModel)
            renderModel (width, height, v, dt);

        // --- Pass 0b: the Particle Fluid scene runs its simulation and draws its own image
        juce::uint32 particleTexture = 0;
        const auto paletteStops = paletteStopsFlat();

        showsParticles = sceneTo == particleSceneIndex || (sceneMix < 0.999f && sceneFrom == particleSceneIndex);
        if (showsParticles)
        {

            ParticleSystem::Settings ps;
            const auto countIndex = juce::jlimit (0, (int) std::size (Params::particleTextureSizes) - 1,
                                                  (int) processor.state.getRawParameterValue (Params::particleCount)->load());
            ps.textureSize  = Params::particleTextureSizes[countIndex];
            ps.gravity      = (v[particleGravity] - 0.5f) * 2.0f;
            ps.flow         = v[particleFlow];
            ps.viscosity    = v[particleViscosity];
            ps.size         = v[particleSize];
            ps.push         = v[particlePush];
            ps.speed        = 0.4f + v[speed] * 2.0f;
            ps.complexity   = v[complexity];
            ps.low          = analyzer.getSource (srcLow);
            ps.mid          = analyzer.getSource (srcMid);
            ps.high         = analyzer.getSource (srcHigh);
            ps.onset        = analyzer.getSource (srcOnset);
            ps.hueOffset    = v[hue] + hueDrift;
            ps.paletteStops = paletteStops.data();
            ps.detail       = autoScaleOn ? autoDetail : 1.0f;
            particleTexture = particles.render (context, ps, width, height, dt);
            if (particleTexture == 0 && particles.getError().isNotEmpty())
                setShaderError ("Particle Fluid: " + particles.getError());
        }

        // --- Pass 0c: the Cymatics scene's surface and its reflections
        const auto showsCymatics = sceneTo == cymaticsSceneIndex || (sceneMix < 0.999f && sceneFrom == cymaticsSceneIndex);
        analyzer.setPitchWanted (showsCymatics);
        const auto cymaticsTexture = showsCymatics ? renderCymatics (width, height, v) : 0u;

        // --- Pass 0d: the Cell Culture scene grows its cells and draws them
        juce::uint32 cellTexture = 0;
        float cellScale = 1.0f;
        bool cellEyepiece = false;
        showsCells = sceneTo == cellSceneIndex || (sceneMix < 0.999f && sceneFrom == cellSceneIndex);
        if (showsCells)
        {
            auto raw = [this] (const juce::String& id) { return processor.state.getRawParameterValue (id)->load(); };

            // New Culture: on each press (MIDI pads and OSC too)
            const auto newCulture = raw (Params::cellNewCulture) > 0.5f;
            if (newCulture && ! cellNewCultureHeld)
                ++cellResets;
            cellNewCultureHeld = newCulture;

            const auto onsetAt = analyzer.getLastOnsetTime();
            CellCulture::Settings cs;
            cs.behaviour  = juce::roundToInt (raw (Params::cellBehaviour));
            cs.stain      = juce::roundToInt (raw (Params::cellStain));
            cs.growth     = v[cellGrowth];
            cs.nutrients  = v[cellNutrients];
            cs.cellSize   = v[cellSize];
            cs.drift      = v[cellDrift];
            cs.audio      = v[cellAudio];
            cs.glow       = v[cellGlow];
            cs.low        = analyzer.getSource (srcLow);
            cs.high       = analyzer.getSource (srcHigh);
            cs.level      = analyzer.getSource (srcLevel);
            cs.newHit     = onsetAt > cellLastOnset && cellLastOnset > 0.0;
            cellLastOnset = onsetAt;
            cs.resetCount = cellResets;
            cs.hueOffset  = v[hue] + hueDrift;
            cs.paletteStops = paletteStops.data();
            cs.detail    = autoScaleOn ? autoDetail : 1.0f;
            cellScale    = CellCulture::getScale (cs);
            cellEyepiece = raw (Params::cellEyepiece) > 0.5f;
            cellTexture = cellCulture.render (context, cs, width, height, dt);
            if (cellTexture == 0 && cellCulture.getError().isNotEmpty())
                setShaderError ("Cell Culture: " + cellCulture.getError());
        }

        // The media channel's inputs: the picture, video frame or model, and its proportions.
        const auto mediaMode = (int) processor.state.getRawParameterValue (Params::mediaMode)->load();
        const auto rotate = (int) processor.state.getRawParameterValue (Params::mediaRotate)->load();
        auto turns = ((showModel ? 0 : mediaFileTurns) + rotate) % 4;
        const auto hasA = showModel || (processor.media.hasMedia() && mediaWidth > 0);
        const auto hasB = processor.layerB.hasMedia() && layerBWidth > 0 && layerBTexture != 0;
        const auto hasFrame = hasA || hasB;
        const auto showMedia = hasFrame && mediaMode != mediaOff && mediaShader != nullptr && compositeShader != nullptr;
        const auto showScene = ! showMedia || mediaMode == mediaOverScene;

        // The model's buffer is exactly the view's size; pictures keep their own proportions,
        // less any black bars baked into the file (when Auto-Crop is on).
        const auto pictureWidth  = showModel ? (float) width  : (float) mediaWidth;
        const auto pictureHeight = showModel ? (float) height : (float) mediaHeight;
        const auto autoCrop = processor.state.getRawParameterValue (Params::mediaAutoCrop)->load() > 0.5f;
        auto crop = (showModel || ! autoCrop) ? juce::Rectangle<float> (0.0f, 0.0f, 1.0f, 1.0f) : mediaContent;
        auto croppedWidth  = pictureWidth  * crop.getWidth();
        auto croppedHeight = juce::jmax (1.0f, pictureHeight * crop.getHeight());
        juce::uint32 pictureTexture = showModel ? modelTarget.texture : mediaTexture;

        if (showMedia && hasB && ! hasA)
        {
            // Only layer B: it's the picture.
            pictureTexture = layerBTexture;
            turns = (layerBTurns + rotate) % 4;
            crop = { 0.0f, 0.0f, 1.0f, 1.0f };
            croppedWidth = (float) layerBWidth;
            croppedHeight = (float) juce::jmax (1, layerBHeight);
        }
        else if (showMedia && hasB && layerMixShader != nullptr)
        {
            // --- Pass 1a: layer B mixed into A's picture, upright and cropped, at A's proportions
            auto mixWidth  = turns % 2 == 0 ? croppedWidth : croppedHeight;
            auto mixHeight = turns % 2 == 0 ? croppedHeight : croppedWidth;
            const auto shrink = juce::jmin (1.0f, 1920.0f / juce::jmax (mixWidth, mixHeight));
            const auto mw = juce::jmax (16, juce::roundToInt (mixWidth * shrink));
            const auto mh = juce::jmax (16, juce::roundToInt (mixHeight * shrink));

            if (mw != layerMixWidth || mh != layerMixHeight || layerMixFramebuffer == 0)
            {
                if (layerMixTexture == 0) glGenTextures (1, &layerMixTexture);
                if (layerMixFramebuffer == 0) glGenFramebuffers (1, &layerMixFramebuffer);
                glBindTexture (GL_TEXTURE_2D, layerMixTexture);
                glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, mw, mh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
                glBindFramebuffer (GL_FRAMEBUFFER, layerMixFramebuffer);
                glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, layerMixTexture, 0);
                layerMixWidth = mw;
                layerMixHeight = mh;
            }

            glBindFramebuffer (GL_FRAMEBUFFER, layerMixFramebuffer);
            glViewport (0, 0, mw, mh);
            glActiveTexture (GL_TEXTURE1);
            glBindTexture (GL_TEXTURE_2D, layerBTexture);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, pictureTexture);

            const auto bTurns = layerBTurns % 4;
            layerMixShader->use();
            layerMixShader->setUniform ("uA", 0);
            layerMixShader->setUniform ("uB", 1);
            layerMixShader->setUniform ("uSize", (GLfloat) mw, (GLfloat) mh);
            layerMixShader->setUniform ("uATurns", (GLfloat) turns);
            layerMixShader->setUniform ("uACrop", crop.getX(), crop.getY(), crop.getRight(), crop.getBottom());
            layerMixShader->setUniform ("uBTurns", (GLfloat) bTurns);
            layerMixShader->setUniform ("uBAspect", bTurns % 2 == 0 ? (float) layerBWidth / (float) juce::jmax (1, layerBHeight)
                                                                    : (float) layerBHeight / (float) juce::jmax (1, layerBWidth));
            layerMixShader->setUniform ("uBZoom", v[layerBZoom]);
            layerMixShader->setUniform ("uBOffset", v[layerBX] - 0.5f, v[layerBY] - 0.5f);
            layerMixShader->setUniform ("uBOpacity", v[layerBOpacity]);
            layerMixShader->setUniform ("uBBlend", processor.state.getRawParameterValue (Params::layerBBlend)->load());
            drawQuad();

            pictureTexture = layerMixTexture;
            turns = 0;
            crop = { 0.0f, 0.0f, 1.0f, 1.0f };
            croppedWidth = (float) mw;
            croppedHeight = (float) mh;
        }

        const auto layers = processor.getEffectLayers();
        std::array<GLfloat, Params::numEffectLayers> layerTypes, layerAmounts;
        for (size_t l = 0; l < layers.size(); ++l)
        {
            layerTypes[l]   = (GLfloat) layers[l].type;
            layerAmounts[l] = layers[l].amount;
        }

        std::array<float, AudioAnalyzer::waveformSize> waveform;
        analyzer.getWaveform (waveform.data());

        // Uniforms both channels use: time, palette, waveform and audio.
        auto setShared = [&] (juce::OpenGLShaderProgram& shader)
        {
            shader.setUniform ("uResolution", (GLfloat) width, (GLfloat) height);
            shader.setUniform ("uTime",       time);
            shader.setUniform ("uHueOffset",  v[hue] + hueDrift);
            shader.setUniform ("uLow",        analyzer.getSource (srcLow));
            shader.setUniform ("uMid",        analyzer.getSource (srcMid));
            shader.setUniform ("uHigh",       analyzer.getSource (srcHigh));
            shader.setUniform ("uLevel",      analyzer.getSource (srcLevel));
            shader.setUniform ("uWave", waveform.data(), (GLsizei) waveform.size());
            glUniform3fv (glGetUniformLocation (shader.getProgramID(), "uStops"), Palettes::numStops, paletteStops.data());
        };

        // --- Pass 1: the scene channel, with its echo, into the offscreen buffer
        if (showScene)
        {
            glBindFramebuffer (GL_FRAMEBUFFER, dest.framebuffer);
            glViewport (0, 0, width, height);
            glActiveTexture (GL_TEXTURE2);
            glBindTexture (GL_TEXTURE_2D, particleTexture);
            glActiveTexture (GL_TEXTURE3);
            glBindTexture (GL_TEXTURE_2D, cymaticsTexture);
            glActiveTexture (GL_TEXTURE4);
            glBindTexture (GL_TEXTURE_2D, cellTexture);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, source.texture);

            sceneShader->use();
            setShared (*sceneShader);
            sceneShader->setUniform ("uPrev",       0);
            sceneShader->setUniform ("uParticles",  2);
            sceneShader->setUniform ("uCymatics",   3);
            sceneShader->setUniform ("uCells",      4);
            sceneShader->setUniform ("uCellScale",  cellScale);
            sceneShader->setUniform ("uCellEyepiece", cellEyepiece ? 1.0f : 0.0f);
            sceneShader->setUniform ("uAngle",      angle);
            sceneShader->setUniform ("uZoom",       v[zoom]);
            sceneShader->setUniform ("uWarp",       v[warp]);
            sceneShader->setUniform ("uSegments",   std::round (1.0f + v[kaleido] * 11.0f));
            sceneShader->setUniform ("uSaturation", v[saturation]);
            sceneShader->setUniform ("uBrightness", v[brightness]);
            sceneShader->setUniform ("uComplexity", v[complexity]);
            sceneShader->setUniform ("uTrails",     v[trails]);
            sceneShader->setUniform ("uFrameScale", frameScale);
            sceneShader->setUniform ("uEchoZoom",   v[echoZoom]);
            sceneShader->setUniform ("uEchoTwist",  v[echoTwist]);
            sceneShader->setUniform ("uWaveAmount", v[wave]);
            sceneShader->setUniform ("uSceneA",     (GLfloat) sceneFrom);
            sceneShader->setUniform ("uSceneB",     (GLfloat) sceneTo);
            sceneShader->setUniform ("uSceneMix",   sceneMix);
            sceneShader->setUniform ("uTransitionStyle", (GLfloat) transitionStyle);
            sceneShader->setUniform ("uTransitionSeed",  transitionSeed.x, transitionSeed.y);
            sceneShader->setUniform ("uWaveShape",  processor.state.getRawParameterValue (Params::waveShape)->load());

            // The MilkDrop motion controls, mapped to MilkDrop's own ranges (0.5 = neutral)
            sceneShader->setUniform ("uEchoCurve",   std::pow (2.0f, (v[echoCurve] - 0.5f) * 4.0f));
            sceneShader->setUniform ("uEchoStretch", 1.0f + (v[echoStretchX] - 0.5f) * 0.1f, 1.0f + (v[echoStretchY] - 0.5f) * 0.1f);
            sceneShader->setUniform ("uEchoCentre",  v[echoCentreX], v[echoCentreY]);
            sceneShader->setUniform ("uEchoDrift",   (v[echoDriftX] - 0.5f) * 0.03f, (v[echoDriftY] - 0.5f) * 0.03f);
            sceneShader->setUniform ("uEchoWarp",    v[echoWarp] * 6.0f);
            sceneShader->setUniform ("uWarpTime",    warpTime);
            sceneShader->setUniform ("uWarpScaleInverse", 1.0f / std::pow (4.0f, (v[echoWarpSize] - 0.5f) * 2.0f));
            sceneShader->setUniform ("uWarpFactors", 11.68f + 4.0f * std::cos (warpTime * 1.413f + 10.0f),
                                                     8.77f  + 3.0f * std::cos (warpTime * 1.113f + 7.0f),
                                                     10.54f + 3.0f * std::cos (warpTime * 1.233f + 3.0f),
                                                     11.49f + 4.0f * std::cos (warpTime * 0.933f + 5.0f));
            sceneShader->setUniform ("uDarkenCentre", processor.state.getRawParameterValue (Params::darkenCentre)->load());
            drawQuad();
        }

        finalTexture = dest.texture;
        finalFramebuffer = dest.framebuffer;

        if (showMedia)
        {
            // --- Pass 1b: the media channel: effect layers, its own transform, colour and trails
            ensureMediaTargets (width, height);
            const auto& mediaSource = mediaTargets[(size_t) (1 - currentMediaTarget)];
            const auto& mediaDest   = mediaTargets[(size_t) currentMediaTarget];

            glBindFramebuffer (GL_FRAMEBUFFER, mediaDest.framebuffer);
            glViewport (0, 0, width, height);
            glActiveTexture (GL_TEXTURE1);
            glBindTexture (GL_TEXTURE_2D, pictureTexture);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, mediaSource.texture);

            mediaShader->use();
            setShared (*mediaShader);
            mediaShader->setUniform ("uPrev",            0);
            mediaShader->setUniform ("uMedia",           1);
            mediaShader->setUniform ("uMediaTurns",      (GLfloat) turns);
            mediaShader->setUniform ("uMediaAspect",     turns % 2 == 0 ? croppedWidth / croppedHeight : croppedHeight / croppedWidth);
            mediaShader->setUniform ("uMediaFit",        processor.state.getRawParameterValue (Params::mediaFit)->load());
            mediaShader->setUniform ("uMediaEdges",      processor.state.getRawParameterValue (Params::mediaEdges)->load());
            mediaShader->setUniform ("uMediaCrop",       crop.getX(), crop.getY(), crop.getRight(), crop.getBottom());
            mediaShader->setUniform ("uMediaZoom",       v[mediaZoom]);
            mediaShader->setUniform ("uMediaAngle",      mediaAngle);
            mediaShader->setUniform ("uMediaOffset",     v[mediaX] - 0.5f, v[mediaY] - 0.5f);
            mediaShader->setUniform ("uMediaWarp",       v[mediaWarp]);
            mediaShader->setUniform ("uMediaTrails",     v[mediaTrails]);
            mediaShader->setUniform ("uFrameScale",      frameScale);
            mediaShader->setUniform ("uMediaBrightness", v[mediaBrightness]);
            mediaShader->setUniform ("uMediaSaturation", v[mediaSaturation]);
            mediaShader->setUniform ("uFxType",   layerTypes.data(),   (GLsizei) layerTypes.size());
            mediaShader->setUniform ("uFxAmount", layerAmounts.data(), (GLsizei) layerAmounts.size());
            drawQuad();
            currentMediaTarget = 1 - currentMediaTarget;

            // --- Pass 1c: lay the media over the scene with its blend mode and opacity
            glBindFramebuffer (GL_FRAMEBUFFER, compositeTarget.framebuffer);
            glActiveTexture (GL_TEXTURE1);
            glBindTexture (GL_TEXTURE_2D, mediaDest.texture);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, dest.texture);

            compositeShader->use();
            compositeShader->setUniform ("uScene",      0);
            compositeShader->setUniform ("uMediaImage", 1);
            compositeShader->setUniform ("uResolution", (GLfloat) width, (GLfloat) height);
            compositeShader->setUniform ("uSceneOn",    showScene ? 1.0f : 0.0f);
            compositeShader->setUniform ("uOpacity",    v[mediaOpacity]);
            compositeShader->setUniform ("uBlend",      processor.state.getRawParameterValue (Params::mediaBlend)->load());
            drawQuad();
            finalTexture = compositeTarget.texture;
            finalFramebuffer = compositeTarget.framebuffer;
        }

        // --- Pass 1d: custom shaders (see ShaderRenderer), each over the picture so far
        {
            std::array<float, AudioAnalyzer::spectrumSize> spectrum;
            analyzer.getSpectrum (spectrum.data());

            ShaderRenderer::Frame sf;
            sf.picture = finalTexture;
            sf.width = width;
            sf.height = height;
            sf.dt = dt;
            sf.low = analyzer.getSource (srcLow);
            sf.mid = analyzer.getSource (srcMid);
            sf.high = analyzer.getSource (srcHigh);
            sf.level = analyzer.getSource (srcLevel);
            sf.onset = analyzer.getSource (srcOnset);
            sf.beat = analyzer.getSource (srcBeat);
            sf.paletteStops = paletteStops.data();
            sf.waveform = waveform.data();
            sf.waveformSize = (int) waveform.size();
            sf.spectrum = spectrum.data();
            sf.spectrumSize = (int) spectrum.size();
            for (int slot = 0; slot < numShaderSlots; ++slot)
            {
                sf.mix[(size_t) slot] = v[(size_t) shaderMix (slot)];
                for (int k = 0; k < 4; ++k)
                    sf.sliders[(size_t) slot][(size_t) k] = v[(size_t) shaderInput (slot, k)];
                sf.blend[(size_t) slot] = (int) processor.state.getRawParameterValue (shaderBlend (slot))->load();
            }
            sf.targetFps = frameRateLimit > 0.0 ? frameRateLimit : 60.0;
            sf.quadVao = vao;
            sf.followSharedTier = monitorOnly;

            if (const auto shaded = shaderRenderer.render (context, processor.shaders, sf); shaded.texture != finalTexture)
            {
                finalTexture = shaded.texture;
                finalFramebuffer = shaded.framebuffer;
            }
        }

        lastFinalTexture = finalTexture;
        lastFinalFramebuffer = finalFramebuffer;
        lastFinalSize = { width, height };
    }

    // --- Pass 1e: a launch transition: the kept picture gives way to the new look
    if (launchRunning)
    {
        const auto progress = (float) ((now - launchStart) * 0.001 / juce::jmax (0.01f, launchSeconds));
        if (progress >= 1.0f || snapshotTarget.texture == 0)
        {
            launchRunning = false;
        }
        else
        {
            ensureTarget (transitionTarget, transitionTargetSize, width, height);
            glBindFramebuffer (GL_FRAMEBUFFER, transitionTarget.framebuffer);
            glViewport (0, 0, width, height);
            glActiveTexture (GL_TEXTURE1);
            glBindTexture (GL_TEXTURE_2D, snapshotTarget.texture);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, finalTexture);

            transitionShader->use();
            transitionShader->setUniform ("uImage",      0);
            transitionShader->setUniform ("uSnapshot",   1);
            transitionShader->setUniform ("uResolution", (GLfloat) width, (GLfloat) height);
            transitionShader->setUniform ("uProgress",   progress);
            transitionShader->setUniform ("uStyle",      (GLfloat) launchStyle);
            transitionShader->setUniform ("uSeed",       launchSeed.x, launchSeed.y);
            drawQuad();
            finalTexture = transitionTarget.texture;
            finalFramebuffer = transitionTarget.framebuffer;
        }
    }

    // What's on screen, kept when a launch goes (see the start of this function)
    shownFramebuffer = finalFramebuffer;
    shownSize = { width, height };

    // --- Pass 2: offscreen buffer to the screen. While an app is receiving over Syphon or a
    // recording is running, the final picture goes into a texture first; it's sent and
    // recorded from there, then copied to the screen.
    const auto sending = ownsOutput && syphon.update (context.getRawContext(), processor.syphonEnabled.load(), "Lumen");
    if (ownsOutput)
        processor.syphonHasClients.store (sending);

    // With a frame rate limit, the picture is kept so it can be shown again between frames.
    const auto mapped = stageView && processor.mapEnabled.load() && mapShader != nullptr;
    const auto mirroring = stageView && processor.stageMirror.isWanted();
    const auto offscreen = mirroring || sending || recording || mapped || frameRateLimit > 0.0 || width != viewWidth || height != viewHeight;
    if (offscreen)
        ensureOutputTarget (width, height);

    glBindFramebuffer (GL_FRAMEBUFFER, offscreen ? outputTarget.framebuffer : (GLuint) screenFramebuffer);
    glViewport (0, 0, width, height);
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, finalTexture);

    presentShader->use();
    presentShader->setUniform ("uImage",      0);
    presentShader->setUniform ("uResolution", (GLfloat) width, (GLfloat) height);
    presentShader->setUniform ("uFlash",      flashes.flash);
    presentShader->setUniform ("uVideoEcho",       v[videoEcho]);
    presentShader->setUniform ("uVideoEchoZoom",   1.0f + v[videoEchoZoom] * 2.0f);   // 1x to 3x, 2x in the middle (MilkDrop's default)
    presentShader->setUniform ("uVideoEchoOrient", processor.state.getRawParameterValue (Params::videoEchoOrient)->load());
    presentShader->setUniform ("uCornerTint",      v[cornerTint]);
    presentShader->setUniform ("uPunch",    punchLevel);
    presentShader->setUniform ("uInvert",   flashes.invert ? 1.0f : 0.0f);
    presentShader->setUniform ("uWhite",    flashes.white);
    presentShader->setUniform ("uDark",     1.0f - (flashes.dark ? 0.0f : 1.0f) * (1.0f - blackoutLevel));   // strobe and blackout
    presentShader->setUniform ("uFilters", processor.state.getRawParameterValue (Params::filterBrighten)->load(),
                                           processor.state.getRawParameterValue (Params::filterDarken)->load(),
                                           processor.state.getRawParameterValue (Params::filterSolarize)->load(),
                                           processor.state.getRawParameterValue (Params::filterInvert)->load());

    // MilkDrop's corner shading: each corner drifts through soft tints (VideoEcho::Draw in projectM)
    {
        std::array<GLfloat, 12> shade;
        const auto t = (float) realTime * 30.0f;
        for (int corner = 0; corner < 4; ++corner)
        {
            const auto i = (float) corner;
            float c[3] { 0.6f + 0.3f * std::sin (t * 0.0143f + 3.0f + i * 21.0f + hueOffsets[3]),
                         0.6f + 0.3f * std::sin (t * 0.0107f + 1.0f + i * 13.0f + hueOffsets[1]),
                         0.6f + 0.3f * std::sin (t * 0.0129f + 6.0f + i * 9.0f  + hueOffsets[2]) };
            const auto biggest = juce::jmax (c[0], c[1], c[2]);
            for (int k = 0; k < 3; ++k)
                shade[(size_t) (corner * 3 + k)] = 0.5f + 0.5f * c[k] / biggest;
        }
        glUniform3fv (glGetUniformLocation (presentShader->getProgramID(), "uShade"), 4, shade.data());
    }
    drawQuad();

    drawOverlays (width, height, dt);

    if (offscreen)
    {
        if (recording)
            captureFrame (width, height);

        if (mirroring)
            sendToMirror (width, height);

        presentOutput (viewWidth, viewHeight, (GLuint) screenFramebuffer);

        if (sending)
            syphon.publish (outputTarget.texture, width, height);
    }

    glBindTexture (GL_TEXTURE_2D, 0);
    if (! frozen)
        currentTarget = 1 - currentTarget;
    lastFrameKept = offscreen;

    if (autoScaleOn)
        endGpuTiming (frameRateLimit > 0.0 ? frameRateLimit : 60.0, now);
    lastViewSize = { viewWidth, viewHeight };
}

// The finished picture to the screen: onto the mapped shape on a mapped stage, otherwise
// fitted to the view.
void VisualizerComponent::presentOutput (int viewWidth, int viewHeight, GLuint screenFramebuffer)
{
    if (! stageView || ! processor.mapEnabled.load() || mapShader == nullptr)
    {
        blitOutputToScreen (viewWidth, viewHeight, screenFramebuffer);
        return;
    }

    // The meshes, rebuilt when the layout, the selection or the window changes: all the
    // surfaces in one buffer, each drawn from its own stretch of indices.
    if (const auto version = processor.mapVersion.load(); version != meshVersion || meshSize != juce::Point<int> (viewWidth, viewHeight))
    {
        meshVersion = version;
        meshSize = { viewWidth, viewHeight };

        const auto layout = processor.getProjectionLayout();
        const auto current = juce::jlimit (0, (int) layout.surfaces.size() - 1, processor.mapSurface.load());
        std::vector<float> vertices;   // x, y, picture u, v, surface u, v
        std::vector<juce::uint32> indices;
        meshParts.clear();

        for (const auto& surface : layout.surfaces)
        {
            std::vector<ProjectionMap::Vertex> mesh;
            std::vector<juce::uint32> meshIndices;
            surface.shape.buildMesh ((float) viewWidth, (float) viewHeight, 48, mesh, meshIndices);

            const auto first = (juce::uint32) (vertices.size() / 6);
            const auto& src = surface.source;
            for (const auto& v : mesh)
            {
                const auto pictureU = src.getX() + v.u * src.getWidth();
                const auto pictureV = 1.0f - (src.getY() + (1.0f - v.v) * src.getHeight());   // the picture's rows run bottom-up
                vertices.insert (vertices.end(), { v.x, v.y, pictureU, pictureV, v.u, v.v });
            }

            MeshPart part;
            part.first = (int) indices.size();
            part.count = (int) meshIndices.size();
            part.visible = surface.visible;
            part.mask = surface.mask;
            part.soft = { surface.soft[ProjectionLayout::Surface::left], surface.soft[ProjectionLayout::Surface::right],
                          surface.soft[ProjectionLayout::Surface::bottom], surface.soft[ProjectionLayout::Surface::top] };
            part.softCurve = surface.softCurve;
            meshParts.push_back (part);
            for (auto index : meshIndices)
                indices.push_back (index + first);
        }

        if (meshVao == 0)
        {
            glGenVertexArrays (1, &meshVao);
            glGenBuffers (1, &meshVbo);
            glGenBuffers (1, &meshIbo);
        }

        const auto stride = (GLsizei) (6 * sizeof (float));
        const auto localAttribute = glGetAttribLocation (mapShader->getProgramID(), "local");
        glBindVertexArray (meshVao);
        glBindBuffer (GL_ARRAY_BUFFER, meshVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (vertices.size() * sizeof (float)), vertices.data(), GL_DYNAMIC_DRAW);
        glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, meshIbo);
        glBufferData (GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) (indices.size() * sizeof (juce::uint32)), indices.data(), GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 4, GL_FLOAT, GL_FALSE, stride, nullptr);
        if (localAttribute >= 0)
        {
            glEnableVertexAttribArray ((GLuint) localAttribute);
            glVertexAttribPointer ((GLuint) localAttribute, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*> (4 * sizeof (float)));
        }
        glBindVertexArray (0);
        glBindBuffer (GL_ARRAY_BUFFER, 0);
        meshSelected = current;

        // The handles, in screen pixels counted from the bottom as OpenGL does: the selected
        // surface's corners and edge points, then the other surfaces' corners.
        meshHandles.clear();
        meshHandleStyles.clear();
        auto addHandle = [&] (juce::Point<float> h, float style)
        {
            if (meshHandleStyles.size() >= 64)
                return;
            meshHandles.push_back (h.x * (float) viewWidth);
            meshHandles.push_back ((1.0f - h.y) * (float) viewHeight);
            meshHandleStyles.push_back (style);
        };

        const auto& shape = layout.surfaces[(size_t) current].shape;
        for (int i = 0; i < shape.numHandles(); ++i)
            addHandle (shape.getHandle (i), ProjectionMap::isCorner (i) ? 0.0f : 1.0f);
        for (int k = 0; k < (int) layout.surfaces.size(); ++k)
            for (int i = 0; i < 4 && k != current; ++i)
                addHandle (layout.surfaces[(size_t) k].shape.corners[(size_t) i], 2.0f);
    }

    glBindFramebuffer (GL_FRAMEBUFFER, screenFramebuffer);
    glViewport (0, 0, viewWidth, viewHeight);
    glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
    glClear (GL_COLOR_BUFFER_BIT);

    const auto editing = processor.mapEditing.load();
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, outputTarget.texture);
    mapShader->use();
    mapShader->setUniform ("uImage", 0);
    mapShader->setUniform ("uView", (GLfloat) viewWidth, (GLfloat) viewHeight);
    mapShader->setUniform ("uEditing", editing ? 1.0f : 0.0f);
    glBindVertexArray (meshVao);

    // Each surface over what's drawn so far (premultiplied), so soft edges blend where two
    // overlap; the masks last, over all of the picture.
    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    for (const auto masks : { false, true })
    {
        for (size_t k = 0; k < meshParts.size(); ++k)
        {
            const auto& part = meshParts[k];
            if (part.mask != masks || (! part.visible && ! editing))
                continue;   // switched off: only shown (dimmed) while editing, so it can be found

            mapShader->setUniform ("uSelected", (int) k == meshSelected ? 1.0f : 0.0f);
            mapShader->setUniform ("uHidden", part.visible ? 0.0f : 1.0f);
            mapShader->setUniform ("uMask", part.mask ? 1.0f : 0.0f);
            mapShader->setUniform ("uSoft", part.soft[0], part.soft[1], part.soft[2], part.soft[3]);
            mapShader->setUniform ("uSoftCurve", part.softCurve);
            glDrawElements (GL_TRIANGLES, part.count, GL_UNSIGNED_INT, reinterpret_cast<const void*> ((size_t) part.first * sizeof (juce::uint32)));
        }
    }
    glDisable (GL_BLEND);

    glBindVertexArray (0);
    glBindTexture (GL_TEXTURE_2D, 0);

    if (editing && handleShader != nullptr && ! meshHandleStyles.empty())
    {
        glEnable (GL_BLEND);
        glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        handleShader->use();
        const auto count = (GLsizei) meshHandleStyles.size();
        glUniform2fv (glGetUniformLocation (handleShader->getProgramID(), "uHandles"), count, meshHandles.data());
        glUniform1fv (glGetUniformLocation (handleShader->getProgramID(), "uStyles"), count, meshHandleStyles.data());
        handleShader->setUniform ("uCount", (GLfloat) count);
        handleShader->setUniform ("uSelected", (GLfloat) processor.mapSelected.load());   // only the selected surface's come first
        drawQuad();
        glDisable (GL_BLEND);
    }
}

// Copies the finished picture to the screen, fitted to the view and keeping its shape.
void VisualizerComponent::blitOutputToScreen (int viewWidth, int viewHeight, GLuint screenFramebuffer)
{
    blitToScreen (outputTarget.framebuffer, outputWidth, outputHeight, viewWidth, viewHeight, screenFramebuffer);
}

void VisualizerComponent::blitToScreen (GLuint source, int width, int height, int viewWidth, int viewHeight, GLuint screenFramebuffer)
{
    const auto fit = juce::jmin ((double) viewWidth / width, (double) viewHeight / height);
    const auto shownWidth  = juce::roundToInt (width * fit), shownHeight = juce::roundToInt (height * fit);
    const auto x = (viewWidth - shownWidth) / 2, y = (viewHeight - shownHeight) / 2;
    const auto exact = shownWidth == width && shownHeight == height;

    glBindFramebuffer (GL_FRAMEBUFFER, screenFramebuffer);
    if (shownWidth != viewWidth || shownHeight != viewHeight)
    {
        glViewport (0, 0, viewWidth, viewHeight);
        glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
        glClear (GL_COLOR_BUFFER_BIT);
    }

    glBindFramebuffer (GL_READ_FRAMEBUFFER, source);
    glBindFramebuffer (GL_DRAW_FRAMEBUFFER, screenFramebuffer);
    glBlitFramebuffer (0, 0, width, height, x, y, x + shownWidth, y + shownHeight,
                       GL_COLOR_BUFFER_BIT, exact ? GL_NEAREST : GL_LINEAR);
    glBindFramebuffer (GL_FRAMEBUFFER, screenFramebuffer);
    glViewport (0, 0, viewWidth, viewHeight);
}

// Between frames under a frame rate limit: the last picture again. False if there isn't one
// to show (it went straight to the screen, or the view has changed size since).
bool VisualizerComponent::showLastFrame()
{
    const auto scale = context.getRenderingScale();
    const juce::Point<int> viewSize { juce::jmax (1, juce::roundToInt (scale * logicalWidth.load())),
                                      juce::jmax (1, juce::roundToInt (scale * logicalHeight.load())) };

    if (! lastFrameKept || outputTarget.framebuffer == 0 || viewSize != lastViewSize)
        return false;

    GLint screenFramebuffer = 0;
    glGetIntegerv (GL_FRAMEBUFFER_BINDING, &screenFramebuffer);
    presentOutput (viewSize.x, viewSize.y, (GLuint) screenFramebuffer);
    return true;
}

// Only one view per plugin instance sends over Syphon and records: the first one that
// renders, unless a pop-out window opens, which takes over until it closes.
bool VisualizerComponent::claimOutput()
{
    const void* self = this;
    auto owner = processor.outputOwner.load();

    if (owner == self)
        return true;

    if (owner == nullptr || (stageView && ! processor.outputOwnerIsPreferred.load()))
    {
        if (processor.outputOwner.compare_exchange_strong (owner, self))
        {
            processor.outputOwnerIsPreferred.store (stageView);
            return true;
        }
    }

    return false;
}

void VisualizerComponent::captureFrame (int width, int height)
{
    const auto bytes = (GLsizeiptr) width * height * 4;

    if (readbackWidth != width || readbackHeight != height || readbackBuffers[0] == 0)
    {
        releaseReadback();
        glGenBuffers (numReadbacks, readbackBuffers.data());
        for (auto buffer : readbackBuffers)
        {
            glBindBuffer (GL_PIXEL_PACK_BUFFER, buffer);
            glBufferData (GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_STREAM_READ);
        }
        readbackWidth = width;
        readbackHeight = height;
    }

    // Ask for this frame...
    glBindFramebuffer (GL_READ_FRAMEBUFFER, outputTarget.framebuffer);
    glPixelStorei (GL_PACK_ALIGNMENT, 4);
    glBindBuffer (GL_PIXEL_PACK_BUFFER, readbackBuffers[(size_t) readbackIndex]);
    glReadPixels (0, 0, width, height, GL_BGRA, bgraPixels, nullptr);
    readbackTimes[(size_t) readbackIndex] = processor.recorder.getTime();
    readbackPending[(size_t) readbackIndex] = true;
    readbackIndex = (readbackIndex + 1) % numReadbacks;

    // ...and collect the one from two frames ago, which the GPU has finished by now.
    if (readbackPending[(size_t) readbackIndex])
    {
        glBindBuffer (GL_PIXEL_PACK_BUFFER, readbackBuffers[(size_t) readbackIndex]);
        if (auto* pixels = glMapBufferRange (GL_PIXEL_PACK_BUFFER, 0, bytes, GL_MAP_READ_BIT))
        {
            processor.recorder.pushFrame (static_cast<const juce::uint8*> (pixels), width, height,
                                          readbackTimes[(size_t) readbackIndex]);
            glUnmapBuffer (GL_PIXEL_PACK_BUFFER);
        }
        readbackPending[(size_t) readbackIndex] = false;
    }

    glBindBuffer (GL_PIXEL_PACK_BUFFER, 0);
}

//==============================================================================
namespace
{
    // The picture inside any black bars baked into a frame (a vertical phone video in a
    // landscape frame, say), in pixels. Empty for a frame that's dark all over.
    juce::Rectangle<int> findContent (const MediaFrame& frame)
    {
        const auto w = frame.width, h = frame.height;
        const auto* pixels = frame.pixels.data();
        constexpr int samples = 40;

        auto bright = [=] (int x, int y)
        {
            const auto* p = pixels + ((size_t) y * (size_t) w + (size_t) x) * 4;   // B, G, R, A
            return p[0] * 11 + p[1] * 59 + p[2] * 30 > 2800;   // brighter than about 28 of 255
        };
        auto column = [&] (int x) { for (int i = 0; i < samples; ++i) if (bright (x, (2 * i + 1) * h / (2 * samples))) return true; return false; };
        auto row    = [&] (int y) { for (int i = 0; i < samples; ++i) if (bright ((2 * i + 1) * w / (2 * samples), y)) return true; return false; };

        int left = 0, right = w - 1, top = 0, bottom = h - 1;
        while (left < w / 2 && ! column (left))     ++left;
        if (left >= w / 2)
            return {};
        while (right > w / 2 && ! column (right))   --right;
        while (top < h / 2 && ! row (top))          ++top;
        while (bottom > h / 2 && ! row (bottom))    --bottom;

        return { left, top, right - left + 1, bottom - top + 1 };
    }
}

// Black bars are found on a sample of frames. The picture area only ever grows while the same
// file plays, so a dark scene can't make it crop into the picture itself.
void VisualizerComponent::updateBarDetection (const MediaFrame& frame, juce::uint32 loadCount)
{
    if (loadCount != barsLoadCount || frame.width != barsFrameSize.x || frame.height != barsFrameSize.y)
    {
        barsLoadCount = loadCount;
        barsFrameSize = { frame.width, frame.height };
        contentPixels = {};
        mediaContent = { 0.0f, 0.0f, 1.0f, 1.0f };
        framesUntilBarCheck = 0;
    }

    if (--framesUntilBarCheck > 0)
        return;

    framesUntilBarCheck = 8;   // every eighth frame is plenty: the bars don't move
    const auto found = findContent (frame);
    if (found.isEmpty())
        return;

    contentPixels = contentPixels.isEmpty() ? found : contentPixels.getUnion (found);

    // Only crop real bars (at least 2% of the frame), and leave a pixel's margin so the
    // bars' edge doesn't bleed in.
    const auto w = (float) frame.width, h = (float) frame.height;
    auto area = contentPixels.toFloat();
    if (area.getX() < w * 0.02f)                    area.setLeft (0.0f);
    if (w - area.getRight() < w * 0.02f)            area.setRight (w);
    if (area.getY() < h * 0.02f)                    area.setTop (0.0f);
    if (h - area.getBottom() < h * 0.02f)           area.setBottom (h);
    if (area.getWidth() < w * 0.2f || area.getHeight() < h * 0.2f)
        return;   // too small to be a picture: probably a dark frame with a small bright spot

    area = area.reduced (area.getX() > 0.0f || area.getRight() < w ? 1.0f : 0.0f,
                         area.getY() > 0.0f || area.getBottom() < h ? 1.0f : 0.0f);
    mediaContent = { area.getX() / w, area.getY() / h, area.getWidth() / w, area.getHeight() / h };
}

//==============================================================================
// Logo and text, over the final picture. Their show switches fade them in and out.
void VisualizerComponent::drawOverlays (int width, int height, float dt)
{
    if (overlayShader == nullptr)
        return;

    const auto snapshot = processor.overlays.get();
    auto param = [this] (const juce::String& id) { return processor.state.getRawParameterValue (id)->load(); };

    const auto fadeStep = dt / 0.4f;
    logoFade = juce::jlimit (0.0f, 1.0f, logoFade + (param (Params::logoShow) > 0.5f && snapshot.logo != nullptr ? fadeStep : -fadeStep));
    textFade = juce::jlimit (0.0f, 1.0f, textFade + (param (Params::textShow) > 0.5f && snapshot.text != nullptr ? fadeStep : -fadeStep));

    if (logoFade <= 0.0f && textFade <= 0.0f)
        return;

    const auto visible = (1.0f - strobeDark) * (1.0f - blackoutLevel);   // blackout and strobe cover them too
    if (visible <= 0.0f)
        return;

    const auto upload = uploadPicture;

    upload (logoTexture, logoTextureId, snapshot.logoId, snapshot.logo.get());

    // A new cue crossfades from the one before; other changes (typing, a new font) are instant.
    if (snapshot.textId != textTextureId)
    {
        if (snapshot.cue != shownTextCue && shownTextPicture != nullptr && snapshot.text != nullptr && textTexture != 0)
        {
            std::swap (textTexture, previousTextTexture);
            previousTextPicture = shownTextPicture;
            cueFade = 0.0f;
        }
        shownTextCue = snapshot.cue;
        shownTextPicture = snapshot.text;
    }
    upload (textTexture, textTextureId, snapshot.textId, snapshot.text.get());
    cueFade = juce::jmin (1.0f, cueFade + dt / 0.35f);

    // Sizes in pixels: the logo by its height, the text by its line height.
    const auto W = (float) width, H = (float) height;
    const auto margin = H * 0.05f;
    juce::Point<float> logoSize, textSize;

    if (snapshot.logo != nullptr)
    {
        const auto& f = snapshot.logo->frame;
        auto h = H * (0.05f + param (Params::logoSize) * 0.55f);
        auto w = h * (float) f.width / (float) juce::jmax (1, f.height);
        if (w > W - margin * 2.0f) { h *= (W - margin * 2.0f) / w; w = W - margin * 2.0f; }
        logoSize = { w, h };
    }

    auto sizeOfText = [&] (const Overlays::Picture& picture)
    {
        const auto& f = picture.frame;
        const auto scale = H * (0.02f + param (Params::textSize) * 0.18f) / juce::jmax (1.0f, picture.lineHeight);
        juce::Point<float> size { (float) f.width * scale, (float) f.height * scale };
        if (size.x > W) size *= W / size.x;
        return size;
    };

    if (snapshot.text != nullptr)
        textSize = sizeOfText (*snapshot.text);

    // Place each in its corner/edge; if both share a position, stack them (logo first,
    // or above the text at the bottom).
    const auto logoPos = (int) param (Params::logoPosition), textPos = (int) param (Params::textPosition);
    auto place = [&] (int pos, juce::Point<float> size, float shift)
    {
        const auto col = pos % 3, row = pos / 3;
        const auto x = col == 0 ? margin : col == 1 ? (W - size.x) * 0.5f : W - margin - size.x;
        const auto y = row == 0 ? margin : row == 1 ? (H - size.y) * 0.5f : H - margin - size.y;
        return juce::Rectangle<float> (x, y + shift, size.x, size.y);
    };

    auto logoRect = place (logoPos, logoSize, 0.0f);
    auto textRect = place (textPos, textSize, 0.0f);

    if (logoPos == textPos && logoFade > 0.0f && textFade > 0.0f)
    {
        const auto gap = H * 0.01f;
        const auto row = logoPos / 3;
        const auto total = logoSize.y + gap + textSize.y;

        if (row == 0)      { textRect = place (textPos, textSize, logoSize.y + gap); }
        else if (row == 2) { logoRect = place (logoPos, logoSize, -(textSize.y + gap)); }
        else
        {
            logoRect = place (logoPos, logoSize, (logoSize.y - total) * 0.5f);
            textRect = place (textPos, textSize, (H - total) * 0.5f + logoSize.y + gap - (H - textSize.y) * 0.5f);
        }
    }

    else if (logoFade > 0.0f && textFade > 0.0f && textRect.intersects (logoRect))
    {
        // Different positions that still collide (wide text, narrow window): move the text
        // clear of the logo, above it at the bottom of the screen, below it elsewhere.
        const auto gap = H * 0.01f;
        textRect.setY (textPos / 3 == 2 ? logoRect.getY() - gap - textRect.getHeight() : logoRect.getBottom() + gap);
    }

    // The logo can pulse with the bass.
    const auto pulse = 1.0f + param (Params::logoPulse) * 0.3f * processor.analyzer.getSource (Params::srcLow);
    logoRect = logoRect.withSizeKeepingCentre (logoRect.getWidth() * pulse, logoRect.getHeight() * pulse);

    // The text's Motion, by React: pushed by the music.
    using namespace Params;
    const auto motion = (int) param (Params::textMotion);
    const auto react = param (Params::textReact);
    auto& audio = processor.analyzer;
    float textScale = 1.0f, textAngle = 0.0f, glitch = 0.0f, flicker = 1.0f;
    juce::Point<float> textShift;

    switch (motion)
    {
        case motionPulse:   textScale = 1.0f + react * 0.45f * audio.getSource (srcLow); break;
        case motionBounce:
        {
            const auto k = 1.0f - audio.getSource (srcBeat);   // up on the beat, falling back
            textShift.y = -react * H * 0.06f * k * k * k;
            break;
        }
        case motionWobble:
            textAngle = (float) std::sin (realTime * 1.6) * react * 0.14f;
            textShift.x = (float) std::sin (realTime * 0.9) * react * W * 0.01f;
            break;
        case motionShake:
        {
            const auto hit = audio.getSource (srcOnset);
            textShift = { (overlayRandom.nextFloat() - 0.5f) * react * H * 0.05f * hit,
                          (overlayRandom.nextFloat() - 0.5f) * react * H * 0.05f * hit };
            break;
        }
        case motionGlitch:
            glitch = react * juce::jmax (audio.getSource (srcOnset), audio.getDrum (AudioAnalyzer::snare));
            if (glitch > 0.05f)
                glitchSeed = overlayRandom.nextFloat() * 100.0f;
            break;
        case motionFlicker:
            flicker = 1.0f - react * 0.9f * audio.getSource (srcHigh) * overlayRandom.nextFloat();
            break;
        default: break;
    }

    // Colour: its own, or from the palette (the brightest colour, or cycling through them),
    // brightened so it stays readable.
    auto tint = snapshot.textColour;
    if (const auto mode = (int) param (Params::textColour); mode > 0)
    {
        juce::Vector3D<float> c;
        if (mode == 1)
        {
            auto best = -1.0f;
            for (auto& stop : paletteShown)
                if (const auto luma = stop.x * 0.3f + stop.y * 0.6f + stop.z * 0.1f; luma > best) { best = luma; c = stop; }
        }
        else
        {
            const auto position = (float) std::fmod (realTime * 0.12, 1.0) * (float) paletteShown.size();
            const auto i = (int) position % (int) paletteShown.size();
            const auto& a = paletteShown[(size_t) i];
            const auto& b = paletteShown[(size_t) ((i + 1) % (int) paletteShown.size())];
            c = a + (b - a) * (position - std::floor (position));
        }
        const auto peak = juce::jmax (0.05f, c.x, c.y, c.z);
        tint = juce::Colour::fromFloatRGBA (c.x / peak, c.y / peak, c.z / peak, 1.0f);
    }

    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   // premultiplied alpha
    glActiveTexture (GL_TEXTURE0);
    overlayShader->use();
    overlayShader->setUniform ("uImage", 0);
    overlayShader->setUniform ("uAspect", W / H);

    auto draw = [&] (juce::uint32 texture, juce::Rectangle<float> r, float opacity, juce::Colour colour, float turn, float glitchAmount)
    {
        if (texture == 0 || opacity <= 0.0f || r.isEmpty())
            return;

        glBindTexture (GL_TEXTURE_2D, texture);
        overlayShader->setUniform ("uRect", r.getX() / W * 2.0f - 1.0f, 1.0f - r.getBottom() / H * 2.0f,
                                            r.getRight() / W * 2.0f - 1.0f, 1.0f - r.getY() / H * 2.0f);
        overlayShader->setUniform ("uOpacity", opacity);
        overlayShader->setUniform ("uTint", colour.getFloatRed(), colour.getFloatGreen(), colour.getFloatBlue());
        overlayShader->setUniform ("uAngle", turn);
        overlayShader->setUniform ("uGlitch", glitchAmount);
        overlayShader->setUniform ("uSeed", glitchSeed);
        drawQuad();
    };

    if (snapshot.logo != nullptr)
        draw (logoTexture, logoRect, visible * logoFade * param (Params::logoOpacity), juce::Colours::white, 0.0f, 0.0f);

    if (snapshot.text != nullptr)
    {
        const auto opacity = visible * textFade * param (Params::textOpacity) * flicker;
        auto moved = [&] (juce::Rectangle<float> r)
        {
            return r.withSizeKeepingCentre (r.getWidth() * textScale, r.getHeight() * textScale) + textShift;
        };

        // The cue before, fading out where it was (same position, its own size)
        if (cueFade < 1.0f && previousTextPicture != nullptr)
        {
            const auto size = sizeOfText (*previousTextPicture);
            const auto previousRect = juce::Rectangle<float> (size.x, size.y).withCentre (textRect.getCentre());
            draw (previousTextTexture, moved (previousRect), opacity * (1.0f - cueFade), tint, textAngle, glitch);
        }

        draw (textTexture, moved (textRect), opacity * cueFade, tint, textAngle, glitch);
    }

    glDisable (GL_BLEND);
}

void VisualizerComponent::releaseReadback()
{
    if (readbackBuffers[0] != 0)
        glDeleteBuffers (numReadbacks, readbackBuffers.data());

    readbackBuffers = {};
    readbackPending = {};
    readbackIndex = readbackWidth = readbackHeight = 0;
}

// The stage: a small copy of the finished picture for the preview. Like a recording's frames,
// it's collected two frames after it's asked for, so the graphics chip never has to wait.
void VisualizerComponent::sendToMirror (int width, int height)
{
    const auto size = processor.stageMirror.getSizeFor (width, height);
    const auto bytes = (GLsizeiptr) size.x * size.y * 4;

    if (size != mirrorSize || mirrorBuffers[0] == 0)
    {
        releaseMirror();
        ensureTarget (mirrorTarget, mirrorSize, size.x, size.y);
        glGenBuffers ((GLsizei) mirrorBuffers.size(), mirrorBuffers.data());
        for (auto buffer : mirrorBuffers)
        {
            glBindBuffer (GL_PIXEL_PACK_BUFFER, buffer);
            glBufferData (GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_STREAM_READ);
        }
    }

    glBindFramebuffer (GL_READ_FRAMEBUFFER, outputTarget.framebuffer);
    glBindFramebuffer (GL_DRAW_FRAMEBUFFER, mirrorTarget.framebuffer);
    glBlitFramebuffer (0, 0, width, height, 0, 0, size.x, size.y, GL_COLOR_BUFFER_BIT, GL_LINEAR);

    glBindFramebuffer (GL_READ_FRAMEBUFFER, mirrorTarget.framebuffer);
    glPixelStorei (GL_PACK_ALIGNMENT, 4);
    glBindBuffer (GL_PIXEL_PACK_BUFFER, mirrorBuffers[(size_t) mirrorIndex]);
    glReadPixels (0, 0, size.x, size.y, GL_BGRA, bgraPixels, nullptr);
    mirrorPending[(size_t) mirrorIndex] = true;
    mirrorIndex = (mirrorIndex + 1) % (int) mirrorBuffers.size();

    if (mirrorPending[(size_t) mirrorIndex])
    {
        glBindBuffer (GL_PIXEL_PACK_BUFFER, mirrorBuffers[(size_t) mirrorIndex]);
        if (auto* pixels = glMapBufferRange (GL_PIXEL_PACK_BUFFER, 0, bytes, GL_MAP_READ_BIT))
        {
            processor.stageMirror.push (static_cast<const juce::uint8*> (pixels), size.x, size.y);
            glUnmapBuffer (GL_PIXEL_PACK_BUFFER);
        }
        mirrorPending[(size_t) mirrorIndex] = false;
    }

    glBindBuffer (GL_PIXEL_PACK_BUFFER, 0);
}

// The preview: the stage's newest picture, fitted to this view. False if the stage isn't open
// or isn't sending yet, so this view draws the visuals itself.
bool VisualizerComponent::showMirror()
{
    const void* self = this;
    if (! processor.outputOwnerIsPreferred.load() || processor.outputOwner.load() == self)
        return false;

    auto& mirror = processor.stageMirror;
    mirror.want (logicalWidth.load(), logicalHeight.load());   // points: a preview needn't be Retina-sharp
    if (! mirror.isLive())
        return false;

    GLint screenFramebuffer = 0;
    glGetIntegerv (GL_FRAMEBUFFER_BINDING, &screenFramebuffer);

    mirror.pull (mirrorSeen, [this] (const juce::uint8* pixels, int width, int height)
    {
        ensureTarget (mirrorTarget, mirrorSize, width, height);
        glBindTexture (GL_TEXTURE_2D, mirrorTarget.texture);
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA, bgraPixels, pixels);
        glBindTexture (GL_TEXTURE_2D, 0);
    });

    if (mirrorTarget.framebuffer == 0)
        return false;

    // Syphon and recording are the stage's now.
    syphon.stop();
    releaseReadback();

    const auto scale = context.getRenderingScale();
    blitToScreen (mirrorTarget.framebuffer, mirrorSize.x, mirrorSize.y,
                  juce::jmax (1, juce::roundToInt (scale * logicalWidth.load())),
                  juce::jmax (1, juce::roundToInt (scale * logicalHeight.load())), (GLuint) screenFramebuffer);

    // Ready to carry on drawing when the stage closes: nothing old to show, no launch to replay.
    lastFrameTime = juce::Time::getMillisecondCounterHiRes();
    lastFrameKept = false;
    launchRunning = false;
    seenLaunchId = processor.launcher.getTransition().id;
    return true;
}

void VisualizerComponent::releaseMirror()
{
    if (mirrorBuffers[0] != 0)
        glDeleteBuffers ((GLsizei) mirrorBuffers.size(), mirrorBuffers.data());
    mirrorBuffers = {};
    mirrorPending = {};
    mirrorIndex = 0;
    mirrorSeen = 0;
    releaseTarget (mirrorTarget, mirrorSize);
}

void VisualizerComponent::ensureOutputTarget (int width, int height)
{
    if (width == outputWidth && height == outputHeight && outputTarget.framebuffer != 0)
        return;

    releaseOutputTarget();
    outputWidth = width;
    outputHeight = height;

    glGenTextures (1, &outputTarget.texture);
    glBindTexture (GL_TEXTURE_2D, outputTarget.texture);
    glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture (GL_TEXTURE_2D, 0);

    glGenFramebuffers (1, &outputTarget.framebuffer);
    glBindFramebuffer (GL_FRAMEBUFFER, outputTarget.framebuffer);
    glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTarget.texture, 0);
}

void VisualizerComponent::releaseOutputTarget()
{
    if (outputTarget.framebuffer != 0) glDeleteFramebuffers (1, &outputTarget.framebuffer);
    if (outputTarget.texture != 0)     glDeleteTextures (1, &outputTarget.texture);
    outputTarget = {};
    outputWidth = outputHeight = 0;
}

//==============================================================================
// Auto resolution. Each view times its frames on the graphics chip with timer queries (read
// back a couple of frames later, so nothing waits) and steps its resolution: down when a frame
// takes more than about 70% of its time at the frame rate limit, which leaves room for the
// other view, the sidebar and Live; back up, toward the window's full size, when it takes
// under 40%. Drawing time grows with the number of pixels, which is the square of the scale.
void VisualizerComponent::beginGpuTiming()
{
    if (! gpuTimingWorks)
        return;

    if (gpuQueries[0] == 0)
    {
        glGenQueries ((GLsizei) gpuQueries.size(), gpuQueries.data());
        if (gpuQueries[0] == 0)
        {
            gpuTimingWorks = false;   // no timer queries here: Auto stays where it is
            return;
        }
    }

    glBeginQuery (GL_TIME_ELAPSED, gpuQueries[(size_t) gpuQueryIndex]);
    gpuQueryActive = true;
}

void VisualizerComponent::endGpuTiming (double targetFps, double now)
{
    if (! gpuQueryActive)
        return;

    glEndQuery (GL_TIME_ELAPSED);
    gpuQueryActive = false;
    gpuQueryPending[(size_t) gpuQueryIndex] = true;
    gpuQueryIndex = (gpuQueryIndex + 1) % (int) gpuQueries.size();

    // The oldest query has had a couple of frames to finish.
    const auto query = gpuQueries[(size_t) gpuQueryIndex];
    if (gpuQueryPending[(size_t) gpuQueryIndex])
    {
        GLint available = 0;
        glGetQueryObjectiv (query, GL_QUERY_RESULT_AVAILABLE, &available);
        if (available != 0)
        {
            GLuint64 nanoseconds = 0;
            glGetQueryObjectui64v (query, GL_QUERY_RESULT, &nanoseconds);
            const auto ms = (float) ((double) nanoseconds * 1.0e-6);
            gpuMs = gpuMs <= 0.0f ? ms : gpuMs + (ms - gpuMs) * 0.15f;
            gpuQueryPending[(size_t) gpuQueryIndex] = false;
        }
    }

    if (gpuMs <= 0.0f || now - lastAutoAdjust < 700.0)
        return;

    lastAutoAdjust = now;
    const auto budget = (float) (1000.0 / targetFps);
    const auto load = gpuMs / budget;
    auto next = autoScale;

    // A simulation costs the same at any resolution, so on those scenes its detail goes down
    // too: first of all for Cell Culture, whose picture is cheap next to its cells, and in step
    // with the resolution for Particle Fluid. It comes back after the resolution has.
    if (showsCells || showsParticles)
    {
        constexpr auto leastDetail = 0.25f;
        const auto wanted = load > 0.7f && autoDetail > leastDetail && (showsCells || autoDetail >= autoScale)
                                ? juce::jmax (leastDetail, autoDetail * juce::jlimit (0.5f, 0.9f, 0.6f / load))
                          : load < 0.4f && autoDetail < 1.0f && autoScale >= 0.99f
                                ? juce::jmin (1.0f, autoDetail * 1.15f)
                                : autoDetail;
        if (std::abs (wanted - autoDetail) > 0.001f)
        {
            autoDetail = wanted;
            gpuMs = 0.0f;   // measure afresh
            gpuQueryPending = {};
            return;
        }
    }

    if (load > 0.7f)
        next = autoScale * juce::jlimit (0.75f, 0.95f, std::sqrt (0.6f / load));
    else if (load < 0.4f)
        next = autoScale * juce::jlimit (1.0f, 1.12f, std::sqrt (0.55f / load));

    next = juce::jlimit (0.35f, 1.0f, std::round (next * 20.0f) / 20.0f);   // in 5% steps
    if (std::abs (next - autoScale) > 0.001f)
    {
        autoScale = next;
        gpuMs = 0.0f;   // measure afresh at the new size
        gpuQueryPending = {};
    }
}
