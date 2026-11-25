#include <lens/engine/ScriptRegistry.hpp>

#include <cmath>
#include <stdexcept>

namespace Lens::Engine {

    void ScriptRegistry::add(const std::string& name, Factory factory)
    {
        factories_[name] = std::move(factory);
    }

    std::vector<std::string> ScriptRegistry::names() const
    {
        std::vector<std::string> result;
        for (const auto& [name, factory] : factories_) {
            result.push_back(name);
        }
        return result;
    }

    std::unique_ptr<Script> ScriptRegistry::create(const std::string& name, const ScriptParams& params) const
    {
        const auto found = factories_.find(name);
        if (found == factories_.end()) {
            std::string known;
            for (const auto& [knownName, factory] : factories_) {
                known += (known.empty() ? "" : ", ") + knownName;
            }
            throw std::out_of_range("Unknown script '" + name + "' (known scripts: " + known + ")");
        }
        return found->second(params);
    }

    // --- The scripts that come with the engine ----------------------------------------------------------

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
            }

            void onStart(ScriptContext& context) override { start_ = context.transform().rotation; }

            void onUpdate(ScriptContext& context) override
            {
                const Angle turned = Angle::degrees(degreesPerSecond_ * static_cast<float>(context.time));
                context.transform().rotation = Quat::angleAxis(turned, axis_) * start_;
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
            }

            void onUpdate(ScriptContext& context) override
            {
                const auto t = static_cast<float>(context.time);
                const Angle angle = Angle::degrees(degreesPerSecond_ * t + phaseDegrees_);
                Transform& transform = context.transform();
                transform.position = center_ + Vec3{radius_ * cos(angle), bob_ * sin(angle * 2.0f), radius_ * sin(angle)};
                if (spinDegreesPerSecond_ != 0.0f) {
                    transform.rotation = Quat::angleAxis(Angle::degrees(spinDegreesPerSecond_ * t), Vec3::unitY());
                }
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
            }

            void onStart(ScriptContext& context) override
            {
                // Recover yaw and pitch from the direction the camera already faces.
                const Vec3 forward = context.transform().forward();
                yaw_ = Angle::radians(std::atan2(-forward.x, -forward.z));
                pitch_ = Angle::radians(std::asin(std::clamp(forward.y, -1.0f, 1.0f)));
            }

            void onUpdate(ScriptContext& context) override
            {
                const Platform::Input& input = context.input;
                Transform& transform = context.transform();

                if (input.isDown(Platform::MouseButton::Right)) {
                    yaw_ -= lookSensitivity_ * static_cast<float>(input.mouseDeltaX());
                    pitch_ -= lookSensitivity_ * static_cast<float>(input.mouseDeltaY());
                    // Do not look further up or down than almost straight: the camera would flip over.
                    const Angle limit = Angle::radians(pi * 0.5f * 0.99f);
                    pitch_ = std::clamp(pitch_, -limit, limit);
                }
                transform.rotation = Quat::angleAxis(yaw_, Vec3::unitY()) * Quat::angleAxis(pitch_, Vec3::unitX());

                Vec3 direction;
                if (input.isDown(Platform::Key::W)) direction += transform.forward();
                if (input.isDown(Platform::Key::S)) direction -= transform.forward();
                if (input.isDown(Platform::Key::D)) direction += transform.right();
                if (input.isDown(Platform::Key::A)) direction -= transform.right();
                if (input.isDown(Platform::Key::E)) direction += Vec3::unitY();
                if (input.isDown(Platform::Key::Q)) direction -= Vec3::unitY();

                if (length(direction) > 0.0f) {
                    const float boost = input.isDown(Platform::Key::LeftShift) ? 3.0f : 1.0f;
                    transform.position += normalize(direction) * (moveSpeed_ * boost * static_cast<float>(context.deltaTime));
                }
            }

        private:
            float moveSpeed_;
            Angle lookSensitivity_; // turned per pixel of mouse movement
            Angle yaw_;
            Angle pitch_;
        };

    } // namespace

    void registerBuiltinScripts(ScriptRegistry& registry)
    {
        registry.add<Spin>("Spin");
        registry.add<Orbit>("Orbit");
        registry.add<FlyCamera>("FlyCamera");
    }

    // --- Running scripts ---------------------------------------------------------------------------------

    void updateScripts(Scene& scene, Assets& assets, const Platform::Input& input, double deltaTime, double time)
    {
        // Work on a copy of the list: scripts may create or destroy entities while it is being walked.
        std::vector<Entity> entities;
        for (const auto [entity, scripts] : scene.registry().view<const Scripts>().each()) {
            entities.push_back(entity);
        }

        for (const Entity entity : entities) {
            ScriptContext context{scene, assets, input, entity, deltaTime, time};

            // Index loops and a fresh lookup each time: a script may attach more scripts to its own entity, which
            // can move the storage, or destroy the entity altogether.
            for (size_t i = 0; scene.valid(entity) && i < scene.get<Scripts>(entity).entries.size(); ++i) {
                Scripts& scripts = scene.get<Scripts>(entity);
                if (i >= scripts.started) {
                    scripts.started = i + 1;
                    scripts.entries[i].script->onStart(context);
                    if (!scene.valid(entity)) break;
                }
                scene.get<Scripts>(entity).entries[i].script->onUpdate(context);
            }
        }

        scene.flushDestroyed();
    }

} // Lens::Engine
