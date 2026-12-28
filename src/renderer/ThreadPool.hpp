#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

class ThreadPool
{
public:
    explicit ThreadPool(std::size_t totalThreads = std::thread::hardware_concurrency());
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    std::size_t threadCount() const;

    // Runs fn(begin, end, threadIndex) across [0, totalCount).
    // threadIndex is in [0, threadCount()), where 0 is the calling thread.
    template <typename Fn>
    void parallelFor(std::size_t totalCount, std::size_t minParallelCount, Fn&& fn);

private:
    struct Job
    {
        void (*invoke)(void* ctx, std::size_t begin, std::size_t end, std::size_t threadIndex) = nullptr;
        void* ctx = nullptr;
        std::size_t totalCount = 0;
        std::size_t activeThreads = 1;
    };

    void workerLoop(std::stop_token stopToken, std::size_t threadIndex);
    void dispatchJob(Job job);

    static std::pair<std::size_t, std::size_t> sliceRange(
        std::size_t totalCount,
        std::size_t activeThreads,
        std::size_t threadIndex
    );

    std::size_t m_totalThreads = 1;
    std::vector<std::jthread> m_workers;

    std::mutex m_mutex;
    std::condition_variable m_workCv;
    std::condition_variable m_doneCv;

    Job m_currentJob{};
    std::size_t m_generation = 0;
    std::size_t m_remainingWorkers = 0;
    bool m_stopping = false;
};

template <typename Fn>
void ThreadPool::parallelFor(std::size_t totalCount, std::size_t minParallelCount, Fn&& fn)
{
    if (totalCount == 0)
        return;

    if (m_workers.empty() || totalCount < minParallelCount)
    {
        fn(0, totalCount, 0);
        return;
    }

    const std::size_t activeThreads = std::min(m_totalThreads, totalCount);
    if (activeThreads <= 1)
    {
        fn(0, totalCount, 0);
        return;
    }

    Job job;
    job.ctx = const_cast<void*>(static_cast<const void*>(&fn));
    job.totalCount = totalCount;
    job.activeThreads = activeThreads;
    job.invoke = [](void* rawCtx, std::size_t begin, std::size_t end, std::size_t threadIndex)
    {
        auto* callable = static_cast<std::remove_reference_t<Fn>*>(rawCtx);
        (*callable)(begin, end, threadIndex);
    };

    dispatchJob(job);
}
