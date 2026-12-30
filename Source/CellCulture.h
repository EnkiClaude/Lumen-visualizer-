#pragma once

#include <juce_opengl/juce_opengl.h>

// The Cell Culture scene: a living culture seen down a microscope, simulated on the graphics
// chip as a reaction-diffusion system (Gray-Scott).
//
// Two chemicals spread over a dish. U is food, fed in everywhere at the feed rate F. V is
// life: where V meets U it turns U into more V (U + 2V -> 3V), and it dies away at rate
// F + k. Both diffuse, U twice as fast as V:
//
//     dU/dt = Du·∇²U - U·V² + F·(1 - U)
//     dV/dt = Dv·∇²V + U·V² - (F + k)·V
//
// Depending on F and k, blobs of V behave strikingly like cells: they grow until they run
// short of food, then split in two (mitosis); they crowd and push each other apart; they
// branch like coral, crawl like worms, or pulse in waves. The Behaviour menu picks an (F, k)
// from each of those regions; Nutrients nudges F within it.
//
// The music joins in: each hit drops new cells into the dish, the bass feeds them, and the
// level speeds growth. A slow swirling current (Drift) carries everything along, like
// cytoplasm streaming. Spores land now and then on their own, so the culture never dies out
// for good.
//
// The state lives in a 512 x 512 float texture that wraps at its edges (a torus), so it can
// be tiled seamlessly at any cell size. It's drawn in one of several microscope styles.
//
// OpenGL thread only. Each view has its own culture; while the stage window is open, only its
// one runs, and the preview shows the stage's picture (see StageMirror).
class CellCulture
{
public:
    CellCulture() = default;

    struct Settings
    {
        int behaviour = 0;          // Params::cellBehaviourNames
        int stain = 0;              // Params::cellStainNames
        float growth = 0.5f, nutrients = 0.5f, cellSize = 0.5f, drift = 0.3f, audio = 0.5f, glow = 0.5f;
        float low = 0.0f, high = 0.0f, level = 0.0f;
        bool newHit = false;        // a hit since the last frame
        int resetCount = 0;         // a change starts a fresh culture
        float hueOffset = 0.0f;
        const float* paletteStops = nullptr;   // 6 RGB colours
        float detail = 1.0f;        // Auto resolution: below 1, fewer steps (the culture grows more slowly)
    };

    // Advances the culture by dt and draws one tile of it, for a view width x height. Returns
    // the image texture (it wraps), or 0 if the shaders couldn't be built.
    juce::uint32 render (juce::OpenGLContext&, const Settings&, int width, int height, float dt);

    // How many tiles fit the screen's height.
    static float getScale (const Settings& s) { return std::pow (0.12f, s.cellSize) * 1.2f; }

    void release();
    const juce::String& getError() const noexcept { return error; }

    static constexpr int gridSize = 512;

private:
    struct Target { juce::uint32 framebuffer = 0, texture = 0; };

    bool build (juce::OpenGLContext&);
    void seed();
    static Target makeTarget (int width, int height, bool precise);   // both wrap
    static void deleteTarget (Target&);

    std::unique_ptr<juce::OpenGLShaderProgram> updateShader, drawShader;
    juce::uint32 quadVao = 0, quadVbo = 0;
    bool buildFailed = false;
    juce::String error;

    std::array<Target, 2> state;   // ping-pong: U in red, V in green
    int current = 0;
    Target image;
    int imageSize = 0;

    float time = 0.0f, stepDebt = 0.0f, untilSpore = 1.0f;
    int lastResetCount = -1;
    juce::Random random;

    JUCE_DECLARE_NON_COPYABLE (CellCulture)
};
