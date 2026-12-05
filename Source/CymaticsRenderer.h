#pragma once

#include <juce_opengl/juce_opengl.h>
#include "Cymatics.h"

// Draws the Cymatics scene (see Cymatics.h for the physics) into an image the scene shader
// shows, in two passes:
//
//  1. Height  The surface's height over the dish, from the modes Cymatics chose, into a
//             square texture. Its cost doesn't depend on the screen's size, and step 2 can
//             read it as often as it likes.
//  2. Shade   For each pixel: a ray from the camera (straight down, or tilted) meets the
//             dish; the surface's slope there (from neighbouring heights) gives its normal;
//             the ray is mirrored off it and followed up to each light's plane, where the
//             light's shape (a 2D signed distance field) says how much light it finds. A
//             flat surface shows each light undistorted; waves bend the normals, so the
//             reflections ripple, split and kaleidoscope. Fresnel, a dark refracted dish
//             bottom, soap-film colours, Chladni-style nodal lines, the rim and grain finish it.
//
// OpenGL thread only. Each view has its own (the textures belong to its context); the
// physics they draw is shared.
class CymaticsRenderer
{
public:
    CymaticsRenderer() = default;

    struct Look
    {
        float waveHeight = 0.5f;     // 0..1
        float refraction = 0.3f, iridescence = 0.0f, nodal = 0.0f, tilt = 0.0f;   // tilt: 0..1 of 40 degrees
        float damping = 0.4f, reflectivity = 0.5f;
        float liquidHue = 0.6f, liquidTone = 0.15f;
        float grain = 0.15f;
        int lightBlend = 0;          // 0 add, 1 screen
        float time = 0.0f;
        juce::uint32 lightImage = 0; // the Custom Image light's picture (a texture), or 0
        float lightImageAspect = 1.0f;
        bool supersample = false;    // anti-aliasing: four rays a pixel
    };

    // Returns the image texture, or 0 if the shaders couldn't be built.
    juce::uint32 render (juce::OpenGLContext&, const Cymatics::Frame&, const Look&, int width, int height);

    void release();
    const juce::String& getError() const noexcept { return error; }

private:
    struct Target { juce::uint32 framebuffer = 0, texture = 0; };

    bool build (juce::OpenGLContext&);
    static Target makeTarget (int width, int height);
    static void deleteTarget (Target&);

    std::unique_ptr<juce::OpenGLShaderProgram> heightShader, shadeShader;
    juce::uint32 quadVao = 0, quadVbo = 0, besselTexture = 0;
    bool buildFailed = false;
    juce::String error;

    Target heightField, image;
    int imageWidth = 0, imageHeight = 0;

    static constexpr int heightSize = 768;
    static constexpr float heightExtent = 1.1f;   // the height texture spans ±1.1 dish radii

    JUCE_DECLARE_NON_COPYABLE (CymaticsRenderer)
};
