#include "Water.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include "Geometry.hpp"

namespace Bench {

    Water::Detail Water::detailFor(Preset preset)
    {
        switch (preset) {
            case Preset::Ultra: return {120, 96};
            case Preset::High: return {60, 64};
            case Preset::Medium: return {30, 48};
            case Preset::Low: return {8, 32};
        }
        return {120, 96};
    }

    Water::Water(SceneContext& context, float seaLevel, Detail detail) : context_(&context), seaLevel_(seaLevel), detail_(detail), field_(coveSea(0.75f)) {}

    size_t Water::keyframeAt(double time) const
    {
        if (meshes_.empty()) return 0;
        const double phase = std::fmod(std::max(time, 0.0), static_cast<double>(field_.period)) / static_cast<double>(field_.period);
        return std::min(static_cast<size_t>(phase * static_cast<double>(meshes_.size())), meshes_.size() - 1);
    }

    std::shared_ptr<Water> Water::plan(SceneContext& context, BuildPlan& plan, float seaLevel, int tilesX, int tilesZ)
    {
        auto water = std::make_shared<Water>(context, seaLevel, detailFor(context.options().preset));
        constexpr int perStep = 10;
        const int keyframes = water->detail_.keyframes;
        for (int first = 0; first < keyframes; first += perStep) {
            const int last = std::min(first + perStep, keyframes);
            plan.add("Waves " + std::to_string(last) + "/" + std::to_string(keyframes), [water, first, last, keyframes] {
                for (int i = first; i < last; ++i) {
                    const float time = water->field_.period * static_cast<float>(i) / static_cast<float>(keyframes);
                    water->meshes_.push_back(water->context_->makeMesh(seaPatch(water->field_, water->detail_.cells, time, 8.0f)));
                }
            }, 2.0);
        }
        plan.add("Sea", [water, tilesX, tilesZ] {
            Lens::MaterialDesc desc;
            desc.baseColor = {0.004f, 0.02f, 0.03f, 1.0f};
            desc.metallic = 0.5f;
            desc.roughness = 0.07f; // a dark mirror: the sky and the lanterns are reflected, and the waves move the reflections
            water->material_ = water->context_->makeMaterial(desc);
            Lens::Scene& scene = water->context_->engine().scene();
            const float size = water->field_.patchSize;
            for (int j = 0; j < tilesZ; ++j) {
                for (int i = 0; i < tilesX; ++i) {
                    const float x = (static_cast<float>(i) - static_cast<float>(tilesX - 1) * 0.5f) * size;
                    const float z = size * 0.5f + static_cast<float>(j) * size;
                    const Lens::EntityId tile = scene.create("Sea tile").setMesh(water->meshes_.empty() ? water->context_->engine().assets().cube() : water->meshes_.front(), water->material_);
                    scene.transform(tile).position = {x, water->seaLevel_, z};
                    water->tiles_.push_back(water->context_->keep(tile));
                }
            }
            // Past the tiles, and under their troughs: a flat sea as far as the eye goes, the same dark water.
            const Lens::EntityId far = scene.create("Far sea").setMesh(water->context_->makeMesh(tiledPlane(6000.0f, 6000.0f, 8.0f)), water->material_);
            scene.transform(far).position = {0.0f, water->seaLevel_ - 1.1f, 1000.0f};
            water->context_->keep(far);
        }, 2.0);
        return water;
    }

    void Water::addFloater(Lens::EntityId root, const Lens::Vec3& restPosition, float yawDegrees, float lean)
    {
        if (root.isNull()) return; // the model was not there
        floaters_.push_back({root, restPosition, yawDegrees, lean});
    }

    void Water::update(double time)
    {
        Lens::Scene& scene = context_->engine().scene();
        const size_t keyframe = keyframeAt(time);
        if (!meshes_.empty() && keyframe != shown_) {
            shown_ = keyframe;
            for (const Lens::EntityId tile : tiles_) scene.setMesh(tile, meshes_[keyframe], material_);
        }
        const float t = static_cast<float>(time);
        for (const Floater& floater : floaters_) {
            const float height = seaHeightAt(field_, floater.rest.x, floater.rest.z, t);
            scene.transform(floater.root).position = {floater.rest.x, floater.rest.y + height, floater.rest.z};
            // Lean toward the way the surface faces, as far as `lean` says, and keep the way the ship points.
            const Lens::Vec3 normal = seaPoint(field_, floater.rest.x, floater.rest.z, t).normal;
            const Lens::Quat yaw = Lens::Quat::fromEuler(Lens::Angle::degrees(0.0f), Lens::Angle::degrees(floater.yawDegrees), Lens::Angle::degrees(0.0f));
            const Lens::Vec3 axis = cross(Lens::Vec3{0.0f, 1.0f, 0.0f}, normal);
            const float axisLength = length(axis);
            if (axisLength > 1.0e-5f) {
                const float angle = std::acos(std::clamp(normal.y, -1.0f, 1.0f)) * floater.lean;
                scene.transform(floater.root).rotation = Lens::Quat::angleAxis(Lens::Angle::radians(angle), axis * (1.0f / axisLength)) * yaw;
            } else {
                scene.transform(floater.root).rotation = yaw;
            }
        }
    }

} // Bench
