#pragma once

#include <juce_opengl/juce_opengl.h>

// The Particle Fluid scene: a particle simulation that runs entirely on the graphics chip.
//
// Each particle's position and velocity live in a float texture, one particle per texel,
// and a shader moves them all every frame. To find out where the others are without
// comparing every pair, the particles are first counted into a coarse grid (a "field"),
// which is blurred and turned into mipmaps. From that field each particle feels:
//
//   gravity     a pull toward where particles are gathered further away (or a push, when
//               negative): how attracted they are to each other
//   pressure    a push away from crowded spots close by, so they swirl instead of collapsing
//   viscosity   a drift toward the average velocity around it, which makes them move
//               together like a liquid
//   flow        a swirling current (a curl-noise field) that keeps things moving
//   push        the music: the bass breathes the swarm outward, hits kick it, highs jitter it
//
// The particles are then drawn as soft glowing points, coloured by speed from the palette,
// into an image the scene shader shows.
//
// OpenGL thread only.
class ParticleSystem
{
public:
    ParticleSystem() = default;

    struct Settings
    {
        int textureSize = 256;          // particles = size * size
        float gravity = 0.4f;           // -1 repel .. 1 attract
        float flow = 0.4f, viscosity = 0.45f, size = 0.35f, push = 0.5f;
        float speed = 1.0f, complexity = 0.5f;
        float low = 0.0f, mid = 0.0f, high = 0.0f, onset = 0.0f;
        float hueOffset = 0.0f;
        const float* paletteStops = nullptr;   // 6 RGB colours
        float detail = 1.0f;            // Auto resolution: the share of the particles drawn (all still move)
    };

    // Advances the simulation by dt and draws it at width x height. Returns the image
    // texture, or 0 if the shaders couldn't be built.
    juce::uint32 render (juce::OpenGLContext&, const Settings&, int width, int height, float dt);

    void release();

    // Why the shaders didn't build, if they didn't.
    const juce::String& getError() const noexcept { return error; }

private:
    struct Target { juce::uint32 framebuffer = 0, texture = 0; };

    bool build (juce::OpenGLContext&);
    void seed (int size);
    void ensureImage (int width, int height);
    enum class Filter { nearest, linear, mipmapped };
    static Target makeTarget (int width, int height, juce::uint32 internalFormat, Filter);
    static void deleteTarget (Target&);

    std::unique_ptr<juce::OpenGLShaderProgram> updateShader, splatShader, blurShader, drawShader;
    juce::uint32 quadVao = 0, quadVbo = 0, emptyVao = 0;
    bool buildFailed = false;
    juce::String error;

    std::array<Target, 2> state;   // ping-pong: positions (xy) and velocities (zw)
    int stateSize = 0, current = 0;
    Target field, fieldTemp, fieldBlur;
    Target image;
    int imageWidth = 0, imageHeight = 0;
    float time = 0.0f;

    static constexpr int fieldSize = 128;

    JUCE_DECLARE_NON_COPYABLE (ParticleSystem)
};
