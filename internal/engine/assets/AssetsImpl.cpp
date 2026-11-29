#include "engine/assets/AssetsImpl.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>
#include "engine/assets/GltfImporter.hpp"
#include "engine/geometry/Tangents.hpp"
#include "platform/files/ImageIO.hpp"
#include "util/diagnostics/Errors.hpp"
#include "util/diagnostics/Log.hpp"
#include "util/files/Pixels.hpp"
#include "util/diagnostics/ScopeGuard.hpp"
#include "util/files/Text.hpp"

namespace Lens::Internal {

    namespace {

        // What loads of the same file share: the kind of asset, the file (as the file system names it, so two spellings of one path meet), and what else
        // changes the result (the options).
        std::string fileKey(const char* kind, const std::filesystem::path& path, const std::string& options)
        {
            std::error_code error;
            const std::filesystem::path full = std::filesystem::weakly_canonical(path, error);
            return std::format("{}|{}|{}", kind, (error ? path : full).string(), options);
        }

        std::string optionsKey(const TextureOptions& options)
        {
            return std::format("mips {} filter {} wrap {} {} aniso {}", options.mipmaps, static_cast<int>(options.filter), static_cast<int>(options.wrapU),
                               static_cast<int>(options.wrapV), options.anisotropy);
        }

        // A name can only be used by one asset of a kind at a time.
        template<typename Pool>
        void requireFreeName(const Pool& pool, const std::string& name, const char* what)
        {
            if (!name.empty() && pool.byName(name).valid()) {
                throw std::invalid_argument(std::format("There is already a {} named '{}'", what, name));
            }
        }

        // One more reference to the asset a load found again.
        template<typename Pool>
        typename Pool::Handle reuse(Pool& pool, typename Pool::Handle found)
        {
            pool.retain(found);
            return found;
        }

    } // namespace

