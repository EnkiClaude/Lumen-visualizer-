#pragma once

#include "MediaFrame.h"

// A triangle mesh ready to draw: centred on the origin and scaled to fit a unit sphere.
struct ModelMesh
{
    // Interleaved per vertex: position xyz, normal xyz, texture uv, colour rgba.
    std::vector<float> vertices;
    std::vector<juce::uint32> indices;    // three per triangle

    // Sections drawn with their own base colour and (optional) texture, from the file's materials.
    struct Part
    {
        juce::uint32 firstIndex = 0, indexCount = 0;
        int texture = -1;                         // index into textures, or -1
        std::array<float, 4> colour { 1.0f, 1.0f, 1.0f, 1.0f };
    };

    std::vector<Part> parts;                      // empty means one plain white part
    std::vector<MediaFrame> textures;             // BGRA, top row first
    bool hasOwnColours = false;                   // textures, material or vertex colours

    static constexpr int floatsPerVertex = 12;
    static constexpr int normalOffset = 3, uvOffset = 6, colourOffset = 8;
    static constexpr int maxTextureSize = 2048;

    size_t getNumVertices() const noexcept  { return vertices.size() / floatsPerVertex; }
    size_t getNumTriangles() const noexcept { return indices.size() / 3; }
};

namespace ModelLoader
{
    // OBJ, STL, glTF and GLB everywhere; USD/USDZ on macOS too.
    const juce::StringArray& extensions();
    bool isModelFile (const juce::File&);

    // Any thread. Returns nullptr and sets `error` on failure. Material colours and
    // base-colour textures are read where the format has them (used by the Original style).
    std::shared_ptr<const ModelMesh> load (const juce::File&, juce::String& error);
}

// Platform loader for formats only the OS can read (ModelIO on macOS for USD/USDZ).
// Returns nullptr with an error elsewhere. Normals may be left as zero: load() fills them in.
std::shared_ptr<ModelMesh> loadModelNatively (const juce::File&, juce::String& error);
