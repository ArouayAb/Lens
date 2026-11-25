// The one translation unit that contains the cgltf implementation.
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <lens/engine/GltfImporter.hpp>

#include <cmath>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <lens/common/ImageIO.hpp>
#include <lens/engine/Assets.hpp>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>

namespace Lens::Engine {

    namespace {

        // Frees the parsed file however the import ends.
        struct GltfData {
            cgltf_data* data{nullptr};
            ~GltfData() { cgltf_free(data); }
        };

        void expectSuccess(cgltf_result result, const std::filesystem::path& path, const char* step)
        {
            if (result != cgltf_result_success) {
                throw std::runtime_error("glTF import of " + path.string() + " failed while " + step +
                                         " (cgltf result " + std::to_string(static_cast<int>(result)) + ")");
            }
        }

        const cgltf_accessor* findAttribute(const cgltf_primitive& primitive, cgltf_attribute_type type)
        {
            for (cgltf_size i = 0; i < primitive.attributes_count; ++i) {
                const cgltf_attribute& attribute = primitive.attributes[i];
                if (attribute.type == type && attribute.index == 0) {
                    return attribute.data;
                }
            }
            return nullptr;
        }

        uint8_t linearToSrgbByte(float linear)
        {
            const float clamped = std::fmin(std::fmax(linear, 0.0f), 1.0f);
            const float srgb = clamped <= 0.0031308f ? clamped * 12.92f : 1.055f * std::pow(clamped, 1.0f / 2.4f) - 0.055f;
            return static_cast<uint8_t>(srgb * 255.0f + 0.5f);
        }

        // Reads one triangle primitive. Returns nothing for primitives we cannot draw.
        std::optional<MeshData> readPrimitive(const cgltf_primitive& primitive)
        {
            if (primitive.type != cgltf_primitive_type_triangles) {
                std::clog << "glTF: skipping a primitive that is not a triangle list\n";
                return std::nullopt;
            }
            const cgltf_accessor* positions = findAttribute(primitive, cgltf_attribute_type_position);
            if (positions == nullptr) {
                return std::nullopt;
            }
            const cgltf_accessor* normals = findAttribute(primitive, cgltf_attribute_type_normal);
            const cgltf_accessor* uvs = findAttribute(primitive, cgltf_attribute_type_texcoord);

            MeshData mesh;
            mesh.vertices.resize(positions->count);
            for (cgltf_size i = 0; i < positions->count; ++i) {
                Vertex& vertex = mesh.vertices[i];
                cgltf_accessor_read_float(positions, i, glm::value_ptr(vertex.position), 3);
                vertex.normal = {0.0f, 1.0f, 0.0f};
                vertex.uv = {0.0f, 0.0f};
                if (normals != nullptr) cgltf_accessor_read_float(normals, i, glm::value_ptr(vertex.normal), 3);
                if (uvs != nullptr) cgltf_accessor_read_float(uvs, i, glm::value_ptr(vertex.uv), 2);
            }

            if (primitive.indices != nullptr) {
                mesh.indices.resize(primitive.indices->count);
                for (cgltf_size i = 0; i < primitive.indices->count; ++i) {
                    mesh.indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(primitive.indices, i));
                }
            } else {
                for (uint32_t i = 0; i < mesh.vertices.size(); ++i) mesh.indices.push_back(i);
            }