    AssetsImpl::AssetsImpl(Rhi::Device& device) : device_(device)
    {
        // Set 1, the material: its numbers, then the textures: base colour, metallic-roughness, normal, emissive, occlusion.
        const Rhi::ShaderStage fragment = Rhi::ShaderStage::Fragment;
        materialLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::UniformBuffer, fragment},
            {1, Rhi::BindingType::SampledTexture, fragment},
            {2, Rhi::BindingType::SampledTexture, fragment},
            {3, Rhi::BindingType::SampledTexture, fragment},
            {4, Rhi::BindingType::SampledTexture, fragment},
            {5, Rhi::BindingType::SampledTexture, fragment},
        }});

        TextureOptions single;
        single.mipmaps = false; // one pixel
        plainColor_ = addTexture(ImageData{1, 1, {255, 255, 255, 255}}, ColorSpace::Srgb, {}, single);
        plainData_ = addTexture(ImageData{1, 1, {255, 255, 255, 255}}, ColorSpace::Linear, {}, single);
        plainNormal_ = addTexture(ImageData{1, 1, {128, 128, 255, 255}}, ColorSpace::Linear, {}, single); // (0, 0, 1) once unpacked

        white_ = addMaterial(MaterialDesc{}, "white");
        checker_ = addMaterial(makeCheckerboard(), "checker");
        checkerTexture_ = materials_.find(checker_)->description().baseColorTexture;
        cube_ = addMesh(makeCube(), "cube");
    }

    // --- Making assets ----------------------------------------------------------------------------------------

    MeshHandle AssetsImpl::addMesh(const MeshData& data, const std::string& name)
    {
        if (data.vertices.empty() || data.indices.empty()) {
            throw std::invalid_argument("A mesh needs at least one vertex and one index");
        }
        for (const uint32_t index : data.indices) {
            if (index >= data.vertices.size()) {
                throw std::invalid_argument("A mesh index points past the last vertex");
            }
        }
        // The coarser levels: triangles of these vertices, fewer than the level before, with an error that grows.
        size_t previousIndices = data.indices.size();
        float previousError = 0.0f;
        for (const MeshLod& lod : data.lods) {
            if (lod.indices.empty() || lod.indices.size() % 3 != 0) throw std::invalid_argument("A level of detail needs whole triangles");
            for (const uint32_t index : lod.indices) {
                if (index >= data.vertices.size()) throw std::invalid_argument("A level of detail has an index past the last vertex");
            }
            if (lod.indices.size() >= previousIndices) throw std::invalid_argument("A level of detail needs fewer triangles than the level before it");
            if (!(lod.error > previousError)) throw std::invalid_argument("A level of detail needs a bigger error than the level before it (the full mesh has 0)");
            previousIndices = lod.indices.size();
            previousError = lod.error;
        }
        requireFreeName(meshes_, name, "mesh");
        // Normal maps need tangents; meshes that come without get them here (and meshes that have them keep theirs).
        MeshData prepared;
        const MeshData* source = &data;
        if (!hasTangents(data)) {
            prepared = data;
            generateTangents(prepared);
            source = &prepared;
        }
        auto mesh = std::make_unique<Mesh>(device_, *source);
        meshBytes_ += mesh->bytes();
        return meshes_.add(std::move(mesh), name, {});
    }

    TextureHandle AssetsImpl::addTexture(const ImageData& image, ColorSpace colorSpace, const std::string& name, const TextureOptions& options,
                                         const std::string& key)
    {
        if (image.width == 0 || image.height == 0 || image.pixels.size() != rgbaByteCount(image.width, image.height)) {
            throw std::invalid_argument("A texture image needs 4 bytes per pixel");
        }
        requireFreeName(textures_, name, "texture");
        std::unique_ptr<Rhi::Texture> texture = device_.createTexture(textureDesc(image, options, colorSpace), image.pixels.data());
        textureBytes_ += textureMemory(*texture);
        return textures_.add(std::move(texture), name, key);
    }

    TextureHandle AssetsImpl::addTexture(const TextureSource& wanted, ColorSpace colorSpace, const std::string& name, const TextureOptions& options, const std::string& key)
    {
        // The pictures of files may be loaded smaller (graphics.textureMipSkip); the copy is taken only when something is left out.
        TextureSource reduced;
        const TextureSource* source = &wanted;
        if (textureMipSkip_ > 0) {
            reduced = wanted;
            reduceTextureSource(reduced, textureMipSkip_);
            source = &reduced;
        }
        if (!source->compressed) return addTexture(source->image, colorSpace, name, options, key);
        const Rhi::Format format = withColorSpace(source->compressed->format, colorSpace);
        if (!device_.supportsFormat(format)) {
            // This device cannot sample the blocks: the picture the copy was made from is the answer (slower to load, and four to nine times the memory).
            LENS_LOG(warn, "The device cannot sample {}: the picture {} is decoded instead", static_cast<int>(format), wanted.original.string());
            TextureSource decoded = textureSourceFromPixels(loadImage(wanted.original));
            reduceTextureSource(decoded, textureMipSkip_);
            return addTexture(decoded.image, colorSpace, name, options, key);
        }
        requireFreeName(textures_, name, "texture");
        const Rhi::CompressedTextureDesc desc = compressedTextureDesc(*source->compressed, options, colorSpace);
        std::unique_ptr<Rhi::Texture> texture = device_.createCompressedTexture(desc, source->compressed->data.data());
        textureBytes_ += textureMemory(*texture);
        return textures_.add(std::move(texture), name, key);
    }

    MaterialHandle AssetsImpl::addMaterial(const MaterialDesc& description, const std::string& name, const std::string& key)
    {
        requireFreeName(materials_, name, "material");
        // A slot shows the user's texture, or a stand-in where there is none. A handle that finds nothing is a mistake worth reporting.
        const auto slot = [&](TextureHandle handle, TextureHandle standIn, const char* what) -> const Rhi::Texture* {
            if (!handle.valid()) return textures_.find(standIn);
            const Rhi::Texture* found = textures_.find(handle);
            if (found == nullptr) {
                throw std::invalid_argument(std::string("The ") + what + " texture of the material is not a texture of these assets (or it was released)");
            }
            return found;
        };
        MaterialTextures textures;
        textures.baseColor = slot(description.baseColorTexture, plainColor_, "base colour");
        textures.metallicRoughness = slot(description.metallicRoughnessTexture, plainData_, "metallic-roughness");
        textures.normal = slot(description.normalTexture, plainNormal_, "normal");
        textures.emissive = slot(description.emissiveTexture, plainColor_, "emissive");
        textures.occlusion = slot(description.occlusionTexture, plainData_, "occlusion");

        auto material = std::make_unique<Material>(device_, *materialLayout_, description, textures);
        // The material keeps its textures alive: one reference to each (a texture used in two slots is held twice, and let go twice).
        for (const TextureHandle texture : {description.baseColorTexture, description.metallicRoughnessTexture, description.normalTexture,
                                            description.emissiveTexture, description.occlusionTexture}) {
            if (texture.valid()) textures_.retain(texture);
        }
        return materials_.add(std::move(material), name, key);
    }

    MaterialHandle AssetsImpl::addMaterial(const ImageData& baseColor, const std::string& name, const TextureOptions& options)
    {
        MaterialDesc description;
        description.baseColorTexture = addTexture(baseColor, ColorSpace::Srgb, {}, options);
        const auto release = scopeExit([&] { dropTexture(description.baseColorTexture); }); // the material holds its own reference
        return addMaterial(description, name);
    }

    ModelHandle AssetsImpl::addModel(ModelData model, const std::string& key)
    {
        return models_.add(std::make_unique<ModelData>(std::move(model)), {}, key);
    }

    EnvironmentHandle AssetsImpl::addSkyEnvironment(const SkyDesc& sky, const std::string& name)
    {
        requireFreeName(environments_, name, "environment");
        return environments_.add(std::make_unique<Environment>(device_, sky, name), name, {});
    }

    EnvironmentHandle AssetsImpl::addEnvironment(const HdrImage& image, float intensity, const std::string& name, const std::string& key)
    {
        requireFreeName(environments_, name, "environment");
        return environments_.add(std::make_unique<Environment>(device_, image, intensity, name), name, key);
    }

    // --- From files, shared -----------------------------------------------------------------------------------

    namespace {

        std::string textureKey(const std::filesystem::path& path, ColorSpace colorSpace, const TextureOptions& options)
        {
            return fileKey("texture", path, std::format("{} {}", static_cast<int>(colorSpace), optionsKey(options)));
        }

    } // namespace

    TextureHandle AssetsImpl::loadedTexture(const std::filesystem::path& path, ColorSpace colorSpace, const TextureOptions& options)
    {
        const TextureHandle found = textures_.byKey(textureKey(path, colorSpace, options));
        return found.valid() ? reuse(textures_, found) : TextureHandle{};
    }

    TextureHandle AssetsImpl::textureFromDecoded(const std::filesystem::path& path, TextureSource&& source, ColorSpace colorSpace, const std::string& name, const TextureOptions& options)
    {
        if (const TextureHandle found = loadedTexture(path, colorSpace, options); found.valid()) return found;
        const TextureHandle texture = addTexture(source, colorSpace, name, options, textureKey(path, colorSpace, options));
        LENS_LOG(info, "Texture loaded: {}", path.string());
        return texture;
    }

    TextureHandle AssetsImpl::textureFromFile(const std::filesystem::path& path, ColorSpace colorSpace, const std::string& name, const TextureOptions& options)
    {
        if (const TextureHandle found = loadedTexture(path, colorSpace, options); found.valid()) return found;
        return textureFromDecoded(path, readTextureSource(path), colorSpace, name, options);
    }

    MaterialHandle AssetsImpl::materialFromFile(const std::filesystem::path& path, const std::string& name, const TextureOptions& options)
    {
        const std::string key = fileKey("material", path, optionsKey(options));
        if (const MaterialHandle found = materials_.byKey(key); found.valid()) return reuse(materials_, found);
        MaterialDesc description;
        description.baseColorTexture = textureFromFile(path, ColorSpace::Srgb, {}, options);
        const auto release = scopeExit([&] { dropTexture(description.baseColorTexture); }); // the material holds its own reference
        return addMaterial(description, name, key);
    }

    ModelHandle AssetsImpl::loadedModel(const std::filesystem::path& path)
    {
        const ModelHandle found = models_.byKey(fileKey("model", path, {}));
        return found.valid() ? reuse(models_, found) : ModelHandle{};
    }

    ModelHandle AssetsImpl::modelFromPrepared(const std::filesystem::path& path, PreparedModel&& prepared)
    {
        if (const ModelHandle found = loadedModel(path); found.valid()) return found;
        const ModelHandle model = addModel(commitGltf(*this, std::move(prepared)), fileKey("model", path, {}));
        LENS_LOG(info, "Model loaded: {} ({} parts)", path.string(), models_.find(model)->parts.size());
        return model;
    }

    ModelHandle AssetsImpl::modelFromFile(const std::filesystem::path& path)
    {
        if (const ModelHandle found = loadedModel(path); found.valid()) return found;
        return modelFromPrepared(path, prepareGltf(path));
    }

    EnvironmentHandle AssetsImpl::loadedEnvironment(const std::filesystem::path& path, float intensity)
    {
        const EnvironmentHandle found = environments_.byKey(fileKey("environment", path, std::format("{}", intensity)));
        return found.valid() ? reuse(environments_, found) : EnvironmentHandle{};
    }

    EnvironmentHandle AssetsImpl::environmentFromDecoded(const std::filesystem::path& path, HdrImage&& image, float intensity, const std::string& name)
    {
        if (const EnvironmentHandle found = loadedEnvironment(path, intensity); found.valid()) return found;
        const EnvironmentHandle environment = addEnvironment(image, intensity, name, fileKey("environment", path, std::format("{}", intensity)));
        LENS_LOG(info, "Environment loaded: {}", path.string());
        return environment;
    }

    EnvironmentHandle AssetsImpl::environmentFromFile(const std::filesystem::path& path, float intensity, const std::string& name)
    {
        if (const EnvironmentHandle found = loadedEnvironment(path, intensity); found.valid()) return found;
        return environmentFromDecoded(path, loadHdrImage(path), intensity, name);
    }

    FontHandle AssetsImpl::addFont(std::shared_ptr<const FontFace> face, const std::string& name, const std::string& key)
    {
        requireFreeName(fonts_, name, "font");
        return fonts_.add(std::make_unique<FontData>(FontData{name, std::move(face)}), name, key);
    }

    FontHandle AssetsImpl::fontFromFile(const std::filesystem::path& path, const std::string& name)
    {
        const std::string key = fileKey("font", path, {});
        if (const FontHandle found = fonts_.byKey(key); found.valid()) return reuse(fonts_, found);
        const FontHandle font = addFont(FontFace::fromFile(path), name, key);
        LENS_LOG(info, "Font loaded: {}", path.string());
        return font;
    }

    SoundHandle AssetsImpl::addSound(SoundData data, const std::string& key)
    {
        requireFreeName(sounds_, data.name, "sound");
        const std::string name = data.name;
        return sounds_.add(std::make_unique<SoundData>(std::move(data)), name, key);
    }

    SoundHandle AssetsImpl::soundFromFile(const std::filesystem::path& path, const std::string& name, const SoundOptions& options)
    {
        const std::string key = fileKey("sound", path, options.stream ? "stream" : "memory");
        if (const SoundHandle found = sounds_.byKey(key); found.valid()) return reuse(sounds_, found);
        requireFreeName(sounds_, name, "sound");
        SoundData data;
        data.name = name;
        data.path = path;
        if (options.stream) {
            data.info = probeSoundFile(path); // the file is read when a voice plays it; here it is only checked
        } else {
            data.pcm = decodeSoundFile(path);
            data.info = data.pcm->info;
        }
        const SoundHandle sound = addSound(std::move(data), key);
        LENS_LOG(info, "Sound loaded: {} ({:.2f} s{})", path.string(), sounds_.find(sound)->info.seconds(), options.stream ? ", streamed" : "");
        return sound;
    }

    const SoundData& AssetsImpl::sound(SoundHandle handle) const
    {
        const SoundData* found = sounds_.find(handle);
        if (found == nullptr) throw std::invalid_argument("the sound was never loaded, or is released, or is not of these assets");
        return *found;
    }

    std::vector<std::string> AssetsImpl::assetNames(const std::string& kind) const
    {
        if (kind == "mesh") return meshes_.names();
        if (kind == "material") return materials_.names();
        if (kind == "texture") return textures_.names();
        if (kind == "environment") return environments_.names();
        if (kind == "sound") return sounds_.names();
        if (kind == "font") return fonts_.names();
        throw std::invalid_argument("there are no assets of the kind '" + kind + "' (use mesh, material, texture, environment, sound or font)");
    }

    bool AssetsImpl::meshBounds(MeshHandle handle, Vec3* boxMin, Vec3* boxMax) const
    {
        const Mesh* mesh = meshes_.find(handle);
        if (mesh == nullptr) return false;
        if (boxMin != nullptr) *boxMin = mesh->boundsMin();
        if (boxMax != nullptr) *boxMax = mesh->boundsMax();
        return true;
    }

    // --- Looking assets up ------------------------------------------------------------------------------------

    std::shared_ptr<const FontFace> AssetsImpl::fontOrDefault(FontHandle handle) const noexcept
    {
        const FontData* found = fonts_.find(handle);
        return found != nullptr ? found->face : FontFace::builtIn();
    }

    const Mesh& AssetsImpl::mesh(MeshHandle handle) const
    {
        const Mesh* found = meshes_.find(handle);
        if (found == nullptr) throw std::out_of_range("Invalid mesh handle (never set, released, or not of these assets)");
        return *found;
    }

    const Material& AssetsImpl::material(MaterialHandle handle) const
    {
        const Material* found = materials_.find(handle);
        if (found == nullptr) throw std::out_of_range("Invalid material handle (never set, released, or not of these assets)");
        return *found;
    }

    const Rhi::Texture& AssetsImpl::texture(TextureHandle handle) const
    {
        const Rhi::Texture* found = textures_.find(handle);
        if (found == nullptr) throw std::out_of_range("Invalid texture handle (never set, released, or not of these assets)");
        return *found;
    }

    const ModelData& AssetsImpl::model(ModelHandle handle) const
    {
        const ModelData* found = models_.find(handle);
        if (found == nullptr) throw std::out_of_range("Invalid model handle (never set, released, or not of these assets)");
        return *found;
    }

    const Material& AssetsImpl::materialOrDefault(MaterialHandle handle) const noexcept
    {
        const Material* found = materials_.find(handle);
        return found != nullptr ? *found : *materials_.find(white_);
    }

    // --- Giving assets back -----------------------------------------------------------------------------------

    void AssetsImpl::dropMesh(MeshHandle handle)
    {
        auto released = meshes_.release(handle);
        if (!released.found) throw std::invalid_argument("release: the mesh was never made, or is released already, or is not of these assets");
        if (released.last) {
            meshBytes_ -= released.last->bytes();
            retire(std::move(released.last));
        }
    }

    void AssetsImpl::dropTexture(TextureHandle handle)
    {
        auto released = textures_.release(handle);
        if (!released.found) throw std::invalid_argument("release: the texture was never made, or is released already, or is not of these assets");
        if (released.last) {
            textureBytes_ -= textureMemory(*released.last);
            retire(std::move(released.last));
        }
    }

    void AssetsImpl::dropMaterial(MaterialHandle handle)
    {
        auto released = materials_.release(handle);
        if (!released.found) throw std::invalid_argument("release: the material was never made, or is released already, or is not of these assets");
        if (!released.last) return;
        const MaterialDesc& description = released.last->description();
        for (const TextureHandle texture : {description.baseColorTexture, description.metallicRoughnessTexture, description.normalTexture,
                                            description.emissiveTexture, description.occlusionTexture}) {
            if (texture.valid()) dropTexture(texture); // the references the material held
        }
        retire(std::move(released.last));
    }

    void AssetsImpl::dropModel(ModelHandle handle)
    {
        auto released = models_.release(handle);
        if (!released.found) throw std::invalid_argument("release: the model was never made, or is released already, or is not of these assets");
        if (!released.last) return;
        for (const MaterialHandle material : released.last->materials) dropMaterial(material);
        for (const MeshHandle mesh : released.last->meshes) dropMesh(mesh);
    }

    void AssetsImpl::dropEnvironment(EnvironmentHandle handle)
    {
        auto released = environments_.release(handle);
        if (!released.found) throw std::invalid_argument("release: the environment was never made, or is released already, or is not of these assets");
        if (released.last) retire(std::move(released.last));
    }

    void AssetsImpl::dropFont(FontHandle handle)
    {
        auto released = fonts_.release(handle);
        if (!released.found) throw std::invalid_argument("release: the font was never loaded, or is released already, or is not of these assets");
        // Nothing waits for the GPU: the pictures of a font live in the overlay renderer's atlas, and text that still uses the font keeps its face alive.
    }

    void AssetsImpl::dropSound(SoundHandle handle)
    {
        auto released = sounds_.release(handle);
        if (!released.found) throw std::invalid_argument("release: the sound was never loaded, or is released already, or is not of these assets");
        // Nothing waits for the GPU; a voice that plays the sound holds its samples (or its own file) and goes on to the end.
    }

    void AssetsImpl::requireReleasable(bool builtIn)
    {
        if (builtIn) throw std::invalid_argument("release: this asset is built in (every engine has it) and cannot be released");
    }

    void AssetsImpl::frameFinished(uint64_t frame, uint32_t framesInFlight)
    {
        frame_ = frame;
        fontBank_.nextFrame();
        // Frames that began before the release may still be drawing with the asset; once more frames than that have finished, nothing is.
        std::erase_if(retired_, [&](const Retired& retired) { return retired.frame + framesInFlight + 1 <= frame; });
    }

    // --- The public interface: every function catches, so no exception leaves the library ---------------------

    MeshHandle AssetsImpl::createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount, const MeshLodView* lods, size_t lodCount,
                                      const char* name)
    {
        thread_.check("Assets::createMesh");
        return guarded(MeshHandle{}, [&] {
            if (vertices == nullptr || indices == nullptr) throw std::invalid_argument("createMesh needs vertices and indices");
            if (lodCount > 0 && lods == nullptr) throw std::invalid_argument("createMesh was given a number of levels of detail but not the levels");
            MeshData data;
            data.vertices.assign(vertices, vertices + vertexCount);
            data.indices.assign(indices, indices + indexCount);
            for (size_t i = 0; i < lodCount; ++i) {
                if (lods[i].indices == nullptr) throw std::invalid_argument("a level of detail has no indices");
                data.lods.push_back({std::vector<uint32_t>(lods[i].indices, lods[i].indices + lods[i].indexCount), lods[i].error});
            }
            return addMesh(data, textOf(name));
        });
    }

    MeshHandle AssetsImpl::createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount,
                                      const char* name)
    {
        thread_.check("Assets::createMesh");
        return guarded(MeshHandle{}, [&] {
            if (vertices == nullptr || indices == nullptr) throw std::invalid_argument("createMesh needs vertices and indices");
            MeshData data;
            data.vertices.assign(vertices, vertices + vertexCount);
            data.indices.assign(indices, indices + indexCount);
            return addMesh(data, textOf(name));
        });
    }

    TextureHandle AssetsImpl::createTexture(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, ColorSpace colorSpace, const char* name,
                                            const TextureOptions& options)
    {
        thread_.check("Assets::createTexture");
        return guarded(TextureHandle{}, [&] {
            if (rgbaPixels == nullptr) throw std::invalid_argument("createTexture needs pixels");
            ImageData image{width, height, {}};
            image.pixels.assign(rgbaPixels, rgbaPixels + rgbaByteCount(width, height));
            return addTexture(image, colorSpace, textOf(name), options);
        });
    }

    TextureHandle AssetsImpl::loadTexture(const char* imagePath, ColorSpace colorSpace, const char* name, const TextureOptions& options)
    {
        thread_.check("Assets::loadTexture");
        return guarded(TextureHandle{}, [&] {
            if (imagePath == nullptr) throw std::invalid_argument("loadTexture needs a path");
            return textureFromFile(imagePath, colorSpace, textOf(name), options);
        });
    }

    MaterialHandle AssetsImpl::createMaterial(const MaterialDesc& description, const char* name)
    {
        thread_.check("Assets::createMaterial");
        return guarded(MaterialHandle{}, [&] { return addMaterial(description, textOf(name)); });
    }

    MaterialHandle AssetsImpl::createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name,
                                              const TextureOptions& options)
    {
        thread_.check("Assets::createMaterial");
        return guarded(MaterialHandle{}, [&] {
            if (rgbaPixels == nullptr) throw std::invalid_argument("createMaterial needs pixels");
            ImageData image{width, height, {}};
            image.pixels.assign(rgbaPixels, rgbaPixels + rgbaByteCount(width, height));
            return addMaterial(image, textOf(name), options);
        });
    }

    MaterialHandle AssetsImpl::loadMaterial(const char* imagePath, const char* name, const TextureOptions& options)
    {
        thread_.check("Assets::loadMaterial");
        return guarded(MaterialHandle{}, [&] {
            if (imagePath == nullptr) throw std::invalid_argument("loadMaterial needs a path");
            return materialFromFile(imagePath, textOf(name), options);
        });
    }

    ModelHandle AssetsImpl::loadModel(const char* path)
    {
        thread_.check("Assets::loadModel");
        return guarded(ModelHandle{}, [&] {
            if (path == nullptr) throw std::invalid_argument("loadModel needs a path");
            return modelFromFile(path);
        });
    }

    EnvironmentHandle AssetsImpl::createSkyEnvironment(const SkyDesc& sky, const char* name)
    {
        thread_.check("Assets::createSkyEnvironment");
        return guarded(EnvironmentHandle{}, [&] { return addSkyEnvironment(sky, textOf(name)); });
    }

    EnvironmentHandle AssetsImpl::loadEnvironment(const char* hdrPath, float intensity, const char* name)
    {
        thread_.check("Assets::loadEnvironment");
        return guarded(EnvironmentHandle{}, [&] {
            if (hdrPath == nullptr) throw std::invalid_argument("loadEnvironment needs a path");
            return environmentFromFile(hdrPath, intensity, textOf(name));
        });
    }

    FontHandle AssetsImpl::loadFont(const char* ttfPath, const char* name)
    {
        thread_.check("Assets::loadFont");
        return guarded(FontHandle{}, [&] {
            if (ttfPath == nullptr) throw std::invalid_argument("loadFont needs a path");
            return fontFromFile(ttfPath, textOf(name));
        });
    }

    SoundHandle AssetsImpl::loadSound(const char* path, const char* name, const SoundOptions& options)
    {
        thread_.check("Assets::loadSound");
        return guarded(SoundHandle{}, [&] {
            if (path == nullptr) throw std::invalid_argument("loadSound needs a path");
            return soundFromFile(path, textOf(name), options);
        });
    }

    SoundHandle AssetsImpl::createSound(uint32_t channels, uint32_t sampleRate, const float* samples, size_t frameCount, const char* name)
    {
        thread_.check("Assets::createSound");
        return guarded(SoundHandle{}, [&] {
            SoundData data;
            data.name = textOf(name);
            data.pcm = makeSoundPcm(channels, sampleRate, samples, frameCount);
            data.info = data.pcm->info;
            return addSound(std::move(data));
        });
    }

    float AssetsImpl::soundDuration(SoundHandle handle) const
    {
        const SoundData* found = sounds_.find(handle);
        return found != nullptr ? static_cast<float>(found->info.seconds()) : 0.0f;
    }

    bool AssetsImpl::release(SoundHandle handle)
    {
        thread_.check("Assets::release");
        return guarded(false, [&] { dropSound(handle); return true; });
    }

    bool AssetsImpl::release(FontHandle handle)
    {
        thread_.check("Assets::release");
        return guarded(false, [&] { dropFont(handle); return true; });
    }

    bool AssetsImpl::release(MeshHandle handle)
    {
        thread_.check("Assets::release");
        return guarded(false, [&] { requireReleasable(isBuiltIn(handle)); dropMesh(handle); return true; });
    }

    bool AssetsImpl::release(TextureHandle handle)
    {
        thread_.check("Assets::release");
        return guarded(false, [&] { requireReleasable(isBuiltIn(handle)); dropTexture(handle); return true; });
    }

    bool AssetsImpl::release(MaterialHandle handle)
    {
        thread_.check("Assets::release");
        return guarded(false, [&] { requireReleasable(isBuiltIn(handle)); dropMaterial(handle); return true; });
    }

    bool AssetsImpl::release(ModelHandle handle)
    {
        thread_.check("Assets::release");
        return guarded(false, [&] { dropModel(handle); return true; });
    }

    bool AssetsImpl::release(EnvironmentHandle handle)
    {
        thread_.check("Assets::release");
        return guarded(false, [&] { dropEnvironment(handle); return true; });
    }

    bool AssetsImpl::release(LoadHandle request)
    {
        thread_.check("Assets::release");
        return guarded(false, [&] {
            if (!loads_.release(request)) throw std::invalid_argument("release: the request was never made, or is released already, or is not of these assets");
            return true;
        });
    }

    LoadHandle AssetsImpl::loadTextureAsync(const char* imagePath, ColorSpace colorSpace, const char* name, const TextureOptions& options)
    {
        thread_.check("Assets::loadTextureAsync");
        return guarded(LoadHandle{}, [&] {
            if (imagePath == nullptr) throw std::invalid_argument("loadTextureAsync needs a path");
            return loads_.startTexture(imagePath, colorSpace, textOf(name), options);
        });
    }

    LoadHandle AssetsImpl::loadModelAsync(const char* path)
    {
        thread_.check("Assets::loadModelAsync");
        return guarded(LoadHandle{}, [&] {
            if (path == nullptr) throw std::invalid_argument("loadModelAsync needs a path");
            return loads_.startModel(path);
        });
    }

    LoadHandle AssetsImpl::loadEnvironmentAsync(const char* hdrPath, float intensity, const char* name)
    {
        thread_.check("Assets::loadEnvironmentAsync");
        return guarded(LoadHandle{}, [&] {
            if (hdrPath == nullptr) throw std::invalid_argument("loadEnvironmentAsync needs a path");
            return loads_.startEnvironment(hdrPath, intensity, textOf(name));
        });
    }

    TextureHandle AssetsImpl::takeTexture(LoadHandle request)
    {
        thread_.check("Assets::takeTexture");
        return guarded(TextureHandle{}, [&] { return loads_.takeTexture(request); });
    }

    ModelHandle AssetsImpl::takeModel(LoadHandle request)
    {
        thread_.check("Assets::takeModel");
        return guarded(ModelHandle{}, [&] { return loads_.takeModel(request); });
    }

    EnvironmentHandle AssetsImpl::takeEnvironment(LoadHandle request)
    {
        thread_.check("Assets::takeEnvironment");
        return guarded(EnvironmentHandle{}, [&] { return loads_.takeEnvironment(request); });
    }

    MeshHandle AssetsImpl::findMesh(const char* name) const { return meshes_.byName(textOf(name)); }
    MaterialHandle AssetsImpl::findMaterial(const char* name) const { return materials_.byName(textOf(name)); }
    TextureHandle AssetsImpl::findTexture(const char* name) const { return textures_.byName(textOf(name)); }
    EnvironmentHandle AssetsImpl::findEnvironment(const char* name) const { return environments_.byName(textOf(name)); }
    FontHandle AssetsImpl::findFont(const char* name) const { return fonts_.byName(textOf(name)); }
    SoundHandle AssetsImpl::findSound(const char* name) const { return sounds_.byName(textOf(name)); }

    size_t AssetsImpl::modelPartCount(ModelHandle handle) const
    {
        return guarded(size_t{0}, [&] { return model(handle).parts.size(); });
    }

    size_t AssetsImpl::modelEntityCount(ModelHandle handle) const
    {
        return guarded(size_t{0}, [&] {
            const ModelData& data = model(handle);
            size_t count = 1 + data.nodes.size(); // the root, and a node for every node of the file
            for (const ModelNodeData& node : data.nodes) {
                if (node.parts.size() > 1) count += node.parts.size();
            }
            return count;
        });
    }

    ModelPart AssetsImpl::modelPart(ModelHandle handle, size_t index) const
    {
        return guarded(ModelPart{"", {}, {}, {}}, [&] {
            const ModelData& data = model(handle);
            if (index >= data.parts.size()) throw std::out_of_range("Invalid model part index");
            const ModelPartData& part = data.parts[index];
            return ModelPart{part.name.c_str(), part.mesh, part.material, part.transform};
        });
    }

} // Lens::Internal
