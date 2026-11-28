// The one translation unit that contains the cgltf implementation.
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include "engine/assets/GltfImporter.hpp"
#include "engine/geometry/MeshLodFile.hpp"

#include <cstdint>
#include <cstring>
#include <iostream>
#include "engine/assets/AssetsImpl.hpp"
#include "platform/files/ImageIO.hpp"
#include "util/diagnostics/ScopeGuard.hpp"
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

        TextureSource readImage(const cgltf_image& image, const std::filesystem::path& directory)
        {
            if (image.buffer_view != nullptr) { // embedded in a .glb
                const auto* bytes = static_cast<const uint8_t*>(cgltf_buffer_view_data(image.buffer_view));
                return textureSourceFromPixels(loadImageFromMemory({bytes, image.buffer_view->size}));
            }
            if (image.uri != nullptr) {
                const std::string uri = image.uri;
                if (uri.rfind("data:", 0) == 0) {
                    throw std::runtime_error("glTF images stored as data: URIs are not supported; use a file or a .glb");
                }
                std::string decoded = uri;
                cgltf_decode_uri(decoded.data()); // turns %20 and friends back into characters
                return readTextureSource(directory / decoded.c_str());
            }
            throw std::runtime_error("A glTF image has neither a file nor embedded data");
        }

        // Reads the pictures of a file as the materials ask for them, once each per colour space (one picture can be read as colour in one material and as data in another). Nothing is
        // uploaded here: it is only decoding, and can run on any thread.
        class TextureCollector {
        public:
            TextureCollector(PreparedModel& model, const std::filesystem::path& directory, bool enabled) : model_(model), directory_(directory), enabled_(enabled) {}

            // The index of the texture in the model's list, or -1 for a material slot without one.
            int get(const cgltf_texture* texture, ColorSpace colorSpace)
            {
                if (!enabled_ || texture == nullptr || texture->image == nullptr) return -1;
                const auto key = std::make_pair(texture, colorSpace);
                if (const auto found = indices_.find(key); found != indices_.end()) return found->second;
                const int index = static_cast<int>(model_.textures.size());
                model_.textures.push_back(PreparedTexture{readImage(*texture->image, directory_), colorSpace, readTextureOptions(texture)});
                indices_[key] = index;
                return index;
            }

        private:
            PreparedModel& model_;
            std::filesystem::path directory_;
            bool enabled_;
            std::map<std::pair<const cgltf_texture*, ColorSpace>, int> indices_;
        };

        // What the file says about a material: the metallic-roughness model with its textures, emissive, occlusion, alpha and sides.
        // Primitives without a material get Lens' default material (glTF would make them fully metallic, which looks black without an
        // environment to reflect).
        PreparedMaterial readMaterial(const cgltf_material* material, TextureCollector& textures)
        {
            PreparedMaterial prepared;
            MaterialDesc& desc = prepared.description;
            if (material == nullptr) {
                return prepared;
            }
            if (material->has_pbr_metallic_roughness) {
                const cgltf_pbr_metallic_roughness& pbr = material->pbr_metallic_roughness;
                prepared.baseColorTexture = textures.get(pbr.base_color_texture.texture, ColorSpace::Srgb);
                desc.baseColor = {pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2], pbr.base_color_factor[3]};
                desc.metallic = pbr.metallic_factor;
                desc.roughness = pbr.roughness_factor;
                prepared.metallicRoughnessTexture = textures.get(pbr.metallic_roughness_texture.texture, ColorSpace::Linear);
            }
            prepared.normalTexture = textures.get(material->normal_texture.texture, ColorSpace::Linear);
            desc.normalScale = material->normal_texture.scale;
            prepared.occlusionTexture = textures.get(material->occlusion_texture.texture, ColorSpace::Linear);
            desc.occlusionStrength = material->occlusion_texture.scale;
            prepared.emissiveTexture = textures.get(material->emissive_texture.texture, ColorSpace::Srgb);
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
            return prepared;
        }

    } // namespace

    PreparedModel prepareGltf(const std::filesystem::path& path, bool readTextures)
    {
        cgltf_options options{};
        GltfData file;
        expectSuccess(cgltf_parse_file(&options, path.string().c_str(), &file.data), path, "reading the file");
        expectSuccess(cgltf_load_buffers(&options, file.data, path.string().c_str()), path, "loading its buffers");
        // Before cgltf looks at the data itself (validating reads the indices): a file that breaks the alignment rule is refused here.
        for (cgltf_size i = 0; i < file.data->accessors_count; ++i) requireAligned(&file.data->accessors[i], "an accessor");
        expectSuccess(cgltf_validate(file.data), path, "validating it");

        PreparedModel model;
        model.name = path.stem().string();
        TextureCollector textures(model, path.parent_path(), readTextures);

        // A mesh or material used by several nodes is read once.
        std::map<const cgltf_primitive*, int> meshIndex;
        std::map<const cgltf_material*, int> materialIndex;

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

                int mesh = -1;
                if (const auto found = meshIndex.find(&primitive); found != meshIndex.end()) {
                    mesh = found->second;
                } else if (auto data = readPrimitive(primitive)) {
                    mesh = static_cast<int>(model.meshes.size());
                    model.meshes.push_back(std::move(*data));
                    meshIndex[&primitive] = mesh;
                } else {
                    continue;
                }

                int material = -1;
                if (const auto found = materialIndex.find(primitive.material); found != materialIndex.end()) {
                    material = found->second;
                } else {
                    material = static_cast<int>(model.materials.size());
                    model.materials.push_back(readMaterial(primitive.material, textures));
                    materialIndex[primitive.material] = material;
                }

                std::string name = node.name != nullptr ? node.name : "node_" + std::to_string(n);
                if (node.mesh->primitives_count > 1) name += "_" + std::to_string(p);
                model.nodes[static_cast<size_t>(placed[n])].parts.push_back(model.parts.size());
                model.parts.push_back(PreparedPart{std::move(name), mesh, material, transform});
            }
        }
        attachMeshLods(model.meshes, path);
        return model;
    }

    ModelData commitGltf(AssetsImpl& assets, PreparedModel&& prepared)
    {
        ModelData model;
        model.name = std::move(prepared.name);
        model.nodes = std::move(prepared.nodes);

        std::vector<TextureHandle> textures;
        std::vector<MaterialHandle> materials;
        std::vector<MeshHandle> meshes;
        // What the import makes is the model's, and given back when the model is released. If it fails halfway, what was made is given back now.
        const auto rollback = onFailure([&] {
            for (const MaterialHandle handle : materials) assets.dropMaterial(handle);
            for (const MeshHandle handle : meshes) assets.dropMesh(handle);
            for (const TextureHandle handle : textures) assets.dropTexture(handle);
        });
        for (const PreparedTexture& texture : prepared.textures) textures.push_back(assets.addTexture(texture.source, texture.colorSpace, {}, texture.options));
        for (const MeshData& mesh : prepared.meshes) meshes.push_back(assets.addMesh(mesh));
        const auto handleOf = [&](int index) { return index >= 0 ? textures[static_cast<size_t>(index)] : TextureHandle{}; };
        for (const PreparedMaterial& material : prepared.materials) {
            MaterialDesc description = material.description;
            description.baseColorTexture = handleOf(material.baseColorTexture);
            description.metallicRoughnessTexture = handleOf(material.metallicRoughnessTexture);
            description.normalTexture = handleOf(material.normalTexture);
            description.occlusionTexture = handleOf(material.occlusionTexture);
            description.emissiveTexture = handleOf(material.emissiveTexture);
            materials.push_back(assets.addMaterial(description));
        }
        for (const PreparedPart& part : prepared.parts) {
            model.parts.push_back(ModelPartData{part.name, meshes[static_cast<size_t>(part.mesh)], materials[static_cast<size_t>(part.material)], part.transform});
        }
        model.meshes = meshes;
        model.materials = materials;
        for (const TextureHandle handle : textures) assets.dropTexture(handle); // the materials hold their own references to the textures
        textures.clear();                                                       // (so a failure after this point does not give them back twice)
        return model;
    }

    ModelData importGltf(AssetsImpl& assets, const std::filesystem::path& path)
    {
        return commitGltf(assets, prepareGltf(path));
    }

} // Lens::Internal
