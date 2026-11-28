#include <filesystem>
#include "BenchScene.hpp"

namespace Bench {

    namespace {

        // Where a downloaded model is: <assets>/models/<name>/<name>.gltf
        std::string modelPath(const SceneContext& context, const std::string& name)
        {
            return (std::filesystem::path(context.options().assetDirectory) / "models" / name / (name + ".gltf")).string();
        }

        std::string skyPath(const SceneContext& context, const std::string& name)
        {
            return (std::filesystem::path(context.options().assetDirectory) / "hdris" / (name + "_4k.hdr")).string();
        }

        // Puts a model in the world and remembers its entities. Returns the root.
        Lens::EntityId place(SceneContext& context, const std::string& model, const Lens::Vec3& position, float scale = 1.0f, float yawDegrees = 0.0f)
        {
            Lens::Engine& engine = context.engine();
            const Lens::ModelHandle handle = engine.assets().loadModel(modelPath(context, model).c_str());
            if (!handle.valid()) {
                std::fprintf(stderr, "lens_bench: the model %s did not load: %s\n", model.c_str(), Lens::lastError());
                return {};
            }
            Lens::Transform root;
            root.position = position;
            root.scale = {scale, scale, scale};
            root.rotation = Lens::Quat::fromEuler(Lens::Angle::degrees(0.0f), Lens::Angle::degrees(yawDegrees), Lens::Angle::degrees(0.0f));
            const std::vector<Lens::EntityId> entities = engine.scene().instantiate(engine.assets(), handle, root, model.c_str());
            context.keep(entities);
            return entities.empty() ? Lens::EntityId{} : entities.front();
        }

        // The first look at the assets on a real GPU: a ship at a pier under a night sky, the camera going round it. It is here to prove the pipeline (the downloaded models and sky load and
        // draw) and to be the thing the first measurements are made on; the scenes of the benchmark replace it.
        class PreviewScene final : public BenchScene {
        public:
            [[nodiscard]] const char* name() const override { return "preview"; }
            [[nodiscard]] double seconds() const override { return 12.0; }

            void build(SceneContext& context) override
            {
                Lens::Engine& engine = context.engine();
                Lens::Scene& scene = engine.scene();
                const Lens::EnvironmentHandle sky = engine.assets().loadEnvironment(skyPath(context, "golden_bay").c_str(), 1.0f, "preview sky");
                scene.setEnvironment(sky);
                scene.setAmbient({0.02f, 0.025f, 0.04f});
                scene.setFog({.color = {0.05f, 0.07f, 0.12f}, .density = 0.012f, .start = 20.0f, .heightFalloff = 0.04f});
                context.keep(scene.create("Moon").setLight({.direction = {-0.4f, -0.8f, -0.5f}, .color = {0.55f, 0.65f, 1.0f}, .intensity = 0.5f}));

                place(context, "dutch_ship_large_01", {0.0f, 0.0f, 0.0f});
                place(context, "modular_wooden_pier", {-30.0f, 0.0f, 0.0f});
                context.setCameraPath(CameraPath({{0.0f, {60.0f, 14.0f, 40.0f}, {0.0f, 8.0f, 0.0f}, 50.0f},
                                                  {4.0f, {0.0f, 10.0f, 70.0f}, {0.0f, 8.0f, 0.0f}, 50.0f},
                                                  {8.0f, {-60.0f, 12.0f, 30.0f}, {0.0f, 8.0f, 0.0f}, 50.0f},
                                                  {12.0f, {-50.0f, 9.0f, -30.0f}, {0.0f, 8.0f, 0.0f}, 50.0f}}));
            }
        };

    } // namespace

    std::vector<std::unique_ptr<BenchScene>> makeScenes()
    {
        std::vector<std::unique_ptr<BenchScene>> scenes;
        scenes.push_back(std::make_unique<PreviewScene>());
        return scenes;
    }

} // Bench
