#include "engine/zoom/ZoomWorldAdapter.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/frame/SceneCamera.hpp"
#include "engine/scene/EntityJson.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/scene/SceneLoader.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;
        using Fault = Zoom::WorldFault;

        constexpr size_t defaultPage = 100; // a page of a list and the hits of a query when the client says no limit (the methods' schemas say 100)
        constexpr const char* jsonSuffix = ".json";

        Json arrayOf(const Vec3& v) { return Json::array({v.x, v.y, v.z}); }
        Vec3 vec3Of(const Json& v) { return {v[0].get<float>(), v[1].get<float>(), v[2].get<float>()}; }
        Json boxJson(const WorldBox& box) { return {{"min", arrayOf(box.min)}, {"max", arrayOf(box.max)}}; }

        // Which part an entity has, by the name a scene file gives it: `kind` is the part to look for.
        struct PartName {
            const char* name;
            ComponentKind kind;
        };
        constexpr PartName partNames[] = {{"mesh", ComponentKind::MeshRenderer}, {"camera", ComponentKind::Camera}, {"light", ComponentKind::DirectionalLight}, {"pointLight", ComponentKind::PointLight},
                                          {"spotLight", ComponentKind::SpotLight}, {"lightProbeVolume", ComponentKind::LightProbeVolume}, {"collider", ComponentKind::Collider},
                                          {"rigidBody", ComponentKind::RigidBody}, {"audioSource", ComponentKind::AudioSource}, {"particleEmitter", ComponentKind::ParticleEmitter}};

        ComponentKind kindNamed(const std::string& name)
        {
            for (const PartName& part : partNames) {
                if (name == part.name) return part.kind;
            }
            throw Fault(Fault::Kind::BadParams, "there is no part called '" + name + "' (use mesh, camera, light, pointLight, spotLight, lightProbeVolume, collider, rigidBody, audioSource or particleEmitter)");
        }

        // Runs `change` and says every refusal of the scene loader as the refusal of the call.
        template <typename Change>
        auto readerFault(Change&& change) -> decltype(change())
        {
            try {
                return change();
            } catch (const std::runtime_error& error) {
                throw Fault(Fault::Kind::BadParams, error.what());
            }
        }

        std::vector<EntityId> allEntities(const SceneImpl& scene)
        {
            std::vector<EntityId> all;
            scene.forEach([&](EntityId entity) { all.push_back(entity); });
            std::sort(all.begin(), all.end(), [](EntityId a, EntityId b) { return a.id < b.id; });
            return all;
        }

        size_t depthOf(const SceneImpl& scene, EntityId entity)
        {
            size_t depth = 0;
            for (EntityId at = scene.parent(entity); !at.isNull(); at = scene.parent(at)) ++depth;
            return depth;
        }

    } // namespace

    EntityId ZoomWorldAdapter::checkedEntity(uint32_t id) const
    {
        const EntityId entity{id};
        if (!scene_.exists(entity)) throw Fault(Fault::Kind::BadEntity, "there is no entity " + std::to_string(id) + ": world.list shows the ones there are");
        return entity;
    }

    std::optional<WorldBox> ZoomWorldAdapter::boxOf(EntityId entity) const
    {
        const MeshRenderer* mesh = scene_.component<MeshRenderer>(entity);
        Vec3 low;
        Vec3 high;
        if (mesh == nullptr || !assets_.meshBounds(mesh->mesh, &low, &high)) return std::nullopt;
        return transformedBox({low, high}, scene_.worldMatrix(entity));
    }

    Json ZoomWorldAdapter::list(const Json& params) const
    {
        const std::string contains = params.value("nameContains", std::string{});
        const std::optional<ComponentKind> kind = params.contains("component") ? std::optional<ComponentKind>(kindNamed(params["component"].get<std::string>())) : std::nullopt;
        const std::optional<EntityId> parent = params.contains("parent") ? std::optional<EntityId>(checkedEntity(params["parent"].get<uint32_t>())) : std::nullopt;
        const size_t offset = params.value("offset", static_cast<size_t>(0));
        const size_t limit = params.value("limit", defaultPage);
        size_t total = 0;
        Json entities = Json::array();
        for (const EntityId entity : allEntities(scene_)) {
            const std::string name = scene_.name(entity);
            if (!contains.empty() && name.find(contains) == std::string::npos) continue;
            if (kind && scene_.findComponent(entity, *kind) == nullptr) continue;
            if (parent && scene_.parent(entity) != *parent) continue;
            if (total++ < offset || entities.size() >= limit) continue;
            Json row = {{"id", entity.id}, {"name", name}};
            if (const EntityId up = scene_.parent(entity); !up.isNull()) row["parent"] = up.id;
            entities.push_back(std::move(row));
        }
        return {{"total", total}, {"offset", offset}, {"entities", std::move(entities)}};
    }

    Json ZoomWorldAdapter::get(const Json& params) const
    {
        if (params.contains("entity") == params.contains("name")) throw Fault(Fault::Kind::BadParams, "give the entity, or its name, and not both");
        EntityId entity;
        if (params.contains("entity")) {
            entity = checkedEntity(params["entity"].get<uint32_t>());
        } else {
            const std::string name = params["name"].get<std::string>();
            entity = scene_.find(name.c_str());
            if (entity.isNull()) throw Fault(Fault::Kind::BadEntity, "there is no entity named '" + name + "': world.list {nameContains} finds names");
        }
        EntityEntry entry = entityToJson(scene_, assets_, entity);
        Json result = {{"entity", entity.id}, {"entry", std::move(entry.json)}, {"unnamed", std::move(entry.unnamed)}};
        if (const std::optional<WorldBox> box = boxOf(entity)) result["bounds"] = boxJson(*box);
        return result;
    }

    Json ZoomWorldAdapter::bounds(uint32_t id) const
    {
        const EntityId entity = checkedEntity(id);
        const std::optional<WorldBox> box = boxOf(entity);
        const Vec3 place = scene_.worldTransform(entity).position;
        const WorldBox shown = box ? *box : WorldBox{place, place};
        Json result = boxJson(shown);
        result["entity"] = id;
        return result;
    }

    Json ZoomWorldAdapter::query(const Json& params) const
    {
        const int ways = static_cast<int>(params.contains("near")) + params.contains("box") + params.contains("ray") + params.contains("name") + params.contains("component");
        if (ways != 1) throw Fault(Fault::Kind::BadParams, "give one way to look: near, box, ray, name or component");
        const size_t limit = params.value("limit", defaultPage);
        struct Hit {
            EntityId entity;
            WorldBox box;
            std::optional<float> distance;
        };
        std::vector<Hit> hits;
        const std::optional<ComponentKind> kind = params.contains("component") ? std::optional<ComponentKind>(kindNamed(params["component"].get<std::string>())) : std::nullopt;
        for (const EntityId entity : allEntities(scene_)) {
            const Vec3 place = scene_.worldTransform(entity).position;
            const WorldBox box = boxOf(entity).value_or(WorldBox{place, place});
            if (params.contains("near")) {
                const float distance = distanceToBox(vec3Of(params["near"]["point"]), box);
                if (distance <= params["near"]["radius"].get<float>()) hits.push_back({entity, box, distance});
            } else if (params.contains("box")) {
                if (boxesTouch(box, {vec3Of(params["box"]["min"]), vec3Of(params["box"]["max"])})) hits.push_back({entity, box, std::nullopt});
            } else if (params.contains("ray")) {
                const std::optional<float> along = rayHitsBox(vec3Of(params["ray"]["origin"]), vec3Of(params["ray"]["direction"]), box);
                if (along) hits.push_back({entity, box, *along});
            } else if (params.contains("name")) {
                if (std::string(scene_.name(entity)).find(params["name"].get<std::string>()) != std::string::npos) hits.push_back({entity, box, std::nullopt});
            } else if (scene_.findComponent(entity, *kind) != nullptr) {
                hits.push_back({entity, box, std::nullopt});
            }
        }
        if (params.contains("near") || params.contains("ray")) std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return *a.distance < *b.distance; });
        Json rows = Json::array();
        for (size_t i = 0; i < hits.size() && i < limit; ++i) {
            Json row = {{"id", hits[i].entity.id}, {"name", scene_.name(hits[i].entity)}, {"bounds", boxJson(hits[i].box)}};
            if (hits[i].distance) row["distance"] = *hits[i].distance;
            rows.push_back(std::move(row));
        }
        return {{"hits", std::move(rows)}, {"truncated", hits.size() > limit}};
    }

    Json ZoomWorldAdapter::assetsList(const std::string& kind) const
    {
        try {
            return {{"kind", kind}, {"names", assets_.assetNames(kind)}};
        } catch (const std::invalid_argument& error) {
            throw Fault(Fault::Kind::BadParams, error.what());
        }
    }

    Json ZoomWorldAdapter::assetsStats() const
    {
        return {{"counts", {{"mesh", assets_.meshCount()}, {"material", assets_.materialCount()}, {"texture", assets_.textureCount()}, {"environment", assets_.environmentCount()}, {"sound", assets_.soundCount()}, {"font", assets_.fontCount()}}},
                {"bytes", {{"mesh", assets_.meshBytes()}, {"texture", assets_.textureBytes()}}}};
    }

    Json ZoomWorldAdapter::set(uint32_t id, const Json& patch)
    {
        const EntityId entity = checkedEntity(id);
        readerFault([&] { patchEntity(patch, entity, scene_, assets_, types_); return 0; });
        return {{"entity", id}, {"entry", entityToJson(scene_, assets_, entity).json}};
    }

    Json ZoomWorldAdapter::spawn(const Json& entry)
    {
        if (!entry.is_object()) throw Fault(Fault::Kind::BadParams, "an entity is an object: the entry of a scene file");
        const EntityId entity = readerFault([&] { return spawnEntity(entry, scene_, assets_, types_); });
        return {{"entity", entity.id}};
    }

    Json ZoomWorldAdapter::destroy(uint32_t id)
    {
        const EntityId entity = checkedEntity(id);
        scene_.destroy(entity);
        return {{"entity", id}};
    }

    std::filesystem::path ZoomWorldAdapter::insideScenes(const std::string& path, bool forWriting) const
    {
        const std::filesystem::path relative(path);
        const bool escapes = relative.is_absolute() || std::any_of(relative.begin(), relative.end(), [](const std::filesystem::path& part) { return part == ".."; });
        if (escapes || relative.extension() != jsonSuffix) {
            throw Fault(Fault::Kind::BadParams, "a scene file is a relative path to a .json file inside the folder of scenes (" + sceneDirectory_.string() + "), with no `..`: '" + path + "' is not");
        }
        const std::filesystem::path full = sceneDirectory_ / relative;
        if (!forWriting && !std::filesystem::is_regular_file(full)) throw Fault(Fault::Kind::BadParams, "there is no scene file '" + path + "' in " + sceneDirectory_.string());
        return full;
    }

    Json ZoomWorldAdapter::sceneLoad(const std::string& path)
    {
        const std::filesystem::path file = insideScenes(path, false);
        const size_t created = readerFault([&] { return loadSceneFile(file, scene_, assets_, types_); });
        return {{"entities", created}};
    }

    Json ZoomWorldAdapter::sceneSave(const std::string& path)
    {
        const std::filesystem::path file = insideScenes(path, true);
        std::vector<EntityId> entities = allEntities(scene_);
        if (entities.size() > maxSavedEntities) throw Fault(Fault::Kind::BadParams, "the scene has more than " + std::to_string(maxSavedEntities) + " entities: too many to save as one file");
        // A file names an entity's parent, which must be made before it: the ones that hang from nothing come first.
        std::stable_sort(entities.begin(), entities.end(), [&](EntityId a, EntityId b) { return depthOf(scene_, a) < depthOf(scene_, b); });
        Json root = sceneSettingsJson(scene_);
        root["entities"] = Json::array();
        for (const EntityId entity : entities) root["entities"].push_back(entityToJson(scene_, assets_, entity).json);
        std::error_code ignored;
        std::filesystem::create_directories(file.parent_path(), ignored);
        std::ofstream out(file);
        if (!out) throw Fault(Fault::Kind::Unsupported, "the scene file " + file.string() + " cannot be written");
        out << root.dump(2) << '\n';
        return {{"entities", entities.size()}, {"path", path}};
    }

    Camera ZoomWorldAdapter::currentCamera() const
    {
        return sessionCamera_ ? *sessionCamera_ : sceneCamera(scene_);
    }

    Json ZoomWorldAdapter::cameraGet() const
    {
        const Camera camera = currentCamera();
        return {{"source", path_ ? "path" : sessionCamera_ ? "session" : "scene"}, {"position", arrayOf(camera.position)}, {"target", arrayOf(camera.target)}, {"fov", camera.fovY.degrees()}, {"near", camera.nearPlane}, {"far", camera.farPlane}};
    }

    void ZoomWorldAdapter::applyView(const View& view)
    {
        Camera camera = currentCamera();
        camera.position = view.position;
        camera.target = view.target;
        if (view.fovDegrees) camera.fovY = Angle::degrees(*view.fovDegrees);
        if (length(view.target - view.position) < std::numeric_limits<float>::epsilon()) throw Fault(Fault::Kind::BadParams, "the camera cannot look at its own place: position and target must differ");
        sessionCamera_ = camera;
    }


    Json ZoomWorldAdapter::cameraSet(const Json& params)
    {
        path_.reset();
        applyView({vec3Of(params["position"]), vec3Of(params["target"]), params.contains("fov") ? std::optional<float>(params["fov"].get<float>()) : std::nullopt});
        return cameraGet();
    }

    Json ZoomWorldAdapter::cameraFollow(const Json& params)
    {
        Path path;
        for (const Json& point : params["points"]) {
            path.views.push_back({vec3Of(point["position"]), vec3Of(point["target"]), point.contains("fov") ? std::optional<float>(point["fov"].get<float>()) : std::nullopt});
        }
        path.framesPerSegment = params["framesPerSegment"].get<uint32_t>();
        path.loop = params.value("loop", false);
        applyView(path.views.front()); // refuses a view that looks at itself, and puts the camera at the start
        path_ = std::move(path);
        return cameraGet();
    }

    Json ZoomWorldAdapter::cameraClear()
    {
        path_.reset();
        sessionCamera_.reset();
        return cameraGet();
    }

    void ZoomWorldAdapter::atFrameStart()
    {
        if (!path_) return;
        Path& path = *path_;
        const size_t segments = path.views.size() - 1;
        const uint64_t total = static_cast<uint64_t>(segments) * path.framesPerSegment;
        uint64_t at = path.framesDone++;
        if (at >= total) at = path.loop ? at % total : total;
        const size_t segment = std::min<uint64_t>(at / path.framesPerSegment, segments - 1);
        const float along = at >= total ? 1.0f : static_cast<float>(at % path.framesPerSegment) / static_cast<float>(path.framesPerSegment);
        const View& from = path.views[segment];
        const View& to = path.views[segment + 1];
        View view{from.position + (to.position - from.position) * along, from.target + (to.target - from.target) * along, std::nullopt};
        if (from.fovDegrees && to.fovDegrees) view.fovDegrees = *from.fovDegrees + (*to.fovDegrees - *from.fovDegrees) * along;
        else if (to.fovDegrees || from.fovDegrees) view.fovDegrees = from.fovDegrees ? *from.fovDegrees : *to.fovDegrees;
        try {
            applyView(view);
        } catch (const Fault&) {
            // a point of the path that looks at itself: the camera stays where it was this frame
        }
    }

    Json ZoomWorldAdapter::cameraRay(const Json& params) const
    {
        const auto [windowWidth, windowHeight] = pictureSize_();
        const uint32_t width = params.value("width", windowWidth);
        const uint32_t height = params.value("height", windowHeight);
        const uint32_t x = params["x"].get<uint32_t>();
        const uint32_t y = params["y"].get<uint32_t>();
        if (x >= width || y >= height) throw Fault(Fault::Kind::BadParams, "the pixel (" + std::to_string(x) + ", " + std::to_string(y) + ") is not inside a picture of " + std::to_string(width) + " by " + std::to_string(height));
        const Camera camera = currentCamera();
        const Vec3 forward = normalize(camera.target - camera.position);
        const Vec3 right = normalize(cross(forward, camera.up));
        const Vec3 up = cross(right, forward);
        const float tanHalf = std::tan(camera.fovY.radians() / 2.0f);
        const float aspect = static_cast<float>(width) / static_cast<float>(height);
        const float ndcX = 2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 1.0f;
        const float ndcY = 1.0f - 2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
        const Vec3 direction = normalize(forward + right * (ndcX * tanHalf * aspect) + up * (ndcY * tanHalf));
        Json result = {{"origin", arrayOf(camera.position)}, {"direction", arrayOf(direction)}, {"width", width}, {"height", height}};
        std::optional<float> nearest;
        EntityId first;
        for (const EntityId entity : allEntities(scene_)) {
            const std::optional<WorldBox> box = boxOf(entity);
            if (!box) continue;
            const std::optional<float> along = rayHitsBox(camera.position, direction, *box);
            if (along && (!nearest || *along < *nearest)) {
                nearest = along;
                first = entity;
            }
        }
        if (nearest) result["hit"] = {{"entity", first.id}, {"name", scene_.name(first)}, {"distance", *nearest}, {"point", arrayOf(camera.position + direction * *nearest)}};
        return result;
    }

} // Lens::Internal
