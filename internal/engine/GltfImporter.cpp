// The one translation unit that contains the cgltf implementation.
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include "engine/GltfImporter.hpp"

#include <cstdint>
#include <cstring>
#include <iostream>
#include "engine/AssetsImpl.hpp"
#include "platform/ImageIO.hpp"
#include "util/ScopeGuard.hpp"
#include <map>
#include <optional>
#include <stdexcept>
#include <string>

namespace Lens::Internal {

    namespace {

        // glTF writes texture samplers with the numbers of OpenGL.
        constexpr cgltf_int glNearest = 9728;
        constexpr cgltf_int glLinear = 9729;
        constexpr cgltf_int glClampToEdge = 33071;
        constexpr cgltf_int glMirroredRepeat = 33648;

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

        // The glTF rule that an accessor's data starts at a multiple of the size of one of its numbers, and steps by one: cgltf reads the numbers as they are
        // (a float from the address of four bytes), which is undefined behaviour when the file broke the rule, so a file that does is refused.
        void requireAligned(const cgltf_accessor* accessor, const char* what)
        {
            if (accessor == nullptr || accessor->is_sparse || accessor->buffer_view == nullptr) return;
            const cgltf_size size = cgltf_component_size(accessor->component_type);
            const uint8_t* data = cgltf_buffer_view_data(accessor->buffer_view);
            if (size == 0 || data == nullptr) throw std::runtime_error(std::string("glTF: the ") + what + " has no readable data");
            if ((reinterpret_cast<std::uintptr_t>(data) + accessor->offset) % size != 0 || accessor->stride % size != 0) {
                throw std::runtime_error(std::string("glTF: the ") + what + " does not start at a multiple of the size of its numbers (the file is damaged)");
            }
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
            const cgltf_accessor* tangents = findAttribute(primitive, cgltf_attribute_type_tangent);
            requireAligned(positions, "positions");
            requireAligned(normals, "normals");
            requireAligned(uvs, "texture coordinates");
            requireAligned(tangents, "tangents");
            requireAligned(primitive.indices, "indices");

            MeshData mesh;
            mesh.vertices.resize(positions->count);
            for (cgltf_size i = 0; i < positions->count; ++i) {
                Vertex& vertex = mesh.vertices[i];
                cgltf_accessor_read_float(positions, i, &vertex.position.x, 3);
                vertex.normal = {0.0f, 1.0f, 0.0f};
                vertex.uv = {0.0f, 0.0f};
                if (normals != nullptr) cgltf_accessor_read_float(normals, i, &vertex.normal.x, 3);
                if (uvs != nullptr) cgltf_accessor_read_float(uvs, i, &vertex.uv.x, 2);
                // Tangents the file has are kept; without them the assets work them out when the mesh is added.
                if (tangents != nullptr) cgltf_accessor_read_float(tangents, i, &vertex.tangent.x, 4);
            }

            if (primitive.indices != nullptr) {
                mesh.indices.resize(primitive.indices->count);
                for (cgltf_size i = 0; i < primitive.indices->count; ++i) {
                    mesh.indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(primitive.indices, i));
                }
            } else {
                for (uint32_t i = 0; i < mesh.vertices.size(); ++i) mesh.indices.push_back(i);
            }

            for (const uint32_t index : mesh.indices) {
                if (index >= mesh.vertices.size()) throw std::runtime_error("glTF: an index points past the last vertex (the file is damaged)");
            }

