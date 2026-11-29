#include "zoom/server/Inspector.hpp"

#include <chrono>

#include "zoom/server/analyze/AnalyzeMethods.hpp"
#include "zoom/server/protocol/Protocol.hpp"
#include "zoom/server/capture/CaptureMethods.hpp"
#include "zoom/server/events/EventMethods.hpp"
#include "zoom/server/session/SessionMethods.hpp"
#include "zoom/server/plan/PlanMethods.hpp"
#include "zoom/server/plan/SheetMethods.hpp"
#include "zoom/server/trace/TraceMethods.hpp"
#include "zoom/server/world/WorldMethods.hpp"

namespace Zoom {

    Inspector::Inspector(InspectorConfig config, SessionHost& host, InspectorHosts hosts) :
        host_(host), log_(std::make_shared<EventLog>()), trace_(hosts.trace), world_(hosts.world), waitAtStart_(config.waitAtStart)
    {
        for (const InspectMode mode : host_.supportedModes()) config.connection.engine.modes.push_back(inspectModeName(mode)); // what hello says the engine can do
        registerSessionMethods(methods_, session_, host_);
        registerEventMethods(methods_, *log_);
        if (hosts.frames != nullptr) registerCaptureMethods(methods_, host_, *hosts.frames);
        if (hosts.thumbnails != nullptr) registerAnalyzeMethods(methods_, *hosts.thumbnails);
        if (world_ != nullptr) registerWorldMethods(methods_, *world_, [log = log_](const std::string& kind, nlohmann::json data) { log->events().append(kind, std::move(data)); });
        registerAssertMethods(methods_, host_, hosts.thumbnails, hosts.frames, [log = log_](const std::string& kind, nlohmann::json data) { log->events().append(kind, std::move(data)); });
        if (trace_ != nullptr) registerTraceMethods(methods_, *trace_, subscriptions_, pins_);
        plan_ = std::make_unique<PlanRunner>(methods_, session_, host_,
                                             PlanRunner::Hooks{[this](uint64_t owner, const HandlerResult& result) { server_->finishDeferred(owner, result); }, [this](uint64_t owner, const Error& error) { server_->failDeferred(owner, error); },
                                                               [this](const std::string& kind, nlohmann::json data) { emit(kind, std::move(data)); }});
        registerPlanMethods(methods_, *plan_);
        if (hosts.frames != nullptr) registerSheetMethods(methods_, *plan_, *hosts.frames, host_);
        methods_.freeze(); // from here the table is only read, by the server's thread and the engine's
        config.connection.warnings = log_.get();
        const std::shared_ptr<EventLog> log = log_;
        server_ = std::make_unique<Server>(ServerConfig{std::move(config.socketPath), std::move(config.connection), [log] { return log->events().reserve(); }}, methods_);
        lastMode_ = session_.mode();
    }

    void Inspector::publish()
    {
        if (session_.mode() != lastMode_) {
            lastMode_ = session_.mode();
            emit("state", {{"state", runModeName(lastMode_)}, {"frame", uint64Text(host_.frame())}});
        }
        for (;;) { // the events that are new, in the order they were made; a flood is sent over several inspection points
            const EventRing::Page page = log_->events().read(pushedThrough_, pushBatch);
            for (const Event& event : page.events) server_->broadcastEvent(event.seq, event.kind, event.data);
            if (page.events.empty()) return;
            pushedThrough_ = page.next;
            if (page.events.size() < pushBatch) return;
        }
    }

    namespace {

        using WorkClock = std::chrono::steady_clock;

        double millisecondsSince(WorkClock::time_point start)
        {
            return std::chrono::duration<double, std::milli>(WorkClock::now() - start).count();
        }

    } // namespace

    void Inspector::atFrameStart()
    {
        lastWork_ = {};
        if (!started_) {
            started_ = true;
            if (waitAtStart_) session_.pause(); // the engine has built its world: it waits at frame 0
        }
        using Kind = Session::Tick::Kind;
        for (;;) {
            const WorkClock::time_point workStart = WorkClock::now();
            publish();
            server_->pump();
            plan_->advance(); // a plan that is running goes on with the steps that need no frames
            if (trace_ != nullptr) pins_.releaseGone(*trace_, [this](uint64_t connection) { return server_->connected(connection); }); // a client that went away gives back what it turned on, also while the engine is held
            lastWork_.pumpMs += millisecondsSince(workStart); // the waiting below is not work
            const Session::Tick tick = session_.atFrameStart(host_.frame());
            switch (tick.kind) {
                case Kind::Proceed: {
                    if (world_ != nullptr) world_->atFrameStart(); // the frame that runs now: a camera that follows a path moves one frame along it
                    if (trace_ != nullptr) {
                        const WorkClock::time_point traceStart = WorkClock::now();
                        subscriptions_.publish(*trace_, [this](uint64_t connection, const std::string& kind, const nlohmann::json& params) { return server_->sendEvent(connection, kind, params); });
                        lastWork_.traceMs = millisecondsSince(traceStart);
                    }
                    const WorkClock::time_point pushStart = WorkClock::now();
                    if (tick.progress) emit("progress", {{"framesDone", tick.framesDone}, {"framesTotal", tick.framesTotal}, {"frame", uint64Text(host_.frame())}, {"owner", tick.owner}});
                    publish();
                    lastWork_.pumpMs += millisecondsSince(pushStart);
                    return;
                }
                case Kind::StepFinished:
                    if (tick.owner == PlanRunner::stepOwner) { // the frames of a plan's step: the plan goes on, no client is answered
                        plan_->stepEnded(true, tick.framesDone);
                        break;
                    }
                    host_.setManualDelta(session_.fixedDelta()); // the clock goes back to what the client chose
                    server_->finishDeferred(tick.owner, HandlerResult{{{"frames", tick.framesDone}, {"frame", uint64Text(host_.frame())}, {"time", host_.time()}}, {}, false});
                    break; // paused now: the loop holds, and runs whatever came in meanwhile
                case Kind::StepCancelled:
                    if (tick.owner == PlanRunner::stepOwner) {
                        plan_->stepEnded(false, tick.framesDone);
                        break;
                    }
                    host_.setManualDelta(session_.fixedDelta());
                    server_->failDeferred(tick.owner, {ErrorCode::Cancelled, "the step was cancelled after " + std::to_string(tick.framesDone) + " frames", {{"framesDone", tick.framesDone}, {"frame", uint64Text(host_.frame())}}});
                    break;
                case Kind::Hold:
                    if (host_.quitRequested()) return; // asked to quit while held: the engine ends
                    host_.keepAlive();
                    server_->waitForWork(heldWait);
                    break;
            }
        }
    }

} // Zoom
