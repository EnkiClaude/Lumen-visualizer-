// USD / USDZ loading with Apple's ModelIO. Compiled with ARC (see CMakeLists.txt).

#import <ModelIO/ModelIO.h>

#include "ModelLoader.h"

#if ! __has_feature (objc_arc)
 #error "ModelLoader_mac.mm must be compiled with -fobjc-arc"
#endif

namespace
{
    // Our ModelIO vertex layout: float3 position, float3 normal, float2 uv (32 bytes).
    constexpr int sourceFloatsPerVertex = 8;

    // Copies an 8-bit RGB(A) ModelIO texture into a BGRA texture. Returns its index, or -1.
    int addTexture (MDLTexture* texture, ModelMesh& mesh)
    {
        if (texture == nil || texture.channelEncoding != MDLTextureChannelEncodingUInt8)
            return -1;

        const auto channels = (int) texture.channelCount;
        const auto width = (int) texture.dimensions.x;
        const auto height = (int) texture.dimensions.y;
        NSData* texels = [texture texelDataWithTopLeftOrigin];

        if (texels == nil || (channels != 3 && channels != 4) || width <= 0 || height <= 0
            || width > 8192 || height > 8192 || texels.length < (NSUInteger) (width * height * channels))
            return -1;

        const auto* source = static_cast<const juce::uint8*> (texels.bytes);
        const auto rowStride = texture.rowStride > 0 ? (size_t) texture.rowStride : (size_t) (width * channels);

        MediaFrame frame;
        frame.width = width;
        frame.height = height;
        frame.pixels.resize ((size_t) (width * height * 4));

        for (int y = 0; y < height; ++y)
        {
            const auto* in = source + (size_t) y * rowStride;
            auto* out = frame.pixels.data() + (size_t) (y * width * 4);

            for (int x = 0; x < width; ++x, in += channels, out += 4)
            {
                out[0] = in[2];   // RGBA -> BGRA
                out[1] = in[1];
                out[2] = in[0];
                out[3] = channels == 4 ? in[3] : 255;
            }
        }

        mesh.textures.push_back (std::move (frame));
        return (int) mesh.textures.size() - 1;
    }

    // A submesh's base colour: a constant colour and/or a texture.
    void readMaterial (MDLMaterial* material, ModelMesh::Part& part, ModelMesh& mesh)
    {
        MDLMaterialProperty* base = [material propertyWithSemantic: MDLMaterialSemanticBaseColor];
        if (base == nil)
            return;

        switch (base.type)
        {
            case MDLMaterialPropertyTypeFloat3:
                part.colour = { base.float3Value.x, base.float3Value.y, base.float3Value.z, 1.0f };
                break;

            case MDLMaterialPropertyTypeFloat4:
                part.colour = { base.float4Value.x, base.float4Value.y, base.float4Value.z, base.float4Value.w };
                break;

            case MDLMaterialPropertyTypeTexture:
                part.texture = addTexture (base.textureSamplerValue.texture, mesh);
                break;

            default:
                break;
        }

        mesh.hasOwnColours = mesh.hasOwnColours || part.texture >= 0
                          || part.colour != std::array<float, 4> { 1.0f, 1.0f, 1.0f, 1.0f };
    }

