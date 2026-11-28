#include "engine/scene/EntitySystem.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "util/diagnostics/Errors.hpp"

namespace Lens::Internal {

    // --- Entity settings --------------------------------------------------------------------------------------

    double PropertiesImpl::number(const char* name, double fallback) const
    {
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const double* value = std::get_if<double>(&found->second)) return *value;
        }
        return fallback;
    }

    Vec3 PropertiesImpl::vec3(const char* name, const Vec3& fallback) const
    {
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const Vec3* value = std::get_if<Vec3>(&found->second)) return *value;
        }
        return fallback;
    }

    const char* PropertiesImpl::text(const char* name, const char* fallback) const
    {
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const std::string* value = std::get_if<std::string>(&found->second)) return value->c_str();
        }
        return fallback;
    }

    // --- Registry ---------------------------------------------------------------------------------------------

    void EntityTypeRegistry::add(const std::string& name, EntityFactory factory, void* userData)
    {
        const std::lock_guard lock(mutex_);
        entries_[name] = {factory, userData};
    }

    std::optional<EntityTypeRegistry::Entry> EntityTypeRegistry::find(const std::string& name) const
    {
        {
            const std::lock_guard lock(mutex_);
            const auto found = entries_.find(name);
            if (found != entries_.end()) return found->second;
        }
        return fallback_ != nullptr ? fallback_->find(name) : std::nullopt;
    }

    bool EntityTypeRegistry::has(const std::string& name) const
    {
        return find(name).has_value();
    }

    std::vector<std::string> EntityTypeRegistry::names() const
    {
        std::vector<std::string> result = fallback_ != nullptr ? fallback_->names() : std::vector<std::string>{};
        {
            const std::lock_guard lock(mutex_);
            for (const auto& [name, entry] : entries_) {
                if (std::find(result.begin(), result.end(), name) == result.end()) result.push_back(name);
            }
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    Entity* EntityTypeRegistry::create(const std::string& name, const Properties& properties) const
    {
        const std::optional<Entry> entry = find(name);
        if (!entry) {
            std::string known;
            for (const std::string& knownName : names()) known += (known.empty() ? "" : ", ") + knownName;
            throw std::out_of_range("Unknown entity type '" + name + "' (known types: " + known + ")");
        }
        Entity* object = entry->factory(properties, entry->userData);
        if (object == nullptr) throw std::runtime_error("The factory of entity type '" + name + "' returned nothing");
        return object;
    }

    EntityTypeRegistry& globalEntityTypes()
    {
        static EntityTypeRegistry registry; // made on first use, so a registration before main() finds it ready
        return registry;
    }

    // --- The entity types that come with the engine ----------------------------------------------------------------

    namespace {

        // The defaults of the entity types that come with the engine, when a scene file leaves a setting out.
        constexpr double defaultTurnSpeed = 45.0;   // degrees per second, for Spin and Orbit
        constexpr double defaultOrbitRadius = 2.0;
        constexpr double defaultFlySpeed = 3.0;     // units per second
        constexpr float flyBoostFactor = 3.0f;      // how much faster FlyCamera goes while shift is held

        // Turns the entity around an axis at a steady speed. A pure function of time, so the same time always
        // gives the same pose (which keeps renders reproducible).
        //   axis (vec3, default 0 1 0), speed (degrees per second, default 45)
        class Spin final : public Entity {
        public:
            explicit Spin(const Properties& params) :
                axis_(normalize(params.vec3("axis", {0.0f, 1.0f, 0.0f}))),
                degreesPerSecond_(static_cast<float>(params.number("speed", defaultTurnSpeed)))
            {
            }

            void onStart() override { start_ = transform().rotation; }

            void onUpdate() override
            {
                const Angle turned = Angle::degrees(degreesPerSecond_ * static_cast<float>(time()));
                transform().rotation = Quat::angleAxis(turned, axis_) * start_;
            }

        private:
            Vec3 axis_;
            float degreesPerSecond_;
            Quat start_;
        };

        // Moves the entity on a circle in the horizontal plane (XZ), and optionally turns it the other way.
        //   center (vec3), radius (default 2), speed (degrees per second, default 45), phase (degrees, default 0),
        //   bob (height of an up-and-down wave, default 0), spin (degrees per second around Y, default 0)
        class Orbit final : public Entity {
        public:
            explicit Orbit(const Properties& params) :
                center_(params.vec3("center", Vec3{})),
                radius_(static_cast<float>(params.number("radius", defaultOrbitRadius))),
                degreesPerSecond_(static_cast<float>(params.number("speed", defaultTurnSpeed))),
                phaseDegrees_(static_cast<float>(params.number("phase", 0.0))),
                bob_(static_cast<float>(params.number("bob", 0.0))),
                spinDegreesPerSecond_(static_cast<float>(params.number("spin", 0.0)))
            {
            }

            void onUpdate() override
            {
                const auto t = static_cast<float>(time());
                const Angle angle = Angle::degrees(degreesPerSecond_ * t + phaseDegrees_);
                Transform& transform = this->transform();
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
        class FlyCamera final : public Entity {
        public:
            explicit FlyCamera(const Properties& params) :
                moveSpeed_(static_cast<float>(params.number("moveSpeed", defaultFlySpeed))),
                lookSensitivity_(Angle::degrees(static_cast<float>(params.number("lookSensitivity", 0.1))))
            {
            }

            void onStart() override
            {
                // Recover yaw and pitch from the direction the camera already faces.
                const Vec3 forward = transform().forward();
                yaw_ = Angle::radians(std::atan2(-forward.x, -forward.z));
                pitch_ = Angle::radians(std::asin(std::clamp(forward.y, -1.0f, 1.0f)));
            }

            void onUpdate() override
            {
                const Input& input = this->input();
                Transform& transform = this->transform();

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
                    const float boost = input.isDown(Key::LeftShift) ? flyBoostFactor : 1.0f;
                    transform.position += normalize(direction) * (moveSpeed_ * boost * static_cast<float>(deltaTime()));
                }
            }

        private:
            float moveSpeed_;
            Angle lookSensitivity_; // turned per pixel of mouse movement
            Angle yaw_;
            Angle pitch_;
        };

        template<typename T>
        void registerBuiltin(EntityTypeRegistry& registry, const char* name)
        {
            registry.add(name, &detail::makeEntity<T>, nullptr);
        }

    } // namespace

    void registerBuiltinEntities(EntityTypeRegistry& registry)
    {
        registerBuiltin<Spin>(registry, "Spin");
        registerBuiltin<Orbit>(registry, "Orbit");
        registerBuiltin<FlyCamera>(registry, "FlyCamera");
    }

    // --- Running the hooks ------------------------------------------------------------------------------------

    void updateEntities(SceneImpl& scene, AssetsImpl& /*assets*/, const Input& input, double deltaTime, double time)
    {
        scene.setFrame(input, deltaTime, time);

        // Work on a copy of the list: hooks may create or destroy entities while it is being walked.
        const std::vector<EntityId> entities = scene.entitiesWithObjects();

        for (const EntityId entity : entities) {
            // A fresh lookup each time: an earlier hook may have destroyed this entity (destroyLater only marks it, but destroy() is immediate).
            if (!scene.exists(entity)) continue;
            Entity* object = scene.object(entity);
            if (object == nullptr) continue;
            if (scene.objectNeedsStart(entity)) {
                scene.markObjectStarted(entity);
                object->onStart();
                if (!scene.exists(entity)) continue;
            }
            object->onUpdate();
        }

        scene.flushDestroyed();
    }

    void runFixedUpdates(SceneImpl& scene, int steps)
    {
        for (int step = 0; step < steps; ++step) {
            const std::vector<EntityId> entities = scene.entitiesWithObjects();
            for (const EntityId entity : entities) {
                if (!scene.exists(entity)) continue;
                Entity* object = scene.object(entity);
                if (object == nullptr || scene.objectNeedsStart(entity)) continue; // not started: onStart comes first, in updateEntities
                object->onFixedUpdate();
            }
        }
        scene.flushDestroyed();
    }

    // --- Types made known while the program starts ------------------------------------------------------------

} // Lens::Internal

namespace Lens {

    bool registerEntityType(const char* name, EntityFactory factory, void* userData)
    {
        if (name == nullptr || *name == '\0' || factory == nullptr) {
            Internal::setLastError("registerEntityType needs a name and a factory");
            return false;
        }
        Internal::globalEntityTypes().add(name, factory, userData);
        return true;
    }

} // Lens
