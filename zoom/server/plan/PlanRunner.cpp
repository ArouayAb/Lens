#include "zoom/server/plan/PlanRunner.hpp"

#include "zoom/server/protocol/Protocol.hpp"
#include "zoom/server/protocol/Schema.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // A result that points to a picture says which blob it is (`{"image": {"blob": 0}}`): in a plan the blobs of all the steps travel together, so the numbers move by how many came before.
        void shiftBlobs(Json& value, size_t offset)
        {
            if (value.is_object()) {
                if (value.size() == 1 && value.contains("blob") && value["blob"].is_number_integer()) {
                    value["blob"] = value["blob"].get<size_t>() + offset;
                    return;
                }
                for (auto& member : value) shiftBlobs(member, offset);
            } else if (value.is_array()) {
                for (auto& item : value) shiftBlobs(item, offset);
            }
        }

        Json errorJson(const Error& error)
        {
            Json json = {{"code", errorName(error.code)}, {"message", error.message}};
            if (!error.data.is_null()) json["data"] = error.data;
            return json;
        }

    } // namespace

    void PlanRunner::start(Plan plan, uint64_t owner, std::shared_ptr<const std::atomic<bool>> cancelled, Finisher finisher)
    {
        if (run_) throw MethodError(ErrorCode::Busy, "a plan is running: wait for it, or cancel it");
        if (session_.mode() != RunMode::Paused) throw MethodError(ErrorCode::NotPaused, "the engine must be paused to run a plan: call session.pause first", {{"state", runModeName(session_.mode())}});
        Run run;
        run.plan = std::move(plan);
        run.owner = owner;
        run.cancelled = std::move(cancelled);
        run_ = std::move(run);
        finisher_ = std::move(finisher);
        blobBytes_ = 0;
    }

    void PlanRunner::record(size_t index, const std::string& label, Json outcome, bool ok)
    {
        Json entry = {{"index", index}, {"step", label}, {"ok", ok}};
        entry[ok ? "result" : "error"] = std::move(outcome);
        run_->results.push_back(std::move(entry));
        hooks_.emit("progress", {{"stepsDone", run_->results.size()}, {"stepsTotal", run_->plan.steps.size()}, {"frame", uint64Text(host_.frame())}, {"owner", run_->owner}});
        if (!ok) {
            run_->failed = true;
            if (!run_->failedAt) run_->failedAt = index;
        }
    }

    void PlanRunner::finish()
    {
        Run run = std::move(*run_);
        run_.reset();
        HandlerResult result;
        result.result = {{"ok", !run.failed}, {"stepsRun", run.results.size()}, {"stepsTotal", run.plan.steps.size()}, {"results", std::move(run.results)}, {"frame", uint64Text(host_.frame())}};
        if (run.failedAt) result.result["failedAt"] = *run.failedAt;
        result.blobs = std::move(run.blobs);
        if (finisher_) {
            Finisher finisher = std::move(finisher_);
            finisher_ = nullptr;
            try {
                finisher(result.result, result.blobs, run.owner, hooks_);
            } catch (const std::exception& error) { // a plan that cannot make its answer says so: it must not end the engine's loop
                hooks_.fail(run.owner, {ErrorCode::Internal, std::string("the answer could not be made: ") + error.what(), nullptr});
            }
            return;
        }
        hooks_.finish(run.owner, result);
    }

    void PlanRunner::abort(const std::string& why)
    {
        Run run = std::move(*run_);
        run_.reset();
        finisher_ = nullptr;
        hooks_.fail(run.owner, {ErrorCode::Cancelled, why, {{"stepsRun", run.results.size()}, {"stepsTotal", run.plan.steps.size()}, {"results", std::move(run.results)}, {"frame", uint64Text(host_.frame())}, {"state", runModeName(session_.mode())}}});
    }

    void PlanRunner::runStep()
    {
        Run& run = *run_;
        const size_t index = run.next++;
        const PlanStep& step = run.plan.steps[index];
        if (step.native) { // work of the engine's own: no method, no params to check
            try {
                record(index, step.label, step.native(), true);
            } catch (const MethodError& error) {
                record(index, step.label, errorJson(error.error()), false);
            } catch (const std::exception& error) {
                record(index, step.label, errorJson({ErrorCode::Internal, error.what(), nullptr}), false);
            }
            return;
        }
        const Method* method = methods_.find(step.method);
        if (method == nullptr) { // an engine that has no such method (no renderer, no thumbnails): the step fails and says so
            record(index, step.label, errorJson({ErrorCode::Unsupported, "this engine has no method " + step.method, nullptr}), false);
            return;
        }
        Request request;
        request.id = RequestId(static_cast<int64_t>(index));
        request.method = step.method;
        request.params = step.params;
        CallContext context;
        context.role = Role::Controller;
        context.connection = step.method == "session.step" ? stepOwner : run.owner; // the frames of a step are told to the plan, not to a client
        context.cancelled = run.cancelled;
        try {
            if (const auto issues = checkValue(method->info.paramsSchema, step.params); !issues.empty()) { // as the connection does for a request of a client
                Json list = Json::array();
                for (const SchemaIssue& found : issues) list.push_back({{"path", found.path}, {"message", found.message}});
                throw MethodError(ErrorCode::BadParams, "the params of " + step.method + " do not fit: " + issues.front().path + " " + issues.front().message, {{"issues", list}});
            }
            HandlerResult result = method->handler(request, context);
            if (result.deferred) { // frames are running: the plan waits for the session to say they are done
                run.waiting = true;
                return;
            }
            size_t bytes = 0;
            for (const Blob& blob : result.blobs) bytes += blob.bytes.size();
            if (blobBytes_ + bytes > maxBlobBytes_) {
                throw MethodError(ErrorCode::TooLarge, "the pictures of this plan would be more than " + std::to_string(maxBlobBytes_) + " bytes together: capture fewer or smaller pictures, or run the plan in parts", {{"limit", maxBlobBytes_}});
            }
            blobBytes_ += bytes;
            shiftBlobs(result.result, run.blobs.size());
            for (Blob& blob : result.blobs) run.blobs.push_back(std::move(blob));
            record(index, step.label, std::move(result.result), true);
        } catch (const MethodError& error) {
            record(index, step.label, errorJson(error.error()), false);
        } catch (const std::exception& error) {
            record(index, step.label, errorJson({ErrorCode::Internal, error.what(), nullptr}), false);
        }
    }

    void PlanRunner::advance()
    {
        while (run_ && !run_->waiting) {
            if (run_->cancelled && run_->cancelled->load()) return abort("the plan was cancelled after " + std::to_string(run_->results.size()) + " steps; the engine is paused");
            if (run_->failed && run_->plan.stopOnFail) return finish();
            if (run_->next >= run_->plan.steps.size()) return finish();
            runStep();
        }
    }

    void PlanRunner::stepEnded(bool finished, uint64_t framesDone)
    {
        if (!run_ || !run_->waiting) return;
        Run& run = *run_;
        run.waiting = false;
        const size_t index = run.next - 1;
        if (!finished) return abort("the plan was cancelled in step " + std::to_string(index) + " after " + std::to_string(framesDone) + " frames; the engine is paused");
        host_.setManualDelta(session_.fixedDelta()); // the clock goes back to what the client chose, as after a step of its own
        record(index, run.plan.steps[index].label, {{"frames", run.plan.steps[index].params["frames"]}, {"frame", uint64Text(host_.frame())}, {"time", host_.time()}}, true);
    }

} // Zoom
