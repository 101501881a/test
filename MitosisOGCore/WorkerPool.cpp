#include "WorkerPool.h"

WorkerPool::WorkerPool(size_t numThreads) {
    if (numThreads == 0)
        numThreads = 1;
    for (size_t i = 0; i < numThreads; ++i) {
        m_workers.emplace_back([this] { WorkerThread(); });
    }
}

WorkerPool::~WorkerPool() {
    Stop();
}

void WorkerPool::Enqueue(std::function<void()> job) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_jobs.push(std::move(job));
    }
    m_cv.notify_one();
}

void WorkerPool::Stop() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_stopping)
            return;
        m_stopping = true;
    }
    m_cv.notify_all();
    for (auto& t : m_workers) {
        if (t.joinable())
            t.join();
    }
    m_workers.clear();
    while (!m_jobs.empty()) m_jobs.pop();
}

void WorkerPool::WorkerThread() {
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cv.wait(lock, [this] { return m_stopping || !m_jobs.empty(); });
            if (m_stopping && m_jobs.empty())
                return;
            job = std::move(m_jobs.front());
            m_jobs.pop();
        }
        job();
    }
}
