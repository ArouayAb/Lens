// Tests of WorkerPool: threads that run queued jobs, and the same jobs run by hand when there are no threads.
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <set>
#include <thread>
#include "util/threading/WorkerPool.hpp"

using namespace Lens::Internal;

namespace {

    // Waits (a few seconds at most) until `done` is true.
    template <typename Done>
    bool waitFor(Done done)
    {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!done()) {
            if (std::chrono::steady_clock::now() > limit) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

} // namespace

TEST_CASE("a pool with no workers runs nothing by itself, and runs a job on the calling thread when asked, oldest first")
{
    WorkerPool pool(0);
    CHECK(pool.workers() == 0);
    CHECK_FALSE(pool.runOne()); // nothing queued

    std::vector<int> order;
    std::thread::id where;
    pool.submit([&] { order.push_back(1); where = std::this_thread::get_id(); });
    pool.submit([&] { order.push_back(2); });
    CHECK(pool.unfinished() == 2);
    CHECK(order.empty());

    CHECK(pool.runOne());
    CHECK(order == std::vector<int>{1});
    CHECK(where == std::this_thread::get_id());
    CHECK(pool.runOne());
    CHECK(order == std::vector<int>{1, 2});
    CHECK_FALSE(pool.runOne());
    CHECK(pool.unfinished() == 0);
}

TEST_CASE("workers run every job, on threads that are not the caller's")
{
    WorkerPool pool(3);
    CHECK(pool.workers() == 3);
    std::atomic<int> done{0};
    std::mutex mutex;
    std::set<std::thread::id> threads;
    for (int i = 0; i < 200; ++i) {
        pool.submit([&] {
            {
                const std::lock_guard lock(mutex);
                threads.insert(std::this_thread::get_id());
            }
            ++done;
        });
    }
    REQUIRE(waitFor([&] { return done == 200; }));
    REQUIRE(waitFor([&] { return pool.unfinished() == 0; }));
    CHECK(threads.count(std::this_thread::get_id()) == 0);
    CHECK_FALSE(threads.empty());
    CHECK_FALSE(pool.runOne()); // with workers, the caller does not take jobs
}

TEST_CASE("a job that throws does not end the worker, and the next job runs")
{
    WorkerPool pool(1);
    std::atomic<bool> second{false};
    pool.submit([] { throw 5; });
    pool.submit([&] { second = true; });
    CHECK(waitFor([&] { return second.load(); }));
}

TEST_CASE("the number of workers can change: more start at once, fewer leave, and the queue is served by whoever is left")
{
    WorkerPool pool(0);
    std::atomic<int> done{0};
    for (int i = 0; i < 10; ++i) pool.submit([&] { ++done; });
    pool.setWorkers(2); // jobs that were waiting are taken by the new workers
    CHECK(waitFor([&] { return done == 10; }));
    pool.setWorkers(1);
    CHECK(pool.workers() == 1);
    pool.setWorkers(0);
    CHECK(pool.workers() == 0);
    pool.setWorkers(-4); // never negative
    CHECK(pool.workers() == 0);
    pool.submit([&] { ++done; });
    CHECK(pool.runOne());
    CHECK(done == 11);
}

TEST_CASE("destroying a pool waits for the jobs that run and drops the ones that never started")
{
    std::atomic<int> started{0};
    std::atomic<int> finished{0};
    std::atomic<bool> release{false};
    {
        WorkerPool pool(1);
        pool.submit([&] {
            ++started;
            while (!release) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ++finished;
        });
        for (int i = 0; i < 5; ++i) pool.submit([&] { ++started; });
        REQUIRE(waitFor([&] { return started == 1; })); // the first is running, the others wait behind it
        std::thread letGo([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            release = true;
        });
        // Leaving this scope destroys the pool: it must wait for the first job and not start the others.
        letGo.detach();
    }
    CHECK(finished == 1);
    CHECK(started == 1);
}
