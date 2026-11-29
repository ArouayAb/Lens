#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace Zoom {

    // What the world methods need from an engine: to look at the scene (its entities as scene-file entries, where things are, what assets there are), to change it (a merge patch, spawn, destroy, load, save) and to place the camera. The engine
    // implements it (for Lens: internal/engine/zoom/ZoomWorldAdapter.hpp); the tests implement it with a small fake. Everything is called on the engine's thread, at the start of a frame, so an edit is never half way through a frame.
    // The parameters arrive checked against the schemas of the methods; the answers are the `result` of the method. A host says it cannot by throwing WorldFault.
    struct WorldFault : std::runtime_error {
        enum class Kind { BadEntity, BadParams, Unsupported };
        WorldFault(Kind kind, const std::string& message) : std::runtime_error(message), kind(kind) {}
        Kind kind;
    };

    class WorldHost {
    public:
        virtual ~WorldHost() = default;

        // --- looking ---
        // {total, offset, entities: [{id, name, parent?}]}, for `params` {nameContains?, component?, parent?, offset?, limit}.
        [[nodiscard]] virtual nlohmann::json list(const nlohmann::json& params) const = 0;
        // {entity, entry, unnamed, bounds?}: the entity as the entry of a scene file, for `params` {entity} or {name}.
        [[nodiscard]] virtual nlohmann::json get(const nlohmann::json& params) const = 0;
        // {hits: [{id, name, bounds, distance?}], truncated}, for `params` with one of near, box, ray, name, component and a limit.
        [[nodiscard]] virtual nlohmann::json query(const nlohmann::json& params) const = 0;
        // {entity, min, max}: the box of the entity in the world (the point of its place when it has no mesh).
        [[nodiscard]] virtual nlohmann::json bounds(uint32_t entity) const = 0;
        // {kind, names}: the names of the assets of a kind; and {counts, bytes}: how many there are and what they take.
        [[nodiscard]] virtual nlohmann::json assetsList(const std::string& kind) const = 0;
        [[nodiscard]] virtual nlohmann::json assetsStats() const = 0;

        // --- changing (the controller only) ---
        // Each returns the result of the method. Nothing is changed when one throws.
        virtual nlohmann::json set(uint32_t entity, const nlohmann::json& patch) = 0;
        virtual nlohmann::json spawn(const nlohmann::json& entry) = 0;
        virtual nlohmann::json destroy(uint32_t entity) = 0;
        virtual nlohmann::json sceneLoad(const std::string& path) = 0;
        virtual nlohmann::json sceneSave(const std::string& path) = 0;

        // --- the camera ---
        [[nodiscard]] virtual nlohmann::json cameraGet() const = 0;
        virtual nlohmann::json cameraSet(const nlohmann::json& params) = 0;    // {position, target, fov?}: the camera of the session from now on
        virtual nlohmann::json cameraFollow(const nlohmann::json& params) = 0; // {points: [{position, target, fov?}], framesPerSegment, loop?}
        virtual nlohmann::json cameraClear() = 0;                              // the scene's own active camera again
        [[nodiscard]] virtual nlohmann::json cameraRay(const nlohmann::json& params) const = 0; // {x, y, width?, height?}: the ray under a pixel and the first thing it hits

        // At the start of every frame, before the requests of the inspection point: a camera that follows a path moves one frame along it.
        virtual void atFrameStart() = 0;
    };

} // Zoom
