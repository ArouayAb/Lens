#include "util/threading/WorkerPool.hpp"

#include <algorithm>

namespace Lens::Internal {

    WorkerPool::WorkerPool(int workers)
    {
        setWorkers(workers);
    }

    WorkerPool::~WorkerPool()
    {
        for (std::jthread& thread : threads_) thread.request_stop();
        {
            const std::lock_guard lock(mutex_);
            queue_.clear();
        }
        wake_.notify_all();
        threads_.clear(); // joins: what is running finishes
    }

    void WorkerPool::submit(std::function<void()> job)
    {
        {
            const std::lock_guard lock(mutex_);
            queue_.push_back(std::move(job));
        }
        wake_.notify_one();
    }

    bool WorkerPool::runOne()
    {
        std::function<void()> job;
        {
            const std::lock_guard lock(mutex_);
            if (!threads_.empty() || queue_.empty()) return false;
            job = std::move(queue_.front());
            queue_.pop_front();
            ++running_;
        }
        runJob(job);
        return true;
    }

    void WorkerPool::setWorkers(int workers)
    {
        const auto wanted = static_cast<size_t>(std::max(workers, 0));
        while (threads_.size() > wanted) {
            threads_.back().request_stop();
            wake_.notify_all();
            threads_.pop_back(); // joins: it finishes the job it is on first
        }
        while (threads_.size() < wanted) threads_.emplace_back([this](std::stop_token stop) { work(stop); });
    }

    int WorkerPool::workers() const
    {
        const std::lock_guard lock(mutex_);
        return static_cast<int>(threads_.size());
    }

    size_t WorkerPool::unfinished() const
    {
        const std::lock_guard lock(mutex_);
        return queue_.size() + running_;
    }

    void WorkerPool::work(std::stop_token stop)
    {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock lock(mutex_);
                if (!wake_.wait(lock, stop, [this] { return !queue_.empty(); })) return; // asked to stop, with nothing to do
                job = std::move(queue_.front());
                queue_.pop_front();
                ++running_;
            }
            runJob(job);
        }
    }

    void WorkerPool::runJob(std::function<void()>& job) noexcept
    {
        try {
            job();
        } catch (...) { // a job reports its failure in its own result; a worker must not end because of one
        }
        job = nullptr; // what the job holds is released here, not under the lock
        const std::lock_guard lock(mutex_);
        --running_;
    }

} // Lens::Internal
