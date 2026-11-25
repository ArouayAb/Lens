#include "engine/ScriptSystem.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneImpl.hpp"

namespace Lens::Internal {

    // --- Script settings --------------------------------------------------------------------------------------

    double ParamsImpl::number(const char* name, double fallback) const
    {
        LENS_LOG_BEGIN(debug, "ParamsImpl::number", name, fallback);
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const double* value = std::get_if<double>(&found->second)) LENS_RETURN(debug, "ParamsImpl::number", *value);
        }
        { LENS_LOG_END(debug, "ParamsImpl::number", fallback); return fallback; }
    }

    Vec3 ParamsImpl::vec3(const char* name, const Vec3& fallback) const
    {
        LENS_LOG_BEGIN(debug, "ParamsImpl::vec3", name, fallback);
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const Vec3* value = std::get_if<Vec3>(&found->second)) LENS_RETURN(debug, "ParamsImpl::vec3", *value);
        }
        { LENS_LOG_END(debug, "ParamsImpl::vec3", fallback); return fallback; }
    }

    const char* ParamsImpl::text(const char* name, const char* fallback) const
    {
        LENS_LOG_BEGIN(debug, "ParamsImpl::text", name, fallback);
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const std::string* value = std::get_if<std::string>(&found->second)) LENS_RETURN(debug, "ParamsImpl::text", value->c_str());
        }
        { LENS_LOG_END(debug, "ParamsImpl::text", fallback); return fallback; }
    }

    // --- Registry ---------------------------------------------------------------------------------------------

    void ScriptRegistryImpl::add(const std::string& name, ScriptFactory factory, void* userData)
    {
        LENS_LOG_BEGIN(debug, "ScriptRegistryImpl::add", name, factory, userData);
        entries_[name] = {factory, userData};
        LENS_LOG_END(debug, "ScriptRegistryImpl::add");
    }

    std::vector<std::string> ScriptRegistryImpl::names() const
    {
        LENS_LOG_BEGIN(debug, "ScriptRegistryImpl::names");
        std::vector<std::string> result;
        for (const auto& [name, entry] : entries_) result.push_back(name);
        { LENS_LOG_END(debug, "ScriptRegistryImpl::names", result); return result; }
    }

    Script* ScriptRegistryImpl::create(const std::string& name, const ScriptParams& params) const
    {
        LENS_LOG_BEGIN(debug, "ScriptRegistryImpl::create", name, params);
        const auto found = entries_.find(name);
        if (found == entries_.end()) {
            std::string known;
            for (const auto& [knownName, entry] : entries_) known += (known.empty() ? "" : ", ") + knownName;
            throw std::out_of_range("Unknown script '" + name + "' (known scripts: " + known + ")");
        }
        Script* script = found->second.factory(params, found->second.userData);
        if (script == nullptr) throw std::runtime_error("The factory of script '" + name + "' returned nothing");
        { LENS_LOG_END(debug, "ScriptRegistryImpl::create", script); return script; }
    }

    // --- The scripts that come with the engine ----------------------------------------------------------------

    namespace {

        // Turns the entity around an axis at a steady speed. A pure function of time, so the same time always
        // gives the same pose (which keeps renders reproducible).
        //   axis (vec3, default 0 1 0), speed (degrees per second, default 45)
        class Spin final : public Script {
        public:
            explicit Spin(const ScriptParams& params) :
                axis_(normalize(params.vec3("axis", {0.0f, 1.0f, 0.0f}))),
                degreesPerSecond_(static_cast<float>(params.number("speed", 45.0)))
            {
                LENS_LOG_BEGIN(trace, "Spin::Spin", params);
                LENS_LOG_END(trace, "Spin::Spin");
            }

            void onStart(ScriptContext& context) override {
                LENS_LOG_BEGIN(trace, "Spin::onStart", context); start_ = context.transform().rotation;  LENS_LOG_END(trace, "Spin::onStart"); }

            void onUpdate(ScriptContext& context) override
            {
                LENS_LOG_BEGIN(trace, "Spin::onUpdate", context);
                const Angle turned = Angle::degrees(degreesPerSecond_ * static_cast<float>(context.time));
                context.transform().rotation = Quat::angleAxis(turned, axis_) * start_;
                LENS_LOG_END(trace, "Spin::onUpdate");
            }

        private:
            Vec3 axis_;
            float degreesPerSecond_;
            Quat start_;
        };

        // Moves the entity on a circle in the horizontal plane (XZ), and optionally turns it the other way.
        //   center (vec3), radius (default 2), speed (degrees per second, default 45), phase (degrees, default 0),
        //   bob (height of an up-and-down wave, default 0), spin (degrees per second around Y, default 0)
        class Orbit final : public Script {
        public:
            explicit Orbit(const ScriptParams& params) :
                center_(params.vec3("center", Vec3{})),
                radius_(static_cast<float>(params.number("radius", 2.0))),
                degreesPerSecond_(static_cast<float>(params.number("speed", 45.0))),
                phaseDegrees_(static_cast<float>(params.number("phase", 0.0))),
                bob_(static_cast<float>(params.number("bob", 0.0))),
                spinDegreesPerSecond_(static_cast<float>(params.number("spin", 0.0)))
            {
                LENS_LOG_BEGIN(trace, "Orbit::Orbit", params);
                LENS_LOG_END(trace, "Orbit::Orbit");
            }

            void onUpdate(ScriptContext& context) override
            {
                LENS_LOG_BEGIN(trace, "Orbit::onUpdate", context);
                const auto t = static_cast<float>(context.time);
                const Angle angle = Angle::degrees(degreesPerSecond_ * t + phaseDegrees_);
                Transform& transform = context.transform();
                transform.position = center_ + Vec3{radius_ * cos(angle), bob_ * sin(angle * 2.0f), radius_ * sin(angle)};
                if (spinDegreesPerSecond_ != 0.0f) {
                    transform.rotation = Quat::angleAxis(Angle::degrees(spinDegreesPerSecond_ * t), Vec3::unitY());
                }
                LENS_LOG_END(trace, "Orbit::onUpdate");
            }

        private:
            Vec3 center_;
            float radius_;
            float degreesPerSecond_;
            float phaseDegrees_;
            float bob_;
            float spinDegreesPerSecond_;
        };

        // Free-flying camera: W A S D move, Q goes down, E goes up, Shift is faster. Hold the right mouse button
        // and move the mouse to look around.
        //   moveSpeed (units per second, default 3), lookSensitivity (degrees per pixel, default 0.1)
        class FlyCamera final : public Script {
        public:
            explicit FlyCamera(const ScriptParams& params) :
                moveSpeed_(static_cast<float>(params.number("moveSpeed", 3.0))),
                lookSensitivity_(Angle::degrees(static_cast<float>(params.number("lookSensitivity", 0.1))))
            {
                LENS_LOG_BEGIN(trace, "FlyCamera::FlyCamera", params);
                LENS_LOG_END(trace, "FlyCamera::FlyCamera");
            }

            void onStart(ScriptContext& context) override
            {
                LENS_LOG_BEGIN(trace, "FlyCamera::onStart", context);
                // Recover yaw and pitch from the direction the camera already faces.
                const Vec3 forward = context.transform().forward();
                yaw_ = Angle::radians(std::atan2(-forward.x, -forward.z));
                pitch_ = Angle::radians(std::asin(std::clamp(forward.y, -1.0f, 1.0f)));
                LENS_LOG_END(trace, "FlyCamera::onStart");
            }

            void onUpdate(ScriptContext& context) override
            {
                LENS_LOG_BEGIN(trace, "FlyCamera::onUpdate", context);
                const Input& input = context.input;
                Transform& transform = context.transform();

                if (input.isDown(MouseButton::Right)) {
                    yaw_ -= lookSensitivity_ * input.mouseDelta().x;
                    pitch_ -= lookSensitivity_ * input.mouseDelta().y;
                    // Do not look further up or down than almost straight: the camera would flip over.
                    const Angle limit = Angle::radians(pi * 0.5f * 0.99f);
                    pitch_ = std::clamp(pitch_, -limit, limit);
                }
                transform.rotation = Quat::angleAxis(yaw_, Vec3::unitY()) * Quat::angleAxis(pitch_, Vec3::unitX());

                Vec3 direction;
                if (input.isDown(Key::W)) direction += transform.forward();
                if (input.isDown(Key::S)) direction -= transform.forward();
                if (input.isDown(Key::D)) direction += transform.right();
                if (input.isDown(Key::A)) direction -= transform.right();
                if (input.isDown(Key::E)) direction += Vec3::unitY();
                if (input.isDown(Key::Q)) direction -= Vec3::unitY();

                if (length(direction) > 0.0f) {
                    const float boost = input.isDown(Key::LeftShift) ? 3.0f : 1.0f;
                    transform.position += normalize(direction) * (moveSpeed_ * boost * static_cast<float>(context.deltaTime));
                }
                LENS_LOG_END(trace, "FlyCamera::onUpdate");
            }

        private:
            float moveSpeed_;
            Angle lookSensitivity_; // turned per pixel of mouse movement
            Angle yaw_;
            Angle pitch_;
        };

        template<typename T>
        void registerScript(ScriptRegistryImpl& registry, const char* name)
        {
            LENS_LOG_BEGIN(debug, "registerScript");
            registry.add(name, [](const ScriptParams& params, void*) -> Script* { return new T(params); }, nullptr);
            LENS_LOG_END(debug, "registerScript");
        }

    } // namespace

    void registerBuiltinScripts(ScriptRegistryImpl& registry)
    {
        LENS_LOG_BEGIN(debug, "registerBuiltinScripts", registry);
        registerScript<Spin>(registry, "Spin");
        registerScript<Orbit>(registry, "Orbit");
        registerScript<FlyCamera>(registry, "FlyCamera");
        LENS_LOG_END(debug, "registerBuiltinScripts");
    }

    // --- Running scripts --------------------------------------------------------------------------------------

    void updateScripts(SceneImpl& scene, AssetsImpl& assets, const Input& input, double deltaTime, double time)
    {
        LENS_LOG_BEGIN(trace, "updateScripts", scene, assets, input, deltaTime, time);
        // Work on a copy of the list: scripts may create or destroy entities while it is being walked.
        const std::vector<Entity> entities = scene.entitiesWithScripts();

        for (const Entity entity : entities) {
            ScriptContext context{scene, assets, input, entity, deltaTime, time};

            // Index loops and a fresh lookup each time: a script may attach more scripts to its own entity, which
            // can move the storage, or destroy the entity altogether.
            for (size_t i = 0; scene.exists(entity) && i < scene.scriptCount(entity); ++i) {
                if (scene.scriptNeedsStart(entity, i)) {
                    scene.markScriptStarted(entity, i);
                    scene.scriptAt(entity, i)->onStart(context);
                    if (!scene.exists(entity)) break;
                }
                scene.scriptAt(entity, i)->onUpdate(context);
            }
        }

        scene.flushDestroyed();
        LENS_LOG_END(trace, "updateScripts");
    }

} // Lens::Internal
