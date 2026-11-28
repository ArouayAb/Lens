#pragma once

#include <lens/scene/Entity.hpp>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace Lens::Internal {

    class SceneImpl;
    class AssetsImpl;

    // The settings of an entity, held in a map. This is the implementation behind the Properties interface.
    class PropertiesImpl final : public Properties {
    public:
        void set(const std::string& name, double value) { values_[name] = value; }
        void set(const std::string& name, const Vec3& value) { values_[name] = value; }
        void set(const std::string& name, const std::string& value) { values_[name] = value; }

        double number(const char* name, double fallback) const override;
        Vec3 vec3(const char* name, const Vec3& fallback) const override;
        const char* text(const char* name, const char* fallback) const override;

    private:
        std::map<std::string, std::variant<double, Vec3, std::string>> values_;
    };

    // Knows how to create entity objects by name. Scene files say "Spin"; the registry turns that into a Spin object.
    // An engine's registry asks the process-wide one (types made known by LENS_ENTITY while the program started) for names it does not know itself.
    class EntityTypeRegistry {
    public:
        // `fallback` is asked for names this registry does not have; null for none. It must outlive this registry.
        explicit EntityTypeRegistry(const EntityTypeRegistry* fallback = nullptr) : fallback_(fallback) {}

        void add(const std::string& name, EntityFactory factory, void* userData);
        [[nodiscard]] bool has(const std::string& name) const;
        [[nodiscard]] std::vector<std::string> names() const;

        // Throws std::out_of_range, listing the known names, if there is no type with that name.
        [[nodiscard]] Entity* create(const std::string& name, const Properties& properties) const;

    private:
        struct Entry {
            EntityFactory factory;
            void* userData;
        };
        [[nodiscard]] std::optional<Entry> find(const std::string& name) const; // this registry first, then the fallback

        const EntityTypeRegistry* fallback_;
        mutable std::mutex mutex_; // types are registered while the program starts, possibly from several libraries
        std::map<std::string, Entry> entries_;
    };

    // The registry of the whole process: what registerEntityType (and so LENS_ENTITY) fills.
    [[nodiscard]] EntityTypeRegistry& globalEntityTypes();

    // Adds the entity types that come with the engine: Spin, Orbit, FlyCamera.
    void registerBuiltinEntities(EntityTypeRegistry& registry);

    // Runs the hooks of every entity that has an object: onStart the first time, onUpdate every time. Entities may create and destroy entities
    // (including their own, through destroyLater) and attach objects while they run.
    void updateEntities(SceneImpl& scene, AssetsImpl& assets, const Input& input, double deltaTime, double time);

    // Calls onFixedUpdate on the entities that have started, `steps` times (once for every entity, then the next step). Before updateEntities in a frame.
    void runFixedUpdates(SceneImpl& scene, int steps);

} // Lens::Internal
