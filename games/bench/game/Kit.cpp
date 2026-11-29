#include "Kit.hpp"

#include <cstdio>
#include <filesystem>
#include <set>

namespace Bench {

    namespace {

        std::set<std::string>& missing()
        {
            static std::set<std::string> files;
            return files;
        }

        void reportMissing(const std::string& what)
        {
            if (missing().insert(what).second) std::fprintf(stderr, "lens_bench: %s is not there (run tools/fetch_bench_assets.py): the scene is built without it\n", what.c_str());
        }

    } // namespace

    void noteMissing(const std::string& what) { reportMissing(what); }

    size_t missingAssetCount() { return missing().size(); }
    void resetMissingAssets() { missing().clear(); }

    std::string modelPath(const Options& options, const std::string& name)
    {
        const std::filesystem::path polyHaven = std::filesystem::path(options.assetDirectory) / "models" / name / (name + ".gltf");
        const std::filesystem::path sketchfab = std::filesystem::path(options.assetDirectory) / "sketchfab" / name / "scene.gltf";
        // A Sketchfab model is found by its folder, which is not the name of any Poly Haven model.
        return (!std::filesystem::exists(polyHaven) && std::filesystem::exists(sketchfab) ? sketchfab : polyHaven).string();
    }

    std::string skyPath(const Options& options, const std::string& name)
    {
        return (std::filesystem::path(options.assetDirectory) / "hdris" / (name + "_4k.hdr")).string();
    }

    std::string texturePath(const Options& options, const std::string& material, const char* kind)
    {
        return (std::filesystem::path(options.assetDirectory) / "textures" / material / (material + "_" + kind + "_2k.jpg")).string();
    }

    Lens::EntityId place(SceneContext& context, const std::string& model, const Placement& placement)
    {
        Lens::Engine& engine = context.engine();
        const std::string path = modelPath(context.options(), model);
        if (!std::filesystem::exists(path)) {
            reportMissing("the model " + model);
            return {};
        }
        const Lens::ModelHandle handle = engine.assets().loadModel(path.c_str());
        context.own(handle);
        if (!handle.valid()) {
            reportMissing("the model " + model + " (" + Lens::lastError() + ")");
            return {};
        }
        Lens::Transform root;
        root.position = placement.position;
        root.scale = {placement.scale, placement.scale, placement.scale};
        root.rotation = Lens::Quat::fromEuler(Lens::Angle::degrees(placement.pitchDegrees), Lens::Angle::degrees(placement.yawDegrees), Lens::Angle::degrees(placement.rollDegrees));
        const std::vector<Lens::EntityId> entities = engine.scene().instantiate(engine.assets(), handle, root, model.c_str());
        context.keep(entities);
        return entities.empty() ? Lens::EntityId{} : entities.front();
    }

    Fit fitAt(const Lens::Vec3& position, float size, FitBy by, float yawDegrees)
    {
        Fit f;
        f.position = position;
        f.size = size;
        f.by = by;
        f.yawDegrees = yawDegrees;
        return f;
    }

    Lens::EntityId placeMesh(SceneContext& context, const char* name, Lens::MeshHandle mesh, Lens::MaterialHandle material, const Lens::Vec3& position, float yawDegrees)
    {
        Lens::Scene& scene = context.engine().scene();
        const Lens::EntityId entity = scene.create(name).setMesh(mesh, material);
        scene.transform(entity).position = position;
        scene.transform(entity).rotation = Lens::Quat::fromEuler(Lens::Angle::degrees(0.0f), Lens::Angle::degrees(yawDegrees), Lens::Angle::degrees(0.0f));
        return context.keep(entity);
    }

    float fitScale(const ModelBox& box, FitBy by, float size)
    {
        float side = 0.0f;
        switch (by) {
            case FitBy::LongestSide: side = box.longestSide(); break;
            case FitBy::Height: side = box.height(); break;
            case FitBy::Width: side = box.width(); break;
            case FitBy::Depth: side = box.depth(); break;
        }
        return side > 1.0e-6f ? size / side : 1.0f;
    }

    Lens::Transform fitTransform(const ModelBox& box, const Fit& fit)
    {
        const float scale = fitScale(box, fit.by, fit.size);
        Lens::Transform root;
        root.scale = {scale, scale, scale};
        root.rotation = Lens::Quat::fromEuler(Lens::Angle::degrees(fit.tiltDegrees), Lens::Angle::degrees(fit.yawDegrees), Lens::Angle::degrees(fit.rollDegrees));
        // Where the middle of the base is in the model, after it is scaled and turned: put the root so that this point lands on the position.
        const Lens::Vec3 base{box.centreX() * scale, box.minY * scale, box.centreZ() * scale};
        const Lens::Vec3 turned = root.rotation * base;
        root.position = fit.position - Lens::Vec3{turned.x, fit.onGround ? turned.y : 0.0f, turned.z} - Lens::Vec3{0.0f, fit.sink, 0.0f};
        return root;
    }

