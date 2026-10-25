#pragma once

#include <juce_core/juce_core.h>

// A triangle mesh ready to draw: centred on the origin and scaled to fit a unit sphere.
struct ModelMesh
{
    std::vector<float> vertices;          // interleaved: position xyz, normal xyz
    std::vector<juce::uint32> indices;    // three per triangle

    static constexpr int floatsPerVertex = 6;
    size_t getNumVertices() const noexcept  { return vertices.size() / floatsPerVertex; }
    size_t getNumTriangles() const noexcept { return indices.size() / 3; }
};

namespace ModelLoader
{
    // OBJ, STL, glTF and GLB everywhere; USD/USDZ on macOS too.
    const juce::StringArray& extensions();
    bool isModelFile (const juce::File&);

    // Any thread. Returns nullptr and sets `error` on failure. Models are shaded with
    // Lumen's palettes, so materials and textures in the file are ignored.
    std::shared_ptr<const ModelMesh> load (const juce::File&, juce::String& error);
}

// Platform loader for formats only the OS can read (ModelIO on macOS for USD/USDZ).
// Returns nullptr with an error elsewhere. Normals may be left as zero: load() fills them in.
std::shared_ptr<ModelMesh> loadModelNatively (const juce::File&, juce::String& error);
