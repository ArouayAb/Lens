#include "zoom/server/plan/SheetMethods.hpp"

#include <algorithm>
#include "zoom/server/capture/CaptureParams.hpp"
#include "zoom/server/capture/Sheet.hpp"
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        constexpr size_t maxSheetFrames = 64;
        constexpr uint64_t mostFramesBetween = 10'000'000; // as many as session.step runs at once
        constexpr double defaultScale = 0.25;

        // What the steps of the sheet share: the pictures taken so far, and the frames they were taken at.
        struct SheetState {
            std::vector<SheetCell> cells;
            Size cell{};
            uint32_t columns{0};
            bool label{true};
        };

        Json frameList(const std::vector<uint64_t>& frames)
        {
            Json list = Json::array();
            for (const uint64_t frame : frames) list.push_back(uint64Text(frame));
            return list;
        }

        // The frames the call asks for: those it lists, or `count` of them from the frame the engine is at, `every` frames apart.
        std::vector<uint64_t> framesAsked(const Json& params, uint64_t now)
        {
            if (params.contains("frames") == (params.contains("every") || params.contains("count"))) throw MethodError(ErrorCode::BadParams, "give the frames to take: `frames` (a list), or `every` and `count`");
            std::vector<uint64_t> frames;
            if (params.contains("frames")) {
                for (const Json& text : params["frames"]) {
                    uint64_t frame = 0;
                    if (!parseUint64Text(text.get<std::string>(), frame)) throw MethodError(ErrorCode::BadParams, "a frame is a whole number written as text, such as \"120\"");
                    if (!frames.empty() && frame <= frames.back()) throw MethodError(ErrorCode::BadParams, "the frames must rise: " + std::to_string(frame) + " comes after " + std::to_string(frames.back()));
                    frames.push_back(frame);
                }
            } else {
                if (!params.contains("every") || !params.contains("count")) throw MethodError(ErrorCode::BadParams, "`every` and `count` go together");
                for (uint64_t i = 0; i < params["count"].get<uint64_t>(); ++i) frames.push_back(now + i * params["every"].get<uint64_t>());
            }
            if (frames.front() < now) throw MethodError(ErrorCode::BadParams, "the engine is at frame " + std::to_string(now) + " and cannot go back to " + std::to_string(frames.front()) + ": ask for frames from now on", {{"frame", uint64Text(now)}});
            return frames;
        }

        ErrorCode codeNamed(const std::string& name)
        {
            for (const ErrorCode code : allErrorCodes()) {
                if (name == errorName(code)) return code;
            }
            return ErrorCode::Internal;
        }

    } // namespace

    void registerSheetMethods(MethodTable& table, PlanRunner& runner, FrameHost& frames, SessionHost& host)
    {
        const Json params = paramsWith({{"frames", {{"type", "array"}, {"minItems", 1}, {"maxItems", maxSheetFrames}, {"items", {{"type", "string"}, {"format", "uint64"}}}, {"description", "the frames to take, rising, the first not before the one the engine is at"}}},
                                        {"every", {{"type", "integer"}, {"minimum", 1}, {"maximum", mostFramesBetween}, {"description", "or: this many frames between pictures, starting with the frame the engine is at (with count)"}}},
                                        {"count", {{"type", "integer"}, {"minimum", 1}, {"maximum", maxSheetFrames}, {"description", "how many pictures (with every)"}}},
                                        {"columns", {{"type", "integer"}, {"minimum", 0}, {"maximum", 16}, {"description", "pictures in a row (default: as many as makes it nearly square)"}}},
                                        {"scale", {{"type", "number"}, {"minimum", 0.05}, {"maximum", 1.0}, {"description", "the size of each picture as a share of the window's, when width and height are not given (default 0.25)"}}},
                                        {"label", {{"type", "boolean"}, {"description", "write the frame number on each picture (default true)"}}}});
        const Json result = Json::parse(R"({"type":"object","required":["width","height","columns","rows","frames","frame","image"],"properties":{"width":{"type":"integer"},"height":{"type":"integer"},"columns":{"type":"integer"},"rows":{"type":"integer"},"frames":{"type":"array","items":{"type":"string"}},"frame":{"type":"string","format":"uint64"},"image":{"type":"object"}}})");
        const Json example = {{"params", {{"every", 10}, {"count", 4}}}, {"result", {{"width", 330}, {"height", 188}, {"columns", 2}, {"rows", 2}, {"frames", {"0", "10", "20", "30"}}, {"frame", "30"}, {"image", {{"blob", 0}}}}}};
        table.addCore(makeMethod("capture.sheet",
                                 "One picture of several frames of the run, the frame number on each (a contact sheet): the engine steps to each frame asked for (`frames`, or `count` of them `every` k from where it is), takes the picture there, and puts them in rows. Like a plan it is answered "
                                 "when the last is done, tells its progress, and can be cancelled; the engine is left paused at the last frame of the sheet (it cannot go back). It is the render of the scene, as capture.frame is. Needs the engine to be paused.",
                                 Role::Controller, params, result, Json::array({example}), {ErrorCode::NotPaused, ErrorCode::BadParams, ErrorCode::Unsupported, ErrorCode::Busy, ErrorCode::Cancelled, ErrorCode::TooLarge},
                                 [&runner, &frames, &host](const Request& request, CallContext& context) {
                                     if (const std::string why = frames.unsupportedReason(); !why.empty()) throw MethodError(ErrorCode::Unsupported, why);
                                     const uint64_t now = host.frame();
                                     const std::vector<uint64_t> wanted = framesAsked(request.params, now);
                                     auto state = std::make_shared<SheetState>();
                                     if (request.params.contains("width") || request.params.contains("height")) {
                                         state->cell = pictureSize(frames, request.params);
                                     } else {
                                         const Size full = pictureSize(frames, request.params);
                                         const double scale = request.params.value("scale", defaultScale);
                                         state->cell = {std::max<uint32_t>(smallestPictureSide, static_cast<uint32_t>(full.width * scale)), std::max<uint32_t>(smallestPictureSide, static_cast<uint32_t>(full.height * scale))};
                                     }
                                     state->columns = request.params.value("columns", 0u);
                                     state->label = request.params.value("label", true);
                                     try {
                                         static_cast<void>(layoutSheet(wanted.size(), state->cell.width, state->cell.height, state->columns)); // refuse a sheet that is too big before anything runs
                                     } catch (const std::invalid_argument& error) {
                                         throw MethodError(ErrorCode::BadParams, error.what());
                                     }
                                     Plan plan;
                                     uint64_t at = now;
                                     for (const uint64_t target : wanted) {
                                         if (target - at > mostFramesBetween) throw MethodError(ErrorCode::BadParams, "frames " + std::to_string(at) + " and " + std::to_string(target) + " are more than " + std::to_string(mostFramesBetween) + " frames apart");
                                         if (target > at) plan.steps.push_back({"session.step", {{"frames", target - at}}, "step", {}});
                                         at = target;
                                         plan.steps.push_back({"", Json::object(), "capture", [state, &frames, target] {
                                                                   state->cells.push_back({frames.capture(state->cell.width, state->cell.height), target});
                                                                   return Json{{"frame", uint64Text(target)}};
                                                               }});
                                     }
                                     const bool labels = state->label;
                                     runner.start(std::move(plan), context.connection, context.cancelled,
                                                  [state, &frames, &host, labels, wanted](const Json& answer, std::vector<Blob>&, uint64_t owner, const PlanRunner::Hooks& hooks) {
                                                      if (!answer["ok"].get<bool>()) { // a step failed: the sheet says which and why, with what was taken
                                                          Json failed = Json::object();
                                                          for (const Json& entry : answer["results"]) {
                                                              if (!entry["ok"].get<bool>()) {
                                                                  failed = entry["error"];
                                                                  break;
                                                              }
                                                          }
                                                          hooks.fail(owner, {codeNamed(failed.value("code", std::string("internal"))), "the sheet could not be made: " + failed.value("message", std::string("a step failed")), {{"taken", state->cells.size()}, {"frame", uint64Text(host.frame())}}});
                                                          return;
                                                      }
                                                      const Image sheet = composeSheet(state->cells, state->columns, labels);
                                                      const SheetLayout layout = layoutSheet(state->cells.size(), state->cell.width, state->cell.height, state->columns);
                                                      HandlerResult done;
                                                      done.result = {{"width", sheet.width}, {"height", sheet.height}, {"columns", layout.columns}, {"rows", layout.rows}, {"frames", frameList(wanted)}, {"frame", uint64Text(host.frame())}, {"image", {{"blob", 0}}}};
                                                      done.blobs.push_back({"image/png", frames.encodePng(sheet)});
                                                      hooks.finish(owner, done);
                                                  });
                                     HandlerResult started;
                                     started.deferred = true;
                                     return started;
                                 }));
    }

} // Zoom
