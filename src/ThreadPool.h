#pragma once

#include <vector>
#include <queue>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <future>
#include <thread>

class ThreadPool {
public:
    explicit ThreadPool(size_t numThreads = 0) {
        if (numThreads == 0)
            numThreads = (std::max)(1u, std::thread::hardware_concurrency() - 1);

        for (size_t i = 0; i < numThreads; ++i) {
            m_workers.emplace_back([this](std::stop_token st) {
                while (!st.stop_requested()) {
                    std::function<void()> task;
                    {
                        std::unique_lock lock(m_mutex);
                        m_cv.wait(lock, [&] {
                            return st.stop_requested() || !m_tasks.empty();
                        });
                        if (st.stop_requested() && m_tasks.empty())
                            return;
                        if (m_tasks.empty())
                            continue;
                        task = std::move(m_tasks.front());
                        m_tasks.pop();
                    }
                    task();
                }
            });
        }
    }

    ~ThreadPool() {
        {
            std::unique_lock lock(m_mutex);
            // Request stop on all jthreads
        }
        for (auto& w : m_workers)
            w.request_stop();
        m_cv.notify_all();
        // jthreads auto-join
    }

    template <typename F>
    std::future<void> Submit(F&& f) {
        auto task = std::make_shared<std::packaged_task<void()>>(std::forward<F>(f));
        std::future<void> fut = task->get_future();
        {
            std::unique_lock lock(m_mutex);
            m_tasks.emplace([task]() { (*task)(); });
        }
        m_cv.notify_one();
        return fut;
    }

private:
    std::vector<std::jthread>          m_workers;
    std::queue<std::function<void()>>  m_tasks;
    std::mutex                         m_mutex;
    std::condition_variable            m_cv;
};
