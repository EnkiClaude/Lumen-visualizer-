#include "ModelLoader.h"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

#define CGLTF_IMPLEMENTATION
#include "ThirdParty/cgltf.h"

namespace
{
    constexpr size_t maxTriangles = 4'000'000;

    struct Vec3 { float x = 0, y = 0, z = 0; };

    Vec3 operator- (Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    Vec3 cross (Vec3 a, Vec3 b)     { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

    Vec3 normalised (Vec3 v)
    {
        const auto length = std::sqrt (v.x * v.x + v.y * v.y + v.z * v.z);
        return length > 1.0e-12f ? Vec3 { v.x / length, v.y / length, v.z / length } : Vec3 {};
    }

    void addVertex (ModelMesh& mesh, Vec3 p, Vec3 n)
    {
        mesh.vertices.insert (mesh.vertices.end(), { p.x, p.y, p.z, n.x, n.y, n.z });
    }

    Vec3 positionOf (const ModelMesh& mesh, juce::uint32 index)
    {
        const auto* v = mesh.vertices.data() + (size_t) index * ModelMesh::floatsPerVertex;
        return { v[0], v[1], v[2] };
    }

    // Vertices that came without normals (left at zero) get smooth normals from their faces.
    void fillMissingNormals (ModelMesh& mesh)
    {
        const auto numVertices = mesh.getNumVertices();
        std::vector<bool> missing (numVertices);
        bool anyMissing = false;

        for (size_t i = 0; i < numVertices; ++i)
        {
            const auto* n = mesh.vertices.data() + i * ModelMesh::floatsPerVertex + 3;
            missing[i] = n[0] == 0.0f && n[1] == 0.0f && n[2] == 0.0f;
            anyMissing = anyMissing || missing[i];
        }

        if (! anyMissing)
            return;

        for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3)
        {
            const auto a = mesh.indices[t], b = mesh.indices[t + 1], c = mesh.indices[t + 2];
            const auto faceNormal = cross (positionOf (mesh, b) - positionOf (mesh, a), positionOf (mesh, c) - positionOf (mesh, a));

            for (auto index : { a, b, c })
            {
                if (! missing[index])
                    continue;

                auto* n = mesh.vertices.data() + (size_t) index * ModelMesh::floatsPerVertex + 3;
                n[0] += faceNormal.x;   // area-weighted, since the cross product's length is the area
                n[1] += faceNormal.y;
                n[2] += faceNormal.z;
            }
        }

        for (size_t i = 0; i < numVertices; ++i)
        {
            auto* n = mesh.vertices.data() + i * ModelMesh::floatsPerVertex + 3;
            const auto unit = normalised ({ n[0], n[1], n[2] });
            n[0] = unit.x; n[1] = unit.y; n[2] = unit.z;
        }
    }

    // Centre the model and scale it so it fits a sphere of radius 1.
    void normaliseSize (ModelMesh& mesh)
    {
        Vec3 low { 1e30f, 1e30f, 1e30f }, high { -1e30f, -1e30f, -1e30f };

        for (size_t i = 0; i < mesh.getNumVertices(); ++i)
        {
            const auto* p = mesh.vertices.data() + i * ModelMesh::floatsPerVertex;
            low  = { std::min (low.x, p[0]),  std::min (low.y, p[1]),  std::min (low.z, p[2]) };
            high = { std::max (high.x, p[0]), std::max (high.y, p[1]), std::max (high.z, p[2]) };
        }

        const Vec3 centre { (low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f, (low.z + high.z) * 0.5f };
        float radius = 0.0f;

        for (size_t i = 0; i < mesh.getNumVertices(); ++i)
        {
            const auto* p = mesh.vertices.data() + i * ModelMesh::floatsPerVertex;
            const auto d = Vec3 { p[0], p[1], p[2] } - centre;
            radius = std::max (radius, d.x * d.x + d.y * d.y + d.z * d.z);
        }

        const auto scale = radius > 0.0f ? 1.0f / std::sqrt (radius) : 1.0f;

        for (size_t i = 0; i < mesh.getNumVertices(); ++i)
        {
            auto* p = mesh.vertices.data() + i * ModelMesh::floatsPerVertex;
            p[0] = (p[0] - centre.x) * scale;
            p[1] = (p[1] - centre.y) * scale;
            p[2] = (p[2] - centre.z) * scale;
        }
    }

    //==============================================================================
    // Small, fast text helpers for OBJ/STL (models can be tens of megabytes).
    struct TextReader
    {
        const char* pos;
        const char* end;

        bool atEnd() const { return pos >= end; }
        void skipSpaces()  { while (pos < end && (*pos == ' ' || *pos == '\t' || *pos == '\r')) ++pos; }
        void nextLine()    { while (pos < end && *pos != '\n') ++pos; if (pos < end) ++pos; }

        bool startsWord (const char* word)
        {
            const auto length = std::strlen (word);
            if ((size_t) (end - pos) < length || std::strncmp (pos, word, length) != 0)
                return false;
            if (pos + length < end && ! std::isspace ((unsigned char) pos[length]))
                return false;
            pos += length;
            return true;
        }

        float readFloat()
        {
            skipSpaces();
            char* after = nullptr;
            const auto value = std::strtof (pos, &after);
            if (after == pos) return 0.0f;
            pos = after;
            return value;
        }

        // Reads one "v/vt/vn" face corner. Returns false at end of line.
        bool readCorner (long& vertex, long& normal)
        {
            skipSpaces();
            if (pos >= end || *pos == '\n' || *pos == '#')
                return false;

            char* after = nullptr;
            vertex = std::strtol (pos, &after, 10);
            if (after == pos) { while (pos < end && ! std::isspace ((unsigned char) *pos)) ++pos; return readCorner (vertex, normal); }
            pos = after;
            normal = 0;

            if (pos < end && *pos == '/')
            {
                ++pos;
                if (pos < end && *pos != '/')   // texture index: unused
                {
                    std::strtol (pos, &after, 10);
                    pos = after;
                }
                if (pos < end && *pos == '/') { ++pos; normal = std::strtol (pos, &after, 10); pos = after; }
            }

            while (pos < end && ! std::isspace ((unsigned char) *pos)) ++pos;
            return true;
        }
    };

    std::shared_ptr<ModelMesh> loadObj (const juce::MemoryBlock& data, juce::String& error)
    {
        TextReader reader { static_cast<const char*> (data.getData()), static_cast<const char*> (data.getData()) + data.getSize() };
        std::vector<Vec3> positions, normals;
        std::unordered_map<juce::uint64, juce::uint32> corners;   // (position, normal) -> vertex
        auto mesh = std::make_shared<ModelMesh>();
        std::vector<juce::uint32> face;

        auto resolve = [] (long index, size_t count) -> long { return index < 0 ? (long) count + index : index - 1; };

        while (! reader.atEnd())
        {
            reader.skipSpaces();

            if (reader.startsWord ("v"))
            {
                const auto x = reader.readFloat(), y = reader.readFloat(), z = reader.readFloat();
                positions.push_back ({ x, y, z });
            }
            else if (reader.startsWord ("vn"))
            {
                const auto x = reader.readFloat(), y = reader.readFloat(), z = reader.readFloat();
                normals.push_back (normalised ({ x, y, z }));
            }
            else if (reader.startsWord ("f"))
            {
                face.clear();
                long v = 0, n = 0;

                while (reader.readCorner (v, n))
                {
                    const auto p = resolve (v, positions.size());
                    const auto q = n != 0 ? resolve (n, normals.size()) : -1;
                    if (p < 0 || p >= (long) positions.size())
                        continue;

                    const auto key = ((juce::uint64) (juce::uint32) p << 32) | (juce::uint32) (q + 1);
                    auto [it, inserted] = corners.try_emplace (key, (juce::uint32) mesh->getNumVertices());
                    if (inserted)
                        addVertex (*mesh, positions[(size_t) p], q >= 0 && q < (long) normals.size() ? normals[(size_t) q] : Vec3 {});
                    face.push_back (it->second);
                }

                for (size_t k = 1; k + 1 < face.size(); ++k)   // polygons become triangle fans
                    mesh->indices.insert (mesh->indices.end(), { face[0], face[k], face[k + 1] });

                if (mesh->getNumTriangles() > maxTriangles)
                {
                    error = "This model is too detailed (over 4 million triangles)";
                    return nullptr;
                }
            }

            reader.nextLine();
        }

        if (mesh->indices.empty())
            error = "No faces found in this OBJ file";

        return mesh->indices.empty() ? nullptr : mesh;
    }

    std::shared_ptr<ModelMesh> loadStl (const juce::MemoryBlock& data, juce::String& error)
    {
        auto mesh = std::make_shared<ModelMesh>();
        const auto* bytes = static_cast<const char*> (data.getData());
        const auto size = data.getSize();

        // Flat shading: each triangle gets its own three vertices and its face normal.
        auto addTriangle = [&mesh] (Vec3 a, Vec3 b, Vec3 c)
        {
            const auto n = normalised (cross (b - a, c - a));
            const auto first = (juce::uint32) mesh->getNumVertices();
            addVertex (*mesh, a, n);
            addVertex (*mesh, b, n);
            addVertex (*mesh, c, n);
            mesh->indices.insert (mesh->indices.end(), { first, first + 1, first + 2 });
        };

        // Binary STL: 80-byte header, triangle count, then 50 bytes per triangle. (ASCII files
        // start with "solid", but so do some binary ones, so check the size instead.)
        const auto count = size >= 84 ? juce::ByteOrder::littleEndianInt (bytes + 80) : 0u;

        if (size >= 84 && 84 + (size_t) count * 50 == size)
        {
            if (count > maxTriangles)
            {
                error = "This model is too detailed (over 4 million triangles)";
                return nullptr;
            }

            mesh->vertices.reserve ((size_t) count * 3 * ModelMesh::floatsPerVertex);
            for (juce::uint32 t = 0; t < count; ++t)
            {
                const auto* tri = bytes + 84 + (size_t) t * 50 + 12;   // skip the stored normal
                Vec3 v[3];
                for (int k = 0; k < 3; ++k)
                    std::memcpy (&v[k], tri + k * 12, 12);
                addTriangle (v[0], v[1], v[2]);
            }
        }
        else
        {
            juce::MemoryBlock text (data);
            text.append ("\n", 2);   // terminator, so number parsing stops in bounds
            bytes = static_cast<const char*> (text.getData());
            TextReader reader { bytes, bytes + text.getSize() };
            std::vector<Vec3> corners;

            while (! reader.atEnd())
            {
                reader.skipSpaces();

                if (reader.startsWord ("vertex"))
                {
                    const auto x = reader.readFloat(), y = reader.readFloat(), z = reader.readFloat();
                    corners.push_back ({ x, y, z });

                    if (corners.size() == 3)
                    {
                        addTriangle (corners[0], corners[1], corners[2]);
                        corners.clear();
                    }
                }
                else if (reader.startsWord ("endloop"))
                {
                    corners.clear();
                }

                reader.nextLine();
            }
        }

        if (mesh->indices.empty())
            error = "No triangles found in this STL file";

        return mesh->indices.empty() ? nullptr : mesh;
    }

    std::shared_ptr<ModelMesh> loadGltf (const juce::File& file, juce::String& error)
    {
        const auto path = file.getFullPathName().toStdString();
        cgltf_options options {};
        cgltf_data* data = nullptr;

        if (cgltf_parse_file (&options, path.c_str(), &data) != cgltf_result_success)
        {
            error = "Couldn't read this glTF file";
            return nullptr;
        }

        std::unique_ptr<cgltf_data, decltype (&cgltf_free)> owner (data, &cgltf_free);

        if (cgltf_load_buffers (&options, data, path.c_str()) != cgltf_result_success)
        {
            error = "This glTF file's data (.bin) couldn't be found";
            return nullptr;
        }

        auto mesh = std::make_shared<ModelMesh>();

        auto addPrimitive = [&] (const cgltf_primitive& primitive, const float* world)
        {
            if (primitive.type != cgltf_primitive_type_triangles)
                return true;

            if (primitive.has_draco_mesh_compression)
            {
                error = "Draco-compressed glTF isn't supported; export without compression";
                return false;
            }

            const cgltf_accessor* positions = nullptr;
            const cgltf_accessor* normals = nullptr;

            for (cgltf_size a = 0; a < primitive.attributes_count; ++a)
            {
                if (primitive.attributes[a].type == cgltf_attribute_type_position) positions = primitive.attributes[a].data;
                if (primitive.attributes[a].type == cgltf_attribute_type_normal)   normals   = primitive.attributes[a].data;
            }

            if (positions == nullptr)
                return true;

            const auto base = (juce::uint32) mesh->getNumVertices();

            for (cgltf_size v = 0; v < positions->count; ++v)
            {
                float p[3] {}, n[3] {};
                cgltf_accessor_read_float (positions, v, p, 3);
                if (normals != nullptr)
                    cgltf_accessor_read_float (normals, v, n, 3);

                // Node transforms are column-major 4x4.
                const Vec3 wp { world[0] * p[0] + world[4] * p[1] + world[8]  * p[2] + world[12],
                                world[1] * p[0] + world[5] * p[1] + world[9]  * p[2] + world[13],
                                world[2] * p[0] + world[6] * p[1] + world[10] * p[2] + world[14] };
                const Vec3 wn = normalised ({ world[0] * n[0] + world[4] * n[1] + world[8]  * n[2],
                                              world[1] * n[0] + world[5] * n[1] + world[9]  * n[2],
                                              world[2] * n[0] + world[6] * n[1] + world[10] * n[2] });
                addVertex (*mesh, wp, wn);
            }

            if (primitive.indices != nullptr)
                for (cgltf_size i = 0; i < primitive.indices->count; ++i)
                    mesh->indices.push_back (base + (juce::uint32) cgltf_accessor_read_index (primitive.indices, i));
            else
                for (cgltf_size i = 0; i < positions->count; ++i)
                    mesh->indices.push_back (base + (juce::uint32) i);

            if (mesh->getNumTriangles() > maxTriangles)
            {
                error = "This model is too detailed (over 4 million triangles)";
                return false;
            }

            return true;
        };

        bool anyNodeMesh = false;

        for (cgltf_size i = 0; i < data->nodes_count; ++i)
        {
            const auto& node = data->nodes[i];
            if (node.mesh == nullptr)
                continue;

            anyNodeMesh = true;
            float world[16];
            cgltf_node_transform_world (&node, world);

            for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p)
                if (! addPrimitive (node.mesh->primitives[p], world))
                    return nullptr;
        }

        if (! anyNodeMesh)   // meshes with no scene graph
        {
            const float identity[16] { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1 };
            for (cgltf_size m = 0; m < data->meshes_count; ++m)
                for (cgltf_size p = 0; p < data->meshes[m].primitives_count; ++p)
                    if (! addPrimitive (data->meshes[m].primitives[p], identity))
                        return nullptr;
        }

        if (mesh->indices.empty())
            error = "No triangle meshes found in this glTF file";

        return mesh->indices.empty() ? nullptr : mesh;
    }
}

//==============================================================================
const juce::StringArray& ModelLoader::extensions()
{
   #if JUCE_MAC
    static const juce::StringArray list { "obj", "stl", "gltf", "glb", "usdz", "usd", "usda", "usdc" };
   #else
    static const juce::StringArray list { "obj", "stl", "gltf", "glb" };
   #endif
    return list;
}

bool ModelLoader::isModelFile (const juce::File& file)
{
    return extensions().contains (file.getFileExtension().trimCharactersAtStart (".").toLowerCase());
}

std::shared_ptr<const ModelMesh> ModelLoader::load (const juce::File& file, juce::String& error)
{
    const auto extension = file.getFileExtension().trimCharactersAtStart (".").toLowerCase();
    std::shared_ptr<ModelMesh> mesh;

    if (extension == "gltf" || extension == "glb")
    {
        mesh = loadGltf (file, error);
    }
    else if (extension == "obj" || extension == "stl")
    {
        juce::MemoryBlock data;
        if (! file.loadFileAsData (data))
        {
            error = "Couldn't read the file";
        }
        else if (extension == "obj")
        {
            data.append ("\n", 2);   // newline plus terminator, so number parsing stops in bounds
            mesh = loadObj (data, error);
        }
        else
        {
            mesh = loadStl (data, error);   // checks the binary size before appending
        }
    }
    else
    {
        mesh = loadModelNatively (file, error);
    }

    if (mesh == nullptr)
    {
        if (error.isEmpty())
            error = "Couldn't read this model";
        return nullptr;
    }

    fillMissingNormals (*mesh);
    normaliseSize (*mesh);
    return mesh;
}