    Lens::EntityId placeFitted(SceneContext& context, const std::string& model, const Fit& fit)
    {
        const ModelBox* box = findModelBox(model);
        if (box == nullptr) {
            noteMissing("the size of the model " + model + " (run tools/measure_bench_models.py)");
            return {};
        }
        Lens::Engine& engine = context.engine();
        const std::string path = modelPath(context.options(), model);
        if (!std::filesystem::exists(path)) {
            noteMissing("the model " + model);
            return {};
        }
        const Lens::ModelHandle handle = engine.assets().loadModel(path.c_str());
        context.own(handle);
        if (!handle.valid()) {
            noteMissing("the model " + model + " (" + Lens::lastError() + ")");
            return {};
        }
        const std::vector<Lens::EntityId> entities = engine.scene().instantiate(engine.assets(), handle, fitTransform(*box, fit), model.c_str());
        context.keep(entities);
        if (fit.onGround && !entities.empty()) context.noteProp(model, entities, fit.position.y - fit.sink);
        return entities.empty() ? Lens::EntityId{} : entities.front();
    }

    Lens::EntityId placePart(SceneContext& context, const std::string& pack, const std::string& part, const Fit& fit)
    {
        const ModelBox* box = findPartBox(pack, part);
        if (box == nullptr) {
            noteMissing("the part " + part + " of " + pack + " (run tools/measure_bench_models.py)");
            return {};
        }
        Lens::Engine& engine = context.engine();
        const std::string path = modelPath(context.options(), pack);
        if (!std::filesystem::exists(path)) {
            noteMissing("the model " + pack);
            return {};
        }
        const Lens::ModelHandle handle = engine.assets().loadModel(path.c_str());
        context.own(handle); // the same file again is the same model
        if (!handle.valid()) {
            noteMissing("the model " + pack + " (" + Lens::lastError() + ")");
            return {};
        }
        const size_t count = engine.assets().modelPartCount(handle);
        for (size_t i = 0; i < count; ++i) {
            const Lens::ModelPart candidate = engine.assets().modelPart(handle, i);
            if (part != candidate.name) continue;
            Lens::Scene& scene = engine.scene();
            const Lens::EntityId entity = scene.create(part.c_str()).setMesh(candidate.mesh, candidate.material);
            const Lens::Transform t = fitTransform(*box, fit);
            scene.transform(entity).position = t.position;
            scene.transform(entity).rotation = t.rotation;
            scene.transform(entity).scale = t.scale;
            if (fit.onGround) context.noteProp(pack + "/" + part, {entity}, fit.position.y - fit.sink);
            return context.keep(entity);
        }
        noteMissing("the part " + part + " in the file of " + pack);
        return {};
    }

    Lens::MaterialHandle pbrMaterial(SceneContext& context, const std::string& name, const Lens::Color& tint, float roughness, const Lens::Color& fallback)
    {
        // One material for each look: the key says every number that makes the look.
        const std::string key = name + "|" + std::to_string(tint.r) + "," + std::to_string(tint.g) + "," + std::to_string(tint.b) + "," + std::to_string(roughness) + "," + std::to_string(fallback.r) + "," +
                                std::to_string(fallback.g) + "," + std::to_string(fallback.b);
        if (const Lens::MaterialHandle found = context.cachedMaterial(key); found.valid()) return found;
        Lens::Assets& assets = context.engine().assets();
        Lens::MaterialDesc desc;
        const std::string diffuse = texturePath(context.options(), name, "diff");
        if (!std::filesystem::exists(diffuse)) {
            reportMissing("the material " + name);
            desc.baseColor = fallback;
            desc.roughness = 0.9f;
        } else {
            const std::string normal = texturePath(context.options(), name, "normal");
            const std::string arm = texturePath(context.options(), name, "arm");
            desc.baseColorTexture = assets.loadTexture(diffuse.c_str(), Lens::ColorSpace::Srgb);
            desc.normalTexture = assets.loadTexture(normal.c_str(), Lens::ColorSpace::Linear);
            const Lens::TextureHandle packed = assets.loadTexture(arm.c_str(), Lens::ColorSpace::Linear); // occlusion red, roughness green, metal blue
            desc.metallicRoughnessTexture = packed;
            desc.occlusionTexture = packed;
            context.own(desc.baseColorTexture);
            context.own(desc.normalTexture);
            context.own(packed);
            desc.baseColor = tint;
            desc.roughness = roughness;
            desc.metallic = 1.0f; // the picture's blue is the metal: 1 times it
        }
        const Lens::MaterialHandle handle = context.makeMaterial(desc);
        context.cacheMaterial(key, handle);
        return handle;
    }

} // Bench
