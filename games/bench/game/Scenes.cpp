#include "BenchScene.hpp"
#include "Avalanche.hpp"
#include "Docks.hpp"
#include "Kit.hpp"
#include "Patrol.hpp"
#include "StackPlan.hpp"
#include "Routes.hpp"
#include "Weather.hpp"

namespace Bench {

    namespace {

        // The camera of the docks and the storm: from the sea to the street, along it, and up over the roofs.
        CameraPath docksPath()
        {
            return CameraPath({{0.0f, {-110.0f, 6.0f, 40.0f}, {-60.0f, 4.0f, -25.0f}, 55.0f},
                               {5.0f, {-75.0f, 8.0f, 20.0f}, {-20.0f, 5.0f, -28.0f}, 55.0f},
                               {9.0f, {-50.0f, 8.0f, 6.0f}, {-20.0f, 6.0f, -29.0f}, 55.0f},
                               {13.0f, {-48.0f, 7.0f, -28.5f}, {40.0f, 6.0f, -28.5f}, 60.0f},
                               {14.5f, {-28.0f, 7.5f, -28.5f}, {60.0f, 6.0f, -28.5f}, 60.0f},
                               {16.0f, {-5.0f, 8.0f, -28.5f}, {80.0f, 6.0f, -28.5f}, 60.0f},
                               {18.0f, {20.0f, 8.0f, -28.5f}, {100.0f, 6.0f, -28.5f}, 58.0f},
                               {24.0f, {80.0f, 20.0f, 0.0f}, {0.0f, 6.0f, -35.0f}, 55.0f}});
        }

        // The whole of the docks, filmed along the quay and through the street: the world that the scenes of the benchmark are made from (docs/benchmark.md, step 20.2).
        class DocksScene : public BenchScene {
        public:
            [[nodiscard]] const char* name() const override { return "docks"; }
            [[nodiscard]] double seconds() const override { return 24.0; }

            void build(SceneContext& context, BuildPlan& plan) override
            {
                layout_ = planDocks(context, plan);
                context.setCameraPath(docksPath());
            }

            void update(SceneContext& context, double time) override
            {
                if (layout_) updateDocks(*layout_, context, time);
            }

        protected:
            std::shared_ptr<DocksLayout> layout_;
        };

        // The same world in a storm: rain by the hundred thousand, mist, lightning, and the fog closer.
        class StormScene final : public DocksScene {
        public:
            [[nodiscard]] const char* name() const override { return "storm"; }
            [[nodiscard]] bool scalable() const override { return true; }

            void build(SceneContext& context, BuildPlan& plan) override
            {
                DocksScene::build(context, plan);
                weather_ = Weather::plan(context, plan, Weather::scaled(Weather::densityFor(context.options().preset), context.options().loadScale));
                SceneContext* c = &context;
                plan.add("Storm fog", [c] {
                    Lens::Scene& scene = c->engine().scene();
                    Lens::Fog fog = scene.fog();
                    fog.density *= 1.6f;
                    scene.setFog(fog);
                }, 0.2);
            }

            void update(SceneContext& context, double time) override
            {
                DocksScene::update(context, time);
                if (weather_) weather_->update(context, time);
            }

        private:
            std::shared_ptr<Weather> weather_;
        };

        // Everything at once: the street and the storm, the cargo yard behind the buildings collapsing, and the patrol walking in it. The physics runs on the engine's clock.
        class FinaleScene final : public BenchScene {
        public:
            [[nodiscard]] const char* name() const override { return "finale"; }
            [[nodiscard]] double seconds() const override { return 30.0; }
            [[nodiscard]] double weight() const override { return 2.0; }
            [[nodiscard]] TimeBase timeBase() const override { return TimeBase::RealTime; }

            void build(SceneContext& context, BuildPlan& plan) override
            {
                DocksParts parts;
                parts.backBuildings = false; // the cargo stands where the sheds of the yard would
                docks_ = planDocks(context, plan, parts);
                const Preset preset = context.options().preset;
                const YardRegion region{-115.0f, -66.0f, 115.0f, -140.0f};
                yard_ = CargoYard::plan(context, plan, docks_, cargoBudget(preset) / 2, region);
                patrol_ = Patrol::plan(context, plan, docks_, 0, guardCount(preset) / 2, droneCount(preset) / 2, region);
                weather_ = Weather::plan(context, plan, Weather::densityFor(preset));
                context.setCameraPath(CameraPath({{0.0f, {-110.0f, 5.0f, 40.0f}, {-60.0f, 5.0f, -25.0f}, 55.0f},
                                                  {7.0f, {-75.0f, 7.0f, 16.0f}, {0.0f, 4.0f, -27.0f}, 58.0f},
                                                  {14.0f, {-30.0f, 34.0f, 26.0f}, {10.0f, 4.0f, -100.0f}, 60.0f},
                                                  {22.0f, {40.0f, 32.0f, 26.0f}, {0.0f, 3.0f, -105.0f}, 60.0f},
                                                  {30.0f, {40.0f, 28.0f, 32.0f}, {0.0f, 4.0f, -70.0f}, 58.0f}}));
            }

            void update(SceneContext& context, double time) override
            {
                if (docks_) updateDocks(*docks_, context, time);
                if (yard_) yard_->update(context, time);
                if (patrol_) patrol_->update(context, time);
                if (weather_) weather_->update(context, time);
            }

        private:
            std::shared_ptr<DocksLayout> docks_;
            std::shared_ptr<CargoYard> yard_;
            std::shared_ptr<Patrol> patrol_;
            std::shared_ptr<Weather> weather_;
        };

    } // namespace

    std::vector<std::unique_ptr<BenchScene>> makeScenes()
    {
        std::vector<std::unique_ptr<BenchScene>> scenes;
        scenes.push_back(std::make_unique<DocksScene>());
        scenes.push_back(makeAvalancheScene());
        scenes.push_back(makePatrolScene());
        scenes.push_back(std::make_unique<StormScene>());
        scenes.push_back(std::make_unique<FinaleScene>());
        return scenes;
    }

} // Bench
