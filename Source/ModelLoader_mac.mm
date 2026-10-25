// USD / USDZ loading with Apple's ModelIO. Compiled with ARC (see CMakeLists.txt).

#import <ModelIO/ModelIO.h>

#include "ModelLoader.h"

#if ! __has_feature (objc_arc)
 #error "ModelLoader_mac.mm must be compiled with -fobjc-arc"
#endif

namespace
{
    void addMesh (MDLMesh* source, matrix_float4x4 transform, ModelMesh& mesh)
    {
        if (source.vertexBuffers.count == 0)
            return;

        // The asset was loaded with our vertex layout: float3 position, float3 normal, 24-byte stride.
        id<MDLMeshBuffer> vertexBuffer = source.vertexBuffers[0];
        MDLMeshBufferMap* vertexMap = [vertexBuffer map];
        const auto* vertexData = static_cast<const float*> (vertexMap.bytes);
        const auto base = (juce::uint32) mesh.getNumVertices();

        for (NSUInteger v = 0; v < source.vertexCount; ++v)
        {
            const auto* in = vertexData + v * 6;
            const auto p = simd_mul (transform, simd_make_float4 (in[0], in[1], in[2], 1.0f));
            const auto n = simd_mul (transform, simd_make_float4 (in[3], in[4], in[5], 0.0f));
            const auto length = simd_length (n.xyz);
            const auto unit = length > 1.0e-12f ? n.xyz / length : simd_make_float3 (0.0f, 0.0f, 0.0f);
            mesh.vertices.insert (mesh.vertices.end(), { p.x, p.y, p.z, unit.x, unit.y, unit.z });
        }

        for (MDLSubmesh* submesh in source.submeshes)
        {
            if (submesh.geometryType != MDLGeometryTypeTriangles)
                continue;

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
        layout.layouts[0] = [[MDLVertexBufferLayout alloc] initWithStride: 24];

        MDLAsset* asset = [[MDLAsset alloc] initWithURL: url vertexDescriptor: layout bufferAllocator: nil];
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
