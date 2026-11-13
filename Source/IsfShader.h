#pragma once

#include <juce_core/juce_core.h>
#include <map>

// Reads shaders in the Interactive Shader Format (ISF, isf.video): GLSL with a JSON header
// that describes its inputs and passes. It's the common format for VJ effects (VDMX,
// MadMapper, Magic, the ISF library), so shaders from those collections load as they are.
//
// parse() turns one into legacy GLSL that Lumen's renderer compiles (JUCE translates it for
// 3.2 core contexts): uniforms for its inputs and ISF's built-ins, the IMG_ functions written
// out as texture lookups, and a vertex shader. It doesn't use OpenGL itself, so it's tested
// on its own.
//
// Lumen adds a few uniforms any shader can use (they're declared for every shader):
//   LUMEN_LOW, LUMEN_MID, LUMEN_HIGH, LUMEN_LEVEL, LUMEN_ONSET  audio cues, 0..1
//   LUMEN_BEAT                                                  the beat ramp, 0..1 each beat
//   LUMEN_QUALITY                                               0 Low, 1 Medium, 2 High, 3 Ultra
//   lumen_palette (float t)                                     the current palette's colour at t
struct IsfShader
{
    enum class Type { event, boolean, longInt, floatValue, point2D, colour, image, audio, audioFFT };

    struct Input
    {
        juce::String name, label;
        Type type = Type::floatValue;
        std::array<float, 4> defaults {}, minimum {}, maximum { 1.0f, 1.0f, 1.0f, 1.0f };
        juce::Array<int> values;    // long: the values of its choices
        juce::StringArray labels;   // long: their names
    };

    struct Pass
    {
        juce::String target;        // empty: the shader's output
        bool persistent = false;    // keeps its picture from frame to frame (feedback)
        bool floatBuffer = false;   // more precision than 8 bits
        juce::String width, height; // expressions; empty: the output's size
    };

    juce::String description, credit;
    juce::StringArray categories;
    std::vector<Input> inputs;
    std::vector<Pass> passes;       // at least one; the last draws the result
    bool isFilter = false;          // it has an inputImage: it works on the picture (otherwise it makes its own)
    juce::String fragment, vertex;  // ready to compile
    juce::String error;             // set if it couldn't be read

    static IsfShader parse (const juce::String& fragmentSource, const juce::String& vertexSource = {});

    // A pass's WIDTH or HEIGHT expression: numbers, $WIDTH, $HEIGHT, $ and an input's name,
    // + - * / and brackets, and floor, ceil, round, abs, sqrt, min, max and pow.
    static double evaluate (const juce::String& expression, double width, double height,
                            const std::map<juce::String, double>& inputValues = {});

    // The inputs Lumen's A to D sliders drive: the first float inputs, in order.
    std::vector<int> sliderInputs (int count = 4) const;

    // The IMG_ functions written out as texture lookups (exposed for tests).
    static juce::String expandImageFunctions (const juce::String& code);
};
