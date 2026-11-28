#include "Docks.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <tuple>
#include "Geometry.hpp"
#include "Kit.hpp"
#include "Scatter.hpp"

namespace Bench {

    namespace {

        using Lens::Vec3;

        // A light on its own entity, at a place.
        Lens::EntityId addPointLight(SceneContext& context, const Vec3& position, const Lens::Color& color, float intensity, float radius)
        {
            Lens::Scene& scene = context.engine().scene();
            const Lens::EntityId light = scene.create("Light").setPointLight({.color = color, .intensity = intensity, .radius = radius});
            scene.transform(light).position = position;
            return context.keep(light);
        }

    } // namespace

    float fireFlicker(double time, unsigned seed)
    {
        const double t = time * 9.0 + static_cast<double>(seed) * 1.7;
        const double value = 1.0 + 0.22 * std::sin(t) + 0.12 * std::sin(t * 2.3 + 1.3) + 0.08 * std::sin(t * 5.1 + static_cast<double>(seed));
        return static_cast<float>(std::clamp(value, 0.45, 1.5));
    }

    std::shared_ptr<DocksLayout> planDocks(SceneContext& context, BuildPlan& plan, const DocksParts& parts)
    {
        auto layout = std::make_shared<DocksLayout>();
        SceneContext* c = &context; // the steps run later, while the scene (and so the context) is there
        const float quay = layout->quayHeight;

        // --- The sky, the moon and the air -------------------------------------------------------------------------------------------------------------------------------------------------------
        if (parts.sky) {
            plan.add("Sky, moon and fog", [c] {
                Lens::Engine& engine = c->engine();
                Lens::Scene& scene = engine.scene();
                const std::string sky = skyPath(c->options(), "kloppenheim_04");
                if (std::filesystem::exists(sky)) { const Lens::EnvironmentHandle environment = engine.assets().loadEnvironment(sky.c_str(), 0.3f); c->own(environment); scene.setEnvironment(environment); }
                else noteMissing("the sky " + sky);
                scene.setAmbient({0.014f, 0.017f, 0.024f});
                scene.setFog({.color = {0.022f, 0.028f, 0.04f}, .density = 0.0055f, .start = 30.0f, .heightFalloff = 0.03f});
                c->keep(scene.create("Moon").setLight({.direction = {-0.3f, -0.75f, -0.55f}, .color = {0.55f, 0.62f, 0.8f}, .intensity = 1.2f}));
            }, 4.0);
        }

        // --- The sea ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
        if (parts.sea) layout->sea = Water::plan(context, plan, layout->seaLevel);

        // --- Cranes, tanks, towers and chimneys ------------------------------------------------------------------------------------------------------------------------------------------------------
        if (parts.industry) {
            plan.add("Cranes", [c, quay] {
                placeFitted(*c, "harbor_crane", fitAt({12.0f, quay, -4.0f}, 44.0f));
                placeFitted(*c, "hero_harbour_crane", fitAt({-36.0f, quay, -5.0f}, 30.0f, FitBy::Height));
                placeFitted(*c, "crane_tower", fitAt({120.0f, quay, -6.0f}, 36.0f, FitBy::Height));
            }, 8.0);
            plan.add("Tanks and towers", [c, quay] {
                placeFitted(*c, "water_tower", fitAt({-118.0f, quay, -100.0f}, 16.0f, FitBy::Height));
                placeFitted(*c, "chimney_triple", fitAt({118.0f, quay, -125.0f}, 26.0f, FitBy::Height));
                placeFitted(*c, "rusted_water_tank", fitAt({-96.0f, quay, -104.0f}, 14.0f));
                for (int i = 0; i < 3; ++i) placeFitted(*c, "fuel_tank", fitAt({60.0f + 6.0f * static_cast<float>(i), quay, -100.0f}, 8.0f, FitBy::LongestSide, 90.0f));
                placeFitted(*c, "train_wagon", fitAt({0.0f, quay, -112.0f}, 14.0f, FitBy::LongestSide, 90.0f));
            }, 8.0);
        }

        // --- Stacks of shipping containers along the quay --------------------------------------------------------------------------------------------------------------------------------------------
        if (parts.containers) {
            plan.add("Containers", [c, layout, quay] {
                std::mt19937& random = c->random();
                for (const float first : {-116.0f, 52.0f}) {
                    for (int row = 0; row < 3; ++row) {
                        for (int column = 0; column < 9; ++column) {
                            const Vec3 base{first + 6.6f * static_cast<float>(column), quay, -3.5f - 4.5f * static_cast<float>(row)};
                            layout->containers.push_back(base);
                            const int height = 1 + static_cast<int>(random() % 4);
                            for (int level = 0; level < height; ++level) {
                                const bool rusted = random() % 5 == 0;
                                placeFitted(*c, rusted ? "shipping_container_rusted" : "shipping_container_a", fitAt({base.x, base.y + 2.6f * static_cast<float>(level), base.z}, 6.0f, FitBy::LongestSide, 90.0f + randomBetween(random, -2.0f, 2.0f)));
                            }
                        }
                    }
                }
            }, 14.0);
        }

        // --- The old ships in the water, and the jetty -----------------------------------------------------------------------------------------------------------------------------------------------
        if (parts.wrecks) {
            plan.add("Wreck: the galleon", [c, layout] {
                Fit f = fitAt({-26.0f, layout->seaLevel, 44.0f}, 34.0f, FitBy::LongestSide, 28.0f);
                f.tiltDegrees = 5.0f;
                f.rollDegrees = 9.0f;
                f.sink = 4.2f;
                placeFitted(*c, "dutch_ship_large_01", f);
            }, 6.0);
            plan.add("Wreck: the carrack", [c, layout] {
                Fit f = fitAt({52.0f, layout->seaLevel, 60.0f}, 24.0f, FitBy::LongestSide, 135.0f);
                f.tiltDegrees = -4.0f;
                f.rollDegrees = -7.0f;
                f.sink = 3.0f;
                placeFitted(*c, "dutch_ship_medium", f);
            }, 5.0);
            plan.add("Jetty", [c, layout] {
                for (int i = 0; i < 8; ++i) place(*c, "modular_wooden_pier", {{14.0f, layout->seaLevel - 0.4f, 3.1f + 6.2f * static_cast<float>(i)}, 1.0f, 0.0f});
            }, 5.0);
        }

        // --- Light: street lamps along the road, fires in barrels, and the searchlights of the cranes ---------------------------------------------------------------------------------------
        if (parts.lights) {
            plan.add("Fires and searchlights", [c, layout, quay] {
                std::mt19937& random = c->random();
                for (int i = 0; i < 6; ++i) {
                    const Vec3 at{randomBetween(random, -100.0f, 100.0f), quay, randomBetween(random, -13.0f, -2.0f)};
                    place(*c, "barrel_stove", {at, 1.2f, randomBetween(random, 0.0f, 360.0f)});
                    layout->fires.push_back(addPointLight(*c, at + Vec3{0.0f, 1.1f, 0.0f}, {1.0f, 0.45f, 0.12f}, 9.0f, 16.0f));
                }
                // The cranes' searchlights: cones that look down at the apron.
                Lens::Scene& scene = c->engine().scene();
                for (const float x : {-36.0f, 12.0f}) {
                    const Lens::EntityId lamp = scene.create("Searchlight").setSpotLight({.color = {0.85f, 0.92f, 1.0f}, .intensity = 40.0f, .radius = 70.0f, .innerAngle = 14.0f, .outerAngle = 30.0f});
                    scene.transform(lamp).position = {x, quay + 24.0f, -4.0f};
                    scene.transform(lamp).rotation = Lens::Quat::lookRotation(Vec3{0.0f, -0.62f, -0.78f});
                    c->keep(lamp);
                }
            }, 3.0);
        }
        planStreet(context, plan, layout, parts);
        return layout;
    }

    void updateDocks(DocksLayout& layout, SceneContext& context, double time)
    {
        if (layout.sea) layout.sea->update(time);
        Lens::Scene& scene = context.engine().scene();
        unsigned seed = 0;
        for (const Lens::EntityId fire : layout.fires) {
            if (!scene.exists(fire)) continue;
            Lens::PointLight light = scene.pointLight(fire);
            light.intensity = 9.0f * fireFlicker(time, seed++);
            scene.setPointLight(fire, light);
        }
    }

    DocksLayout buildDocks(SceneContext& context, const DocksParts& parts)
    {
        BuildPlan plan;
        const std::shared_ptr<DocksLayout> layout = planDocks(context, plan, parts);
        plan.runAll();
        return *layout;
    }

} // Bench
