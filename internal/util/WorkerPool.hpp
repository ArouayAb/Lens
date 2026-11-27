#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <lens/core/Immovable.hpp>
#include <mutex>
#include <thread>
#include <vector>

namespace Lens::Internal {

    // Threads of the engine that run jobs one after the other from a queue: the work that can be done without touching the scene, the assets or the graphics device (reading and decoding a file).
    // The rules of docs/threading.md hold: a job never runs code of the game, never touches what the engine's thread owns, and hands its result over through something it owns (a request).
    //
    // With no workers nothing runs by itself: `runOne` runs the oldest job on the calling thread, so that a program that asked for one thread has the same work done in the same place.
    class WorkerPool : Immovable {
    public:
        // `workers` threads that start at once (0 for none).
        explicit WorkerPool(int workers = 0);
        // Waits for the jobs that are running and drops the ones that never started.
        ~WorkerPool();

        // Puts a job in the queue. A job that throws is ended and the exception is dropped (a job reports its own failures in its result).
        void submit(std::function<void()> job);

        // With no workers, runs the oldest queued job here and returns true; false when there is none (or when there are workers, which take them).
        bool runOne();

        // Changes the number of workers. Fewer workers finish the job they are on and leave; more start at once. Call it from the thread that made the pool.
        void setWorkers(int workers);

        [[nodiscard]] int workers() const;
        // Jobs that were submitted and are not finished (waiting or running).
        [[nodiscard]] size_t unfinished() const;

    private:
        void work(std::stop_token stop);
        void runJob(std::function<void()>& job) noexcept;

        mutable std::mutex mutex_;
        std::condition_variable_any wake_;
        std::deque<std::function<void()>> queue_;
        size_t running_{0};
        std::vector<std::jthread> threads_;
    };

} // Lens::Internal
