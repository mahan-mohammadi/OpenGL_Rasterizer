#include "ThreadPool.hpp"

#include <algorithm>

ThreadPool::ThreadPool(std::size_t totalThreads)
    : m_totalThreads(std::max<std::size_t>(1, totalThreads))
{
    const std::size_t workerCount = m_totalThreads - 1;
    m_workers.reserve(workerCount);

    for (std::size_t i = 0; i < workerCount; ++i)
    {
        const std::size_t threadIndex = i + 1;
        m_workers.emplace_back([this, threadIndex](std::stop_token stopToken)
        {
            workerLoop(std::move(stopToken), threadIndex);
        });
    }
}

ThreadPool::~ThreadPool()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stopping = true;
    }
    for (auto& worker : m_workers)
        worker.request_stop();
    m_workCv.notify_all();
}

std::size_t ThreadPool::threadCount() const
{
    return m_totalThreads;
}

std::pair<std::size_t, std::size_t> ThreadPool::sliceRange(
    std::size_t totalCount,
    std::size_t activeThreads,
    std::size_t threadIndex
)
{
    const std::size_t base = totalCount / activeThreads;
    const std::size_t rem = totalCount % activeThreads;
    const std::size_t begin = threadIndex * base + std::min(threadIndex, rem);
    const std::size_t count = base + (threadIndex < rem ? 1 : 0);
    return {begin, begin + count};
}

void ThreadPool::dispatchJob(Job job)
{
    const std::size_t workerCount = job.activeThreads - 1;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_currentJob = job;
        m_remainingWorkers = workerCount;
        ++m_generation;
    }
    m_workCv.notify_all();

    const auto [begin, end] = sliceRange(job.totalCount, job.activeThreads, 0);
    if (begin < end)
        job.invoke(job.ctx, begin, end, 0);

    std::unique_lock<std::mutex> lock(m_mutex);
    m_doneCv.wait(lock, [this]() { return m_remainingWorkers == 0; });
}

void ThreadPool::workerLoop(std::stop_token stopToken, std::size_t threadIndex)
{
    std::size_t seenGeneration = 0;

    while (true)
    {
        Job job;
        bool shouldRun = false;

        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_workCv.wait(lock, [&]()
            {
                return m_stopping || stopToken.stop_requested() || m_generation != seenGeneration;
            });

            if (m_stopping || stopToken.stop_requested())
                return;

            seenGeneration = m_generation;
            job = m_currentJob;
            shouldRun = threadIndex < job.activeThreads;
        }

        if (!shouldRun)
            continue;

        const auto [begin, end] = sliceRange(job.totalCount, job.activeThreads, threadIndex);
        if (begin < end)
            job.invoke(job.ctx, begin, end, threadIndex);

        std::lock_guard<std::mutex> lock(m_mutex);
        if (--m_remainingWorkers == 0)
            m_doneCv.notify_one();
    }
}
