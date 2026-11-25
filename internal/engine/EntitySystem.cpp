#include "engine/EntitySystem.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneImpl.hpp"
#include "util/Errors.hpp"

namespace Lens::Internal {

    // --- Entity settings --------------------------------------------------------------------------------------

    double PropertiesImpl::number(const char* name, double fallback) const
    {
        LENS_LOG_BEGIN(debug, "PropertiesImpl::number", name, fallback);
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const double* value = std::get_if<double>(&found->second)) LENS_RETURN(debug, "PropertiesImpl::number", *value);
        }
        { LENS_LOG_END(debug, "PropertiesImpl::number", fallback); return fallback; }
    }

    Vec3 PropertiesImpl::vec3(const char* name, const Vec3& fallback) const
    {
        LENS_LOG_BEGIN(debug, "PropertiesImpl::vec3", name, fallback);
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const Vec3* value = std::get_if<Vec3>(&found->second)) LENS_RETURN(debug, "PropertiesImpl::vec3", *value);
        }
        { LENS_LOG_END(debug, "PropertiesImpl::vec3", fallback); return fallback; }
    }

    const char* PropertiesImpl::text(const char* name, const char* fallback) const
    {
        LENS_LOG_BEGIN(debug, "PropertiesImpl::text", name, fallback);
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const std::string* value = std::get_if<std::string>(&found->second)) LENS_RETURN(debug, "PropertiesImpl::text", value->c_str());
        }
        { LENS_LOG_END(debug, "PropertiesImpl::text", fallback); return fallback; }
    }

    // --- Registry ---------------------------------------------------------------------------------------------

    void EntityTypeRegistry::add(const std::string& name, EntityFactory factory, void* userData)
    {
        LENS_LOG_BEGIN(debug, "EntityTypeRegistry::add", name, factory, userData);
        const std::lock_guard lock(mutex_);
        entries_[name] = {factory, userData};
        LENS_LOG_END(debug, "EntityTypeRegistry::add");
    }

    bool EntityTypeRegistry::find(const std::string& name, Entry& entry) const
    {
        LENS_LOG_BEGIN(debug, "EntityTypeRegistry::find", name);
        {
            const std::lock_guard lock(mutex_);
            const auto found = entries_.find(name);
            if (found != entries_.end()) {
                entry = found->second;
                LENS_RETURN(debug, "EntityTypeRegistry::find", true);
            }
        }
        LENS_RETURN(debug, "EntityTypeRegistry::find", fallback_ != nullptr && fallback_->find(name, entry));
    }

    bool EntityTypeRegistry::has(const std::string& name) const
    {
        LENS_LOG_BEGIN(debug, "EntityTypeRegistry::has", name);
        Entry entry{};
        LENS_RETURN(debug, "EntityTypeRegistry::has", find(name, entry));
    }

    std::vector<std::string> EntityTypeRegistry::names() const
    {
        LENS_LOG_BEGIN(debug, "EntityTypeRegistry::names");
        std::vector<std::string> result = fallback_ != nullptr ? fallback_->names() : std::vector<std::string>{};
        {
            const std::lock_guard lock(mutex_);
            for (const auto& [name, entry] : entries_) {
                if (std::find(result.begin(), result.end(), name) == result.end()) result.push_back(name);
            }
        }
        std::sort(result.begin(), result.end());
        { LENS_LOG_END(debug, "EntityTypeRegistry::names", result); return result; }
    }

    Entity* EntityTypeRegistry::create(const std::string& name, const Properties& properties) const
    {
        LENS_LOG_BEGIN(debug, "EntityTypeRegistry::create", name, properties);
        Entry entry{};
        if (!find(name, entry)) {
            std::string known;
            for (const std::string& knownName : names()) known += (known.empty() ? "" : ", ") + knownName;
            throw std::out_of_range("Unknown entity type '" + name + "' (known types: " + known + ")");
        }
        Entity* object = entry.factory(properties, entry.userData);
        if (object == nullptr) throw std::runtime_error("The factory of entity type '" + name + "' returned nothing");
        { LENS_LOG_END(debug, "EntityTypeRegistry::create", object); return object; }
    }

    EntityTypeRegistry& globalEntityTypes()
    {
        LENS_LOG_BEGIN(debug, "globalEntityTypes");
        static EntityTypeRegistry registry; // made on first use, so a registration before main() finds it ready
        LENS_RETURN(debug, "globalEntityTypes", registry);
    }

    // --- The entity types that come with the engine ----------------------------------------------------------------

    namespace {

        // Turns the entity around an axis at a steady speed. A pure function of time, so the same time always
        // gives the same pose (which keeps renders reproducible).
        //   axis (vec3, default 0 1 0), speed (degrees per second, default 45)
        class Spin final : public Entity {
        public:
            explicit Spin(const Properties& params) :
                axis_(normalize(params.vec3("axis", {0.0f, 1.0f, 0.0f}))),
                degreesPerSecond_(static_cast<float>(params.number("speed", 45.0)))
            {
                LENS_LOG_BEGIN(trace, "Spin::Spin", params);
                LENS_LOG_END(trace, "Spin::Spin");
            }

            void onStart() override {
                LENS_LOG_BEGIN(trace, "Spin::onStart"); start_ = transform().rotation;  LENS_LOG_END(trace, "Spin::onStart"); }

            void onUpdate() override
            {
                LENS_LOG_BEGIN(trace, "Spin::onUpdate");
                const Angle turned = Angle::degrees(degreesPerSecond_ * static_cast<float>(time()));
                transform().rotation = Quat::angleAxis(turned, axis_) * start_;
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
        class Orbit final : public Entity {
        public:
            explicit Orbit(const Properties& params) :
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

            void onUpdate() override
            {
                LENS_LOG_BEGIN(trace, "Orbit::onUpdate");
                const auto t = static_cast<float>(time());
                const Angle angle = Angle::degrees(degreesPerSecond_ * t + phaseDegrees_);
                Transform& transform = this->transform();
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
        class FlyCamera final : public Entity {
        public:
            explicit FlyCamera(const Properties& params) :
                moveSpeed_(static_cast<float>(params.number("moveSpeed", 3.0))),
                lookSensitivity_(Angle::degrees(static_cast<float>(params.number("lookSensitivity", 0.1))))
            {
                LENS_LOG_BEGIN(trace, "FlyCamera::FlyCamera", params);
                LENS_LOG_END(trace, "FlyCamera::FlyCamera");
            }

            void onStart() override
            {
                LENS_LOG_BEGIN(trace, "FlyCamera::onStart");
                // Recover yaw and pitch from the direction the camera already faces.
                const Vec3 forward = transform().forward();
                yaw_ = Angle::radians(std::atan2(-forward.x, -forward.z));
                pitch_ = Angle::radians(std::asin(std::clamp(forward.y, -1.0f, 1.0f)));
                LENS_LOG_END(trace, "FlyCamera::onStart");
            }

            void onUpdate() override
            {
                LENS_LOG_BEGIN(trace, "FlyCamera::onUpdate");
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
                    const float boost = input.isDown(Key::LeftShift) ? 3.0f : 1.0f;
                    transform.position += normalize(direction) * (moveSpeed_ * boost * static_cast<float>(deltaTime()));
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
        void registerBuiltin(EntityTypeRegistry& registry, const char* name)
        {
            LENS_LOG_BEGIN(debug, "registerBuiltin", name);
            registry.add(name, &detail::makeEntity<T>, nullptr);
            LENS_LOG_END(debug, "registerBuiltin");
        }

    } // namespace

    void registerBuiltinEntities(EntityTypeRegistry& registry)
    {
        LENS_LOG_BEGIN(debug, "registerBuiltinEntities", registry);
        registerBuiltin<Spin>(registry, "Spin");
        registerBuiltin<Orbit>(registry, "Orbit");
        registerBuiltin<FlyCamera>(registry, "FlyCamera");
        LENS_LOG_END(debug, "registerBuiltinEntities");
    }

    // --- Running the hooks ------------------------------------------------------------------------------------

    void updateEntities(SceneImpl& scene, AssetsImpl& /*assets*/, const Input& input, double deltaTime, double time)
    {
        LENS_LOG_BEGIN(trace, "updateEntities", scene, input, deltaTime, time);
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
        LENS_LOG_END(trace, "updateEntities");
    }

    // --- Types made known while the program starts ------------------------------------------------------------

} // Lens::Internal

namespace Lens {

    bool registerEntityType(const char* name, EntityFactory factory, void* userData)
    {
        LENS_LOG_BEGIN(debug, "registerEntityType", name, factory, userData);
        if (name == nullptr || *name == '\0' || factory == nullptr) {
            Internal::setLastError("registerEntityType needs a name and a factory");
            LENS_RETURN(debug, "registerEntityType", false);
        }
        Internal::globalEntityTypes().add(name, factory, userData);
        LENS_RETURN(debug, "registerEntityType", true);
    }

} // Lens