    void addMesh (MDLMesh* source, matrix_float4x4 transform, ModelMesh& mesh)
    {
        if (source.vertexBuffers.count == 0)
            return;

        id<MDLMeshBuffer> vertexBuffer = source.vertexBuffers[0];
        MDLMeshBufferMap* vertexMap = [vertexBuffer map];
        const auto* vertexData = static_cast<const float*> (vertexMap.bytes);
        const auto base = (juce::uint32) mesh.getNumVertices();

        for (NSUInteger v = 0; v < source.vertexCount; ++v)
        {
            const auto* in = vertexData + v * sourceFloatsPerVertex;
            const auto p = simd_mul (transform, simd_make_float4 (in[0], in[1], in[2], 1.0f));
            const auto n = simd_mul (transform, simd_make_float4 (in[3], in[4], in[5], 0.0f));
            const auto length = simd_length (n.xyz);
            const auto unit = length > 1.0e-12f ? n.xyz / length : simd_make_float3 (0.0f, 0.0f, 0.0f);

            // ModelIO's v runs upwards; textures are stored top row first.
            mesh.vertices.insert (mesh.vertices.end(), { p.x, p.y, p.z, unit.x, unit.y, unit.z,
                                                         in[6], 1.0f - in[7], 1.0f, 1.0f, 1.0f, 1.0f });
        }

        for (MDLSubmesh* submesh in source.submeshes)
        {
            if (submesh.geometryType != MDLGeometryTypeTriangles)
                continue;

            ModelMesh::Part part;
            part.firstIndex = (juce::uint32) mesh.indices.size();
            if (submesh.material != nil)
                readMaterial (submesh.material, part, mesh);

            MDLMeshBufferMap* indexMap = [submesh.indexBuffer map];
            const auto* bytes = static_cast<const juce::uint8*> (indexMap.bytes);

            for (NSUInteger i = 0; i < submesh.indexCount; ++i)
            {
                juce::uint32 index = 0;
                switch (submesh.indexType)
                {
                    case MDLIndexBitDepthUInt8:  index = bytes[i]; break;
                    case MDLIndexBitDepthUInt16: index = reinterpret_cast<const juce::uint16*> (bytes)[i]; break;
                    case MDLIndexBitDepthUInt32: index = reinterpret_cast<const juce::uint32*> (bytes)[i]; break;
                    case MDLIndexBitDepthInvalid:
                    default: break;
                }
                mesh.indices.push_back (base + index);
            }

            part.indexCount = (juce::uint32) mesh.indices.size() - part.firstIndex;
            if (part.indexCount > 0)
                mesh.parts.push_back (part);
        }
    }

    void visit (MDLObject* object, ModelMesh& mesh)
    {
        if ([object isKindOfClass: [MDLMesh class]])
            addMesh ((MDLMesh*) object, [MDLTransform globalTransformWithObject: object atTime: 0], mesh);

        for (MDLObject* child in object.children.objects)
            visit (child, mesh);
    }
}

std::shared_ptr<ModelMesh> loadModelNatively (const juce::File& file, juce::String& error)
{
    @autoreleasepool
    {
        NSString* path = [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()];
        NSURL* url = path != nil ? [NSURL fileURLWithPath: path] : nil;
        NSString* extension = url.pathExtension;

        if (url == nil || extension == nil || ! [MDLAsset canImportFileExtension: extension])
        {
            error = "This macOS version can't open ." + file.getFileExtension().trimCharactersAtStart (".") + " files";
            return nullptr;
        }

        MDLVertexDescriptor* layout = [[MDLVertexDescriptor alloc] init];
        layout.attributes[0] = [[MDLVertexAttribute alloc] initWithName: MDLVertexAttributePosition
                                                                  format: MDLVertexFormatFloat3
                                                                  offset: 0
                                                             bufferIndex: 0];
        layout.attributes[1] = [[MDLVertexAttribute alloc] initWithName: MDLVertexAttributeNormal
                                                                  format: MDLVertexFormatFloat3
                                                                  offset: 12
                                                             bufferIndex: 0];
        layout.attributes[2] = [[MDLVertexAttribute alloc] initWithName: MDLVertexAttributeTextureCoordinate
                                                                  format: MDLVertexFormatFloat2
                                                                  offset: 24
                                                             bufferIndex: 0];
        layout.layouts[0] = [[MDLVertexBufferLayout alloc] initWithStride: sourceFloatsPerVertex * sizeof (float)];

        MDLAsset* asset = [[MDLAsset alloc] initWithURL: url vertexDescriptor: layout bufferAllocator: nil];
        [asset loadTextures];   // textures inside a .usdz are only read when asked for

        auto mesh = std::make_shared<ModelMesh>();

        for (NSUInteger i = 0; i < asset.count; ++i)
            visit ([asset objectAtIndex: i], *mesh);

        if (mesh->indices.empty())
        {
            error = "No triangle meshes found in this file";
            return nullptr;
        }

        return mesh;
    }
}
