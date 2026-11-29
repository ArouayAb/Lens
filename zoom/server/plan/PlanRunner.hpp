#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include "zoom/server/methods/Methods.hpp"
#include "zoom/server/plan/Plan.hpp"
#include "zoom/server/session/Session.hpp"
#include "zoom/server/session/SessionHost.hpp"

namespace Zoom {

    // Runs a plan: step after step, on the engine's thread at the inspection point, with the same handlers a client would call one by one. A step that runs frames hands them to the session and waits for them to be done (the plan is
    // deferred, so its answer comes when the last step is, and it says how far it is with `progress` events). The answer is one result: each step's result or error, with its index, and the pictures of all of them in one list of blobs.
    // One plan runs at a time. Used only on the engine's thread.
    class PlanRunner {
    public:
        // How a plan's answer reaches the client that asked, and how events are told.
        struct Hooks {
            std::function<void(uint64_t owner, const HandlerResult&)> finish;
            std::function<void(uint64_t owner, const Error&)> fail;
            std::function<void(const std::string& kind, nlohmann::json data)> emit;
        };

        // The `owner` the session is given for the frames a plan runs, so that the inspector knows whose they are when they end and does not answer a client with them.
        static constexpr uint64_t stepOwner = ~uint64_t{0};

        // The most bytes of pictures and other attachments that all the steps of a plan may bring together: under the limit of one answer (see Limits::maxBlobBytes), so that a plan's answer is never lost for being too big. A step that would go over
        // it fails as too_large, saying so, and the plan goes on (or stops) as for any failing step.
        static constexpr size_t defaultMaxBlobBytes = 6u * 1024u * 1024u;

        PlanRunner(const MethodSource& methods, Session& session, SessionHost& host, Hooks hooks, size_t maxBlobBytes = defaultMaxBlobBytes) :
            methods_(methods), session_(session), host_(host), hooks_(std::move(hooks)), maxBlobBytes_(maxBlobBytes)
        {
        }

        [[nodiscard]] bool running() const noexcept { return run_.has_value(); }

        // Starts a plan for the connection `owner`. Throws MethodError: Busy when one is running, NotPaused when the engine is not held (a plan runs frames with the session, which needs it paused).
        // `finisher`, when given, makes the answer from the plan's own answer (the one a plan.run gives) and tells it through the hooks itself, as a method that is made of a plan does (capture.sheet).
        using Finisher = std::function<void(const nlohmann::json& answer, std::vector<Blob>& blobs, uint64_t owner, const Hooks& hooks)>;
        void start(Plan plan, uint64_t owner, std::shared_ptr<const std::atomic<bool>> cancelled, Finisher finisher = {});

        // Runs the steps that do not wait, until one waits for frames or the plan is over (and answered). Call it every time the inspector looks at its requests.
        void advance();

        // The session's step of the plan has ended (`finished`: all its frames ran; otherwise it was cancelled after `framesDone`). Continues the plan, or ends it.
        void stepEnded(bool finished, uint64_t framesDone);

    private:
        struct Run {
            Plan plan;
            uint64_t owner{0};
            std::shared_ptr<const std::atomic<bool>> cancelled;
            size_t next{0};              // the step to run next
            bool waiting{false};         // a step is running frames
            bool failed{false};
            std::optional<size_t> failedAt;
            nlohmann::json results = nlohmann::json::array();
            std::vector<Blob> blobs;
        };

        void runStep();
        void record(size_t index, const std::string& label, nlohmann::json outcome, bool ok);
        void finish();
        void abort(const std::string& why);

        const MethodSource& methods_;
        Session& session_;
        SessionHost& host_;
        Hooks hooks_;
        size_t maxBlobBytes_;
        Finisher finisher_;
        size_t blobBytes_{0}; // what the plan running now has brought so far
        std::optional<Run> run_;
    };

} // Zoom
