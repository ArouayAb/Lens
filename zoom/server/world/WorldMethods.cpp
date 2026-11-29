#include "zoom/server/world/WorldMethods.hpp"

#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // The limits of what a client may ask: how many entities a page or a query gives, how many points a path has, how long a name or a path is.
        constexpr size_t maxPage = 500;
        constexpr size_t maxPathPoints = 256;
        constexpr size_t maxFramesPerSegment = 100000;
        constexpr size_t maxNameLength = 256;
        constexpr size_t maxFilePathLength = 256;

        Json entitySchema(const char* what) { return {{"type", "integer"}, {"minimum", 0}, {"description", what}}; }
        Json vector3(const char* what) { return {{"type", "array"}, {"minItems", 3}, {"maxItems", 3}, {"items", {{"type", "number"}}}, {"description", what}}; }
        Json text(const char* what) { return {{"type", "string"}, {"minLength", 1}, {"maxLength", maxNameLength}, {"description", what}}; }
        Json object(const Json& properties, const std::vector<std::string>& required = {})
        {
            Json schema = {{"type", "object"}, {"additionalProperties", false}, {"properties", properties}};
            if (!required.empty()) schema["required"] = required;
            return schema;
        }
        const Json anyObject = {{"type", "object"}};

        // A host's refusal is the error of the call, with the right code.
        template <typename Call>
        HandlerResult answered(Call&& call)
        {
            try {
                return HandlerResult{call(), {}, false};
            } catch (const WorldFault& fault) {
                switch (fault.kind) {
                    case WorldFault::Kind::BadEntity: throw MethodError(ErrorCode::BadEntity, fault.what());
                    case WorldFault::Kind::Unsupported: throw MethodError(ErrorCode::Unsupported, fault.what());
                    case WorldFault::Kind::BadParams: break;
                }
                throw MethodError(ErrorCode::BadParams, fault.what());
            }
        }

        // The edit that was made, told to whoever listens.
        void tell(const EventSink& events, const char* method, Json data)
        {
            if (events) {
                data["method"] = method;
                events("edit", std::move(data));
            }
        }

        void addLooking(MethodTable& table, WorldHost& world)
        {
            const Json page = object({{"nameContains", text("only entities whose name has this text in it")}, {"component", text("only entities that have this part (camera, light, pointLight, spotLight, lightProbeVolume, collider, rigidBody, audioSource, particleEmitter, mesh)")},
                                      {"parent", entitySchema("only the children of this entity")}, {"offset", {{"type", "integer"}, {"minimum", 0}}}, {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", maxPage}, {"description", "default 100"}}}});
            table.addCore(makeMethod("world.list", "Lists the entities of the scene (ids, names and parents), a page at a time, with a filter on the name, on a part they have or on their parent.", Role::Observer, page,
                                     Json::parse(R"({"type":"object","required":["total","offset","entities"],"properties":{"total":{"type":"integer"},"offset":{"type":"integer"},"entities":{"type":"array","items":{"type":"object"}}}})"),
                                     Json::array({{{"params", {{"limit", 10}}}, {"result", {{"total", 1}, {"offset", 0}, {"entities", {{{"id", 3}, {"name", "Floor"}}}}}}}}), {ErrorCode::BadParams},
                                     [&world](const Request& request, CallContext&) { return answered([&] { return world.list(request.params); }); }));

            table.addCore(makeMethod("world.get", "One entity as the entry of a scene file: its name, parent, transform (position, rotation in degrees, scale) and the parts it has, with the same names and shapes a scene file uses. What a file cannot name (a mesh made in code with no name) is in `unnamed`; a behaviour is told by its type only.",
                                     Role::Observer, object({{"entity", entitySchema("the entity")}, {"name", text("or its name (the first entity of that name)")}}),
                                     Json::parse(R"({"type":"object","required":["entity","entry","unnamed"],"properties":{"entity":{"type":"integer"},"entry":{"type":"object"},"unnamed":{"type":"array","items":{"type":"string"}},"bounds":{"type":"object"}}})"),
                                     Json::array({{{"params", {{"name", "Floor"}}}, {"result", {{"entity", 3}, {"entry", {{"name", "Floor"}}}, {"unnamed", Json::array()}}}}}), {ErrorCode::BadEntity, ErrorCode::BadParams},
                                     [&world](const Request& request, CallContext&) { return answered([&] { return world.get(request.params); }); }));

            const Json near = object({{"point", vector3("the middle")}, {"radius", {{"type", "number"}, {"minimum", 0}}}}, {"point", "radius"});
            const Json box = object({{"min", vector3("the low corner")}, {"max", vector3("the high corner")}}, {"min", "max"});
            const Json ray = object({{"origin", vector3("where it starts")}, {"direction", vector3("which way it goes")}}, {"origin", "direction"});
            table.addCore(makeMethod("world.query", "Finds entities, with their boxes in the world: those near a point (their box is within the radius), those whose box touches a box or is hit by a ray (nearest first), by a name that has this text, or that have a part. Give one way to look.",
                                     Role::Observer, object({{"near", near}, {"box", box}, {"ray", ray}, {"name", text("the name has this text in it")}, {"component", text("the entity has this part")}, {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", maxPage}}}}),
                                     Json::parse(R"({"type":"object","required":["hits","truncated"],"properties":{"hits":{"type":"array","items":{"type":"object"}},"truncated":{"type":"boolean"}}})"),
                                     Json::array({{{"params", {{"near", {{"point", {0, 0, 0}}, {"radius", 5}}}}}, {"result", {{"hits", Json::array()}, {"truncated", false}}}}}), {ErrorCode::BadParams},
                                     [&world](const Request& request, CallContext&) { return answered([&] { return world.query(request.params); }); }));

            table.addCore(makeMethod("world.bounds", "The box of an entity in the world, from the public bounds of its mesh, its place and its scale (the point of its place when it has no mesh).", Role::Observer, object({{"entity", entitySchema("the entity")}}, {"entity"}),
                                     Json::parse(R"({"type":"object","required":["entity","min","max"],"properties":{"entity":{"type":"integer"},"min":{"type":"array"},"max":{"type":"array"}}})"),
                                     Json::array({{{"params", {{"entity", 0}}}, {"result", {{"entity", 0}, {"min", {0, 0, 0}}, {"max", {1, 1, 1}}}}}}), {ErrorCode::BadEntity},
                                     [&world](const Request& request, CallContext&) { return answered([&] { return world.bounds(request.params["entity"].get<uint32_t>()); }); }));

            table.addCore(makeMethod("assets.list", "The names of the assets of one kind (mesh, material, texture, environment, sound, font), sorted.", Role::Observer,
                                     object({{"kind", {{"enum", {"mesh", "material", "texture", "environment", "sound", "font"}}}}}, {"kind"}),
                                     Json::parse(R"({"type":"object","required":["kind","names"],"properties":{"kind":{"type":"string"},"names":{"type":"array","items":{"type":"string"}}}})"),
                                     Json::array({{{"params", {{"kind", "mesh"}}}, {"result", {{"kind", "mesh"}, {"names", {"cube"}}}}}}), {ErrorCode::BadParams},
                                     [&world](const Request& request, CallContext&) { return answered([&] { return world.assetsList(request.params["kind"].get<std::string>()); }); }));

            table.addCore(makeMethod("assets.stats", "How many assets there are of each kind, and the memory the meshes and textures take on the GPU.", Role::Observer, object(Json::object()), anyObject,
                                     Json::array({{{"params", Json::object()}, {"result", {{"counts", Json::object()}}}}}), {},
                                     [&world](const Request&, CallContext&) { return answered([&] { return world.assetsStats(); }); }));
        }

        void addEditing(MethodTable& table, WorldHost& world, const EventSink& events)
        {
            table.addCore(makeMethod("world.set", "Changes an entity by a merge patch of its entry: an object member is merged into the part, a `null` takes the part away, anything else replaces it. The patch is read by the scene loader's own readers, so what a file refuses is refused here, and "
                                     "nothing changes when it is refused. The name, the parent and the type cannot be changed. Made when the request runs, at the start of a frame; told as an `edit` event.",
                                     Role::Controller, object({{"entity", entitySchema("the entity")}, {"patch", anyObject}}, {"entity", "patch"}), anyObject,
                                     Json::array({{{"params", {{"entity", 0}, {"patch", {{"transform", {{"position", {0, 1, 0}}}}}}}}, {"result", {{"entity", 0}}}}}), {ErrorCode::BadEntity, ErrorCode::BadParams},
                                     [&world, events](const Request& request, CallContext&) {
                                         HandlerResult result = answered([&] { return world.set(request.params["entity"].get<uint32_t>(), request.params["patch"]); });
                                         tell(events, "world.set", {{"entity", request.params["entity"]}, {"patch", request.params["patch"]}});
                                         return result;
                                     }));

            table.addCore(makeMethod("world.spawn", "Makes an entity from the entry of a scene file (the same description world.get gives). Its parent, mesh, material and sound are named and must exist. Told as an `edit` event.", Role::Controller,
                                     object({{"entry", anyObject}}, {"entry"}), Json::parse(R"({"type":"object","required":["entity"],"properties":{"entity":{"type":"integer"}}})"),
                                     Json::array({{{"params", {{"entry", {{"name", "Lamp"}, {"pointLight", {{"intensity", 5}}}}}}}, {"result", {{"entity", 1}}}}}), {ErrorCode::BadParams},
                                     [&world, events](const Request& request, CallContext&) {
                                         HandlerResult result = answered([&] { return world.spawn(request.params["entry"]); });
                                         tell(events, "world.spawn", {{"entity", result.result["entity"]}, {"entry", request.params["entry"]}});
                                         return result;
                                     }));

            table.addCore(makeMethod("world.destroy", "Destroys an entity and its children. Told as an `edit` event.", Role::Controller, object({{"entity", entitySchema("the entity")}}, {"entity"}), anyObject,
                                     Json::array({{{"params", {{"entity", 0}}}, {"result", {{"entity", 0}}}}}), {ErrorCode::BadEntity},
                                     [&world, events](const Request& request, CallContext&) {
                                         HandlerResult result = answered([&] { return world.destroy(request.params["entity"].get<uint32_t>()); });
                                         tell(events, "world.destroy", {{"entity", request.params["entity"]}});
                                         return result;
                                     }));

            const Json path = {{"type", "string"}, {"minLength", 1}, {"maxLength", maxFilePathLength}, {"description", "a relative path to a .json file, inside the folder of scenes of the engine (--inspect-scenes DIR, default: scenes); no `..`"}};
            table.addCore(makeMethod("scene.load", "Loads a scene file into the scene (its entities are added to the ones there are: destroy them first for a fresh scene). The path is inside the engine's folder of scenes. Told as an `edit` event.", Role::Controller,
                                     object({{"path", path}}, {"path"}), anyObject, Json::array({{{"params", {{"path", "level1.json"}}}, {"result", {{"entities", 12}}}}}), {ErrorCode::BadParams},
                                     [&world, events](const Request& request, CallContext&) {
                                         HandlerResult result = answered([&] { return world.sceneLoad(request.params["path"].get<std::string>()); });
                                         tell(events, "scene.load", {{"path", request.params["path"]}});
                                         return result;
                                     }));
            table.addCore(makeMethod("scene.save", "Writes the entities of the scene (and the ambient light and fog) as a scene file, in the engine's folder of scenes. Assets are not written: meshes, materials and sounds are named, and must exist where it is loaded; a behaviour is written by its type only.",
                                     Role::Controller, object({{"path", path}}, {"path"}), anyObject, Json::array({{{"params", {{"path", "saved.json"}}}, {"result", {{"entities", 12}}}}}), {ErrorCode::BadParams},
                                     [&world](const Request& request, CallContext&) { return answered([&] { return world.sceneSave(request.params["path"].get<std::string>()); }); }));
        }

        void addCamera(MethodTable& table, WorldHost& world, const EventSink& events)
        {
            const Json view = {{"position", vector3("where the camera is")}, {"target", vector3("what it looks at")}, {"fov", {{"type", "number"}, {"minimum", 1}, {"maximum", 170}, {"description", "the vertical opening in degrees (default: the scene camera's)"}}}};
            table.addCore(makeMethod("camera.get", "The camera the engine draws from now: its position, what it looks at, its opening, and whether it is the camera of the scene or the one of this session.", Role::Observer, object(Json::object()), anyObject,
                                     Json::array({{{"params", Json::object()}, {"result", {{"source", "scene"}}}}}), {}, [&world](const Request&, CallContext&) { return answered([&] { return world.cameraGet(); }); }));
            table.addCore(makeMethod("camera.set", "Draws from this camera instead of the scene's, until camera.clear. Captures and measurements use it too.", Role::Controller, object(view, {"position", "target"}), anyObject,
                                     Json::array({{{"params", {{"position", {0, 5, 5}}, {"target", {0, 0, 0}}}}, {"result", {{"source", "session"}}}}}), {ErrorCode::BadParams},
                                     [&world, events](const Request& request, CallContext&) {
                                         HandlerResult result = answered([&] { return world.cameraSet(request.params); });
                                         tell(events, "camera.set", request.params);
                                         return result;
                                     }));
            const Json path = {{"type", "array"}, {"minItems", 2}, {"maxItems", maxPathPoints}, {"items", object(view, {"position", "target"})}, {"description", "the views the camera passes through, in order"}};
            table.addCore(makeMethod("camera.follow", "Moves the camera along a path, one frame at a time from the next frame: `framesPerSegment` frames between one view and the next, straight lines for the place and the target. It stays at the last view, or goes round again with `loop`. camera.set or camera.clear ends it.",
                                     Role::Controller, object({{"points", path}, {"framesPerSegment", {{"type", "integer"}, {"minimum", 1}, {"maximum", maxFramesPerSegment}}}, {"loop", {{"type", "boolean"}}}}, {"points", "framesPerSegment"}), anyObject,
                                     Json::array({{{"params", {{"points", {{{"position", {0, 5, 5}}, {"target", {0, 0, 0}}}, {{"position", {5, 5, 0}}, {"target", {0, 0, 0}}}}}, {"framesPerSegment", 60}}}, {"result", {{"source", "session"}}}}}), {ErrorCode::BadParams},
                                     [&world, events](const Request& request, CallContext&) {
                                         HandlerResult result = answered([&] { return world.cameraFollow(request.params); });
                                         tell(events, "camera.follow", {{"points", request.params["points"].size()}});
                                         return result;
                                     }));
            table.addCore(makeMethod("camera.clear", "Goes back to the camera of the scene.", Role::Controller, object(Json::object()), anyObject, Json::array({{{"params", Json::object()}, {"result", {{"source", "scene"}}}}}), {},
                                     [&world, events](const Request&, CallContext&) {
                                         HandlerResult result = answered([&] { return world.cameraClear(); });
                                         tell(events, "camera.clear", Json::object());
                                         return result;
                                     }));
            const Json pixel = {{"type", "integer"}, {"minimum", 0}, {"maximum", 16384}};
            table.addCore(makeMethod("camera.ray", "The ray under a pixel of a picture (x and y from the top left; width and height default to the window's) and the first entity with a mesh that it hits: its id, the distance and the point.", Role::Observer,
                                     object({{"x", pixel}, {"y", pixel}, {"width", {{"type", "integer"}, {"minimum", 1}, {"maximum", 16384}}}, {"height", {{"type", "integer"}, {"minimum", 1}, {"maximum", 16384}}}}, {"x", "y"}),
                                     Json::parse(R"({"type":"object","required":["origin","direction"],"properties":{"origin":{"type":"array"},"direction":{"type":"array"},"hit":{"type":"object"}}})"),
                                     Json::array({{{"params", {{"x", 10}, {"y", 10}}}, {"result", {{"origin", {0, 1, 4}}, {"direction", {0, 0, -1}}}}}}), {ErrorCode::BadParams},
                                     [&world](const Request& request, CallContext&) { return answered([&] { return world.cameraRay(request.params); }); }));
        }

    } // namespace

    void registerWorldMethods(MethodTable& table, WorldHost& world, EventSink events)
    {
        addLooking(table, world);
        addEditing(table, world, events);
        addCamera(table, world, events);
    }

} // Zoom
