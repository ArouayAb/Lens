#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/Handles.hpp>
#include <lens/core/Geometry.hpp>
#include <lens/core/Shapes.hpp>

namespace Lens {

    // One drawable piece of an imported model.
    // How a texture is sampled: smoothed, repeated, blurred with distance. The defaults suit most textures.
    enum class TextureFilter { Nearest, Linear }; // Nearest keeps hard pixels (pixel art); Linear blends between them
    enum class TextureWrap { Repeat, Clamp, Mirror }; // what happens outside the 0..1 range of the picture

    struct TextureOptions {
        // Mipmaps are smaller copies of the texture (half size, quarter size ...) that the GPU picks from when the
        // surface is far away or seen at a slant. Without them, distant textures shimmer.
        bool mipmaps = true;
        TextureFilter filter = TextureFilter::Linear;
        TextureWrap wrapU = TextureWrap::Repeat;
        TextureWrap wrapV = TextureWrap::Repeat;
        // Anisotropic filtering keeps textures sharp at grazing angles (a floor seen almost edge-on). 1 turns it off;
        // the graphics card limits the value (usually 16).
        float anisotropy = 16.0f;
    };

    struct ModelPart {
        const char* name;         // valid as long as the model exists
        MeshHandle mesh;
        MaterialHandle material;
        Mat4 transform;           // placement inside the model
    };

    // Everything loaded from files or created in code: meshes, materials and models live on the GPU as long as the
    // Engine lives. You refer to them with handles. Functions that can fail return an invalid handle (or false) and
    // Lens::lastError() says why.
    class Assets {
    public:
        // Built in: a cube mesh, a plain white material (the default) and a checkerboard material.
        [[nodiscard]] virtual MeshHandle cube() const = 0;
        [[nodiscard]] virtual MaterialHandle whiteMaterial() const = 0;
        [[nodiscard]] virtual MaterialHandle checkerMaterial() const = 0;

        // Your own shapes. `name` is optional; named assets can be found again and used by scene files.
        virtual MeshHandle createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount,
                                      const char* name = nullptr) = 0;
        // 4 bytes per pixel (red, green, blue, alpha), `width * height` pixels.
        virtual MaterialHandle createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name,
                                              const TextureOptions& options) = 0;
        // A material from an image file (PNG, JPEG, ...).
        virtual MaterialHandle loadMaterial(const char* imagePath, const char* name, const TextureOptions& options) = 0;
        // A glTF 2.0 file (.gltf with its files next to it, or a single .glb). Place it with Scene::instantiate.
        virtual ModelHandle loadModel(const char* path) = 0;

        [[nodiscard]] virtual MeshHandle findMesh(const char* name) const = 0;
        [[nodiscard]] virtual MaterialHandle findMaterial(const char* name) const = 0;

        [[nodiscard]] virtual size_t modelPartCount(ModelHandle model) const = 0;
        [[nodiscard]] virtual ModelPart modelPart(ModelHandle model, size_t index) const = 0;

        // Conveniences that live in this header and run in your program.
        MeshHandle createMesh(const MeshData& data, const char* name = nullptr)
        {
            return createMesh(data.vertices.data(), data.vertices.size(), data.indices.data(), data.indices.size(), name);
        }
        MaterialHandle createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name = nullptr)
        {
            return createMaterial(width, height, rgbaPixels, name, TextureOptions{});
        }
        MaterialHandle createMaterial(const ImageData& image, const char* name = nullptr, const TextureOptions& options = {})
        {
            return createMaterial(image.width, image.height, image.pixels.data(), name, options);
        }
        MaterialHandle loadMaterial(const char* imagePath, const char* name = nullptr)
        {
            return loadMaterial(imagePath, name, TextureOptions{});
        }

    protected:
        ~Assets() = default; // owned by the Engine
    };

} // Lens