            // Files without normals get smooth normals averaged from the triangles around each vertex.
            if (normals == nullptr) {
                for (Vertex& vertex : mesh.vertices) vertex.normal = Vec3{};
                for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
                    Vertex& a = mesh.vertices[mesh.indices[i]];
                    Vertex& b = mesh.vertices[mesh.indices[i + 1]];
                    Vertex& c = mesh.vertices[mesh.indices[i + 2]];
                    const Vec3 faceNormal = cross(b.position - a.position, c.position - a.position);
                    a.normal += faceNormal;
                    b.normal += faceNormal;
                    c.normal += faceNormal;
                }
                for (Vertex& vertex : mesh.vertices) {
                    vertex.normal = length(vertex.normal) > 0.0f ? normalize(vertex.normal) : Vec3{0.0f, 1.0f, 0.0f};
                }
            }
            return mesh;
        }

        // How the file wants a texture sampled (filtered and wrapped), as texture options.
        // glTF uses OpenGL's numbers: 9728 nearest, 9729 linear, 9984-9987 mipmapped variants; 33071 clamp, 33648 mirror, 10497 repeat.
        TextureOptions readTextureOptions(const cgltf_texture* texture)
        {
            TextureOptions options;
            if (texture == nullptr || texture->sampler == nullptr) {
                return options;
            }
            const cgltf_sampler& sampler = *texture->sampler;
            // The filters are C enums, but the file can hold any number: read them as numbers, since loading a value that is not an enumerator is undefined.
            const auto number = [](const auto& field) {
                int value = 0;
                std::memcpy(&value, &field, sizeof(value));
                return value;
            };
            if (number(sampler.mag_filter) == glNearest) options.filter = TextureFilter::Nearest;
            if (number(sampler.min_filter) == glNearest || number(sampler.min_filter) == glLinear) options.mipmaps = false; // the file asked for no mip levels

            const auto wrap = [&](const auto& field) {
                const int mode = number(field); // a number, like the filters: the wrap modes are C enums too
                if (mode == glClampToEdge) return TextureWrap::Clamp;
                if (mode == glMirroredRepeat) return TextureWrap::Mirror;
                return TextureWrap::Repeat;
            };
            options.wrapU = wrap(sampler.wrap_s);
            options.wrapV = wrap(sampler.wrap_t);
            return options;
        }

        ImageData readImage(const cgltf_image& image, const std::filesystem::path& directory)
        {
            if (image.buffer_view != nullptr) { // embedded in a .glb
                const auto* bytes = static_cast<const uint8_t*>(cgltf_buffer_view_data(image.buffer_view));
                return loadImageFromMemory({bytes, image.buffer_view->size});
            }
            if (image.uri != nullptr) {
                const std::string uri = image.uri;
                if (uri.rfind("data:", 0) == 0) {
                    throw std::runtime_error("glTF images stored as data: URIs are not supported; use a file or a .glb");
                }
                std::string decoded = uri;
                cgltf_decode_uri(decoded.data()); // turns %20 and friends back into characters
                return loadImage(directory / decoded.c_str());
            }
            throw std::runtime_error("A glTF image has neither a file nor embedded data");
        }

        // Uploads the textures of a file as they are needed, once each per colour space (one picture can be read as colour in one
        // material and as data in another).
        class TextureCache {
        public:
            TextureCache(AssetsImpl& assets, const std::filesystem::path& directory) : assets_(assets), directory_(directory) {
            }

            TextureHandle get(const cgltf_texture* texture, ColorSpace colorSpace)
            {
                if (texture == nullptr || texture->image == nullptr) {
                    return TextureHandle{};
                }
                const auto key = std::make_pair(texture, colorSpace);
                if (const auto found = uploaded_.find(key); found != uploaded_.end()) {
                    return found->second;
                }
                const TextureHandle handle = assets_.addTexture(readImage(*texture->image, directory_), colorSpace, {}, readTextureOptions(texture));
                uploaded_[key] = handle;
                return handle;
            }

            // The materials hold their own reference to the textures they use: the one the import made is given back.
            void giveBack()
            {
                for (const auto& [key, handle] : uploaded_) assets_.dropTexture(handle);
                uploaded_.clear();
            }

        private:
            AssetsImpl& assets_;
            std::filesystem::path directory_;
            std::map<std::pair<const cgltf_texture*, ColorSpace>, TextureHandle> uploaded_;
        };

        // What the file says about a material: the metallic-roughness model with its textures, emissive, occlusion, alpha and sides.
        // Primitives without a material get Lens' default material (glTF would make them fully metallic, which looks black without an
        // environment to reflect).
        MaterialDesc readMaterial(const cgltf_material* material, TextureCache& textures)
        {
            MaterialDesc desc;
            if (material == nullptr) {
                return desc;
            }
            if (material->has_pbr_metallic_roughness) {
                const cgltf_pbr_metallic_roughness& pbr = material->pbr_metallic_roughness;
                desc.baseColorTexture = textures.get(pbr.base_color_texture.texture, ColorSpace::Srgb);
                desc.baseColor = {pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2], pbr.base_color_factor[3]};
                desc.metallic = pbr.metallic_factor;
                desc.roughness = pbr.roughness_factor;
                desc.metallicRoughnessTexture = textures.get(pbr.metallic_roughness_texture.texture, ColorSpace::Linear);
            }
            desc.normalTexture = textures.get(material->normal_texture.texture, ColorSpace::Linear);
            desc.normalScale = material->normal_texture.scale;
            desc.occlusionTexture = textures.get(material->occlusion_texture.texture, ColorSpace::Linear);
            desc.occlusionStrength = material->occlusion_texture.scale;
            desc.emissiveTexture = textures.get(material->emissive_texture.texture, ColorSpace::Srgb);
            const float strength = material->has_emissive_strength ? material->emissive_strength.emissive_strength : 1.0f;
            desc.emissive = {material->emissive_factor[0] * strength, material->emissive_factor[1] * strength,
                             material->emissive_factor[2] * strength, 1.0f};
            switch (material->alpha_mode) {
                case cgltf_alpha_mode_mask: desc.alphaMode = AlphaMode::Mask; break;
                case cgltf_alpha_mode_blend: desc.alphaMode = AlphaMode::Blend; break;
                default: desc.alphaMode = AlphaMode::Opaque; break;
            }
            desc.alphaCutoff = material->alpha_cutoff;
            desc.doubleSided = material->double_sided != 0;
            return desc;
        }

    } // namespace

    ModelData importGltf(AssetsImpl& assets, const std::filesystem::path& path)
    {
        cgltf_options options{};
        GltfData file;
        expectSuccess(cgltf_parse_file(&options, path.string().c_str(), &file.data), path, "reading the file");
        expectSuccess(cgltf_load_buffers(&options, file.data, path.string().c_str()), path, "loading its buffers");
        // Before cgltf looks at the data itself (validating reads the indices): a file that breaks the alignment rule is refused here.
        for (cgltf_size i = 0; i < file.data->accessors_count; ++i) requireAligned(&file.data->accessors[i], "an accessor");
        expectSuccess(cgltf_validate(file.data), path, "validating it");

        const std::filesystem::path directory = path.parent_path();
        ModelData model;
        model.name = path.stem().string();

        // A mesh or material used by several nodes is uploaded once.
        std::map<const cgltf_primitive*, MeshHandle> uploadedMeshes;
        std::map<const cgltf_material*, MaterialHandle> uploadedMaterials;
        TextureCache textures(assets, directory);

        // What the import makes is the model's, and given back when the model is released. If the import fails halfway, what was made is given back now.
        {
            const auto rollback = onFailure([&] {
                for (const auto& [material, handle] : uploadedMaterials) assets.dropMaterial(handle);
                for (const auto& [primitive, handle] : uploadedMeshes) assets.dropMesh(handle);
                textures.giveBack();
            });
            // The nodes, parents before children (a file may list a child before its parent): the order the nodes are visited in, and where each ended up.
            const cgltf_size nodeCount = file.data->nodes_count;
            std::vector<int> placed(nodeCount, -1);
            std::vector<cgltf_size> order;
            std::vector<bool> queued(nodeCount, false);
            const auto visit = [&](auto&& self, cgltf_size n) -> void {
                if (queued[n]) return;
                queued[n] = true;
                if (const cgltf_node* parent = file.data->nodes[n].parent; parent != nullptr) self(self, static_cast<cgltf_size>(parent - file.data->nodes));
                order.push_back(n);
            };
            for (cgltf_size n = 0; n < nodeCount; ++n) visit(visit, n);

            for (const cgltf_size n : order) {
                const cgltf_node& node = file.data->nodes[n];

                float localMatrix[16];
                cgltf_node_transform_local(&node, localMatrix);
                ModelNodeData placedNode;
                placedNode.name = node.name != nullptr ? node.name : "node_" + std::to_string(n);
                placedNode.local = Mat4::fromArray(localMatrix);
                if (node.parent != nullptr) placedNode.parent = placed[static_cast<size_t>(node.parent - file.data->nodes)];
                placed[n] = static_cast<int>(model.nodes.size());
                model.nodes.push_back(std::move(placedNode));
                if (node.mesh == nullptr) {
                    continue;
                }

                float worldMatrix[16];
                cgltf_node_transform_world(&node, worldMatrix); // includes the parents' transforms
                const Mat4 transform = Mat4::fromArray(worldMatrix);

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
                        materialHandle = assets.addMaterial(readMaterial(primitive.material, textures));
                        uploadedMaterials[primitive.material] = materialHandle;
                    }

                    std::string name = node.name != nullptr ? node.name : "node_" + std::to_string(n);
                    if (node.mesh->primitives_count > 1) name += "_" + std::to_string(p);
                    model.nodes[static_cast<size_t>(placed[n])].parts.push_back(model.parts.size());
                    model.parts.push_back(ModelPartData{std::move(name), meshHandle, materialHandle, transform});
                }
            }
        }
        for (const auto& [primitive, handle] : uploadedMeshes) model.meshes.push_back(handle);
        for (const auto& [material, handle] : uploadedMaterials) model.materials.push_back(handle);
        textures.giveBack(); // the materials hold their own references to the textures
        return model;
    }

} // Lens::Internal
