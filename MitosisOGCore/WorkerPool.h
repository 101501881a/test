#pragma once

#include <functional>
#include <thread>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>

// Simple thread pool for running background tasks.
class WorkerPool {
public:
    explicit WorkerPool(size_t numThreads = 4);
    ~WorkerPool();

    // Add a job to be executed by the pool.
    void Enqueue(std::function<void()> job);

    // Stop all workers and clear remaining jobs.
    void Stop();

private:
    void WorkerThread();

    std::vector<std::thread>           m_workers;
    std::queue<std::function<void()>>  m_jobs;
    std::mutex                         m_mutex;
    std::condition_variable            m_cv;
    std::atomic<bool>                  m_stopping{ false };
};
#pragma once