            // Files without normals get smooth normals averaged from the triangles around each vertex.
            if (normals == nullptr) {
                for (Vertex& vertex : mesh.vertices) vertex.normal = glm::vec3(0.0f);
                for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
                    Vertex& a = mesh.vertices[mesh.indices[i]];
                    Vertex& b = mesh.vertices[mesh.indices[i + 1]];
                    Vertex& c = mesh.vertices[mesh.indices[i + 2]];
                    const glm::vec3 faceNormal = glm::cross(b.position - a.position, c.position - a.position);
                    a.normal += faceNormal;
                    b.normal += faceNormal;
                    c.normal += faceNormal;
                }
                for (Vertex& vertex : mesh.vertices) {
                    vertex.normal = glm::length(vertex.normal) > 0.0f ? glm::normalize(vertex.normal) : glm::vec3(0.0f, 1.0f, 0.0f);
                }
            }
            return mesh;
        }

        ImageData readBaseColor(const cgltf_material* material, const std::filesystem::path& directory)
        {
            if (material != nullptr && material->has_pbr_metallic_roughness) {
                const cgltf_pbr_metallic_roughness& pbr = material->pbr_metallic_roughness;
                const cgltf_image* image = pbr.base_color_texture.texture != nullptr ? pbr.base_color_texture.texture->image : nullptr;

                if (image != nullptr && image->buffer_view != nullptr) { // embedded in a .glb
                    const auto* bytes = static_cast<const uint8_t*>(cgltf_buffer_view_data(image->buffer_view));
                    return loadImageFromMemory({bytes, image->buffer_view->size});
                }
                if (image != nullptr && image->uri != nullptr) {
                    const std::string uri = image->uri;
                    if (uri.rfind("data:", 0) == 0) {
                        throw std::runtime_error("glTF images stored as data: URIs are not supported; use a file or a .glb");
                    }
                    std::string decoded = uri;
                    cgltf_decode_uri(decoded.data()); // turns %20 and friends back into characters
                    return loadImage(directory / decoded.c_str());
                }

                // No texture: a 1x1 image of the base colour factor (glTF stores it as linear values).
                const float* factor = pbr.base_color_factor;
                return ImageData{1, 1, {linearToSrgbByte(factor[0]), linearToSrgbByte(factor[1]),
                                        linearToSrgbByte(factor[2]), 255}};
            }
            return ImageData{1, 1, {255, 255, 255, 255}};
        }

    } // namespace

    Model importGltf(Assets& assets, const std::filesystem::path& path)
    {
        cgltf_options options{};
        GltfData file;
        expectSuccess(cgltf_parse_file(&options, path.string().c_str(), &file.data), path, "reading the file");
        expectSuccess(cgltf_load_buffers(&options, file.data, path.string().c_str()), path, "loading its buffers");
        expectSuccess(cgltf_validate(file.data), path, "validating it");

        const std::filesystem::path directory = path.parent_path();
        Model model;
        model.name = path.stem().string();

        // A mesh or material used by several nodes is uploaded once.
        std::map<const cgltf_primitive*, MeshHandle> uploadedMeshes;
        std::map<const cgltf_material*, MaterialHandle> uploadedMaterials;

        for (cgltf_size n = 0; n < file.data->nodes_count; ++n) {
            const cgltf_node& node = file.data->nodes[n];
            if (node.mesh == nullptr) {
                continue;
            }

            float worldMatrix[16];
            cgltf_node_transform_world(&node, worldMatrix); // includes the parents' transforms
            const glm::mat4 transform = glm::make_mat4(worldMatrix);

            for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p) {
                const cgltf_primitive& primitive = node.mesh->primitives[p];

                MeshHandle meshHandle;
                if (const auto found = uploadedMeshes.find(&primitive); found != uploadedMeshes.end()) {
                    meshHandle = found->second;
                } else if (auto data = readPrimitive(primitive)) {
                    meshHandle = assets.addMesh(*data);
                    uploadedMeshes[&primitive] = meshHandle;
                } else {
                    continue;
                }

                MaterialHandle materialHandle;
                if (const auto found = uploadedMaterials.find(primitive.material); found != uploadedMaterials.end()) {
                    materialHandle = found->second;
                } else {
                    materialHandle = assets.addMaterial(readBaseColor(primitive.material, directory));
                    uploadedMaterials[primitive.material] = materialHandle;
                }

                std::string name = node.name != nullptr ? node.name : "node_" + std::to_string(n);
                if (node.mesh->primitives_count > 1) name += "_" + std::to_string(p);
                model.parts.push_back({std::move(name), meshHandle, materialHandle, transform});
            }
        }
        return model;
    }

} // Lens::Engine
