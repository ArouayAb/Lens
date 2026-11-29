#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <utility>
#include <vector>
#include <lens/Handles.hpp>
#include "engine/frame/CameraMath.hpp"
#include "engine/zoom/WorldMath.hpp"
#include "zoom/server/world/WorldHost.hpp"

namespace Lens::Internal {

    class AssetsImpl;
    class EntityTypeRegistry;
    class SceneImpl;

    // What the world methods of the inspection server ask of the engine: the scene's entities as entries of a scene file (see EntityJson), where they are, the assets, the edits of a merge patch, spawn, destroy, loading and saving
    // scene files inside one folder, and the camera of the session. Built only with LENS_INSPECT. It runs on the engine's thread, in the inspection point at the start of a frame, which is how an edit by a client and an edit by the game
    // never meet.
    class ZoomWorldAdapter final : public Zoom::WorldHost {
    public:
        // `sessionCamera` is where the camera of the session lives (the renderers read it); `pictureSize` says the size of the window, or a fixed one without; scene files are read and written only inside `sceneDirectory`.
        ZoomWorldAdapter(SceneImpl& scene, AssetsImpl& assets, const EntityTypeRegistry& types, std::optional<Camera>& sessionCamera, std::function<std::pair<uint32_t, uint32_t>()> pictureSize, std::filesystem::path sceneDirectory) :
            scene_(scene), assets_(assets), types_(types), sessionCamera_(sessionCamera), pictureSize_(std::move(pictureSize)), sceneDirectory_(std::move(sceneDirectory))
        {
        }

        [[nodiscard]] nlohmann::json list(const nlohmann::json& params) const override;
        [[nodiscard]] nlohmann::json get(const nlohmann::json& params) const override;
        [[nodiscard]] nlohmann::json query(const nlohmann::json& params) const override;
        [[nodiscard]] nlohmann::json bounds(uint32_t entity) const override;
        [[nodiscard]] nlohmann::json assetsList(const std::string& kind) const override;
        [[nodiscard]] nlohmann::json assetsStats() const override;
        nlohmann::json set(uint32_t entity, const nlohmann::json& patch) override;
        nlohmann::json spawn(const nlohmann::json& entry) override;
        nlohmann::json destroy(uint32_t entity) override;
        nlohmann::json sceneLoad(const std::string& path) override;
        nlohmann::json sceneSave(const std::string& path) override;
        [[nodiscard]] nlohmann::json cameraGet() const override;
        nlohmann::json cameraSet(const nlohmann::json& params) override;
        nlohmann::json cameraFollow(const nlohmann::json& params) override;
        nlohmann::json cameraClear() override;
        [[nodiscard]] nlohmann::json cameraRay(const nlohmann::json& params) const override;
        void atFrameStart() override;

        // The most entities a scene file may be saved with or a query goes through before it says it was cut: a scene of more than this is not an editing scene.
        static constexpr size_t maxSavedEntities = 100000;

    private:
        // A view on the way along a path.
        struct View {
            Vec3 position;
            Vec3 target;
            std::optional<float> fovDegrees;
        };
        struct Path {
            std::vector<View> views;
            uint32_t framesPerSegment{1};
            bool loop{false};
            uint64_t framesDone{0};
        };

        [[nodiscard]] EntityId checkedEntity(uint32_t id) const;
        [[nodiscard]] std::optional<WorldBox> boxOf(EntityId entity) const;
        [[nodiscard]] Camera currentCamera() const;
        [[nodiscard]] std::filesystem::path insideScenes(const std::string& path, bool forWriting) const;
        void applyView(const View& view);

        SceneImpl& scene_;
        AssetsImpl& assets_;
        const EntityTypeRegistry& types_;
        std::optional<Camera>& sessionCamera_;
        std::function<std::pair<uint32_t, uint32_t>()> pictureSize_;
        std::filesystem::path sceneDirectory_;
        std::optional<Path> path_;
    };

} // Lens::Internal
