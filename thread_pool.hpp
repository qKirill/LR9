#pragma once
#include <functional>
#include <future>
#include <memory>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>
#include "safe_queue.hpp"

class ThreadPool {
public:
    // threads == 0 -> кількість логічних ядер процесора
    explicit ThreadPool(size_t threads = 0) {
        if (threads == 0) threads = std::thread::hardware_concurrency();
        if (threads == 0) threads = 1;           // hardware_concurrency() може повернути 0
        workers_.reserve(threads);
        for (size_t i = 0; i < threads; ++i) {
            workers_.emplace_back([this] {
                // Цикл вибірки, завершується, коли pop() повертає nullopt
                while (auto task = tasks_.pop()) {
                    (*task)();
                }
            });
        }
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    ~ThreadPool() { shutdown(); }

    // Приймає будь-який викликаний об'єкт з довільними аргументами
    template <typename F, typename... Args>
    auto submit(F&& f, Args&&... args)
        -> std::future<std::invoke_result_t<F, Args...>> {
        using R = std::invoke_result_t<F, Args...>;

        // packaged_task не копіюється -> загортаємо у shared_ptr
        auto task = std::make_shared<std::packaged_task<R()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...));
        std::future<R> result = task->get_future();

        if (!tasks_.push([task] { (*task)(); })) {
            throw std::runtime_error("Спроба додати задачу у зупинений ThreadPool");
        }
        return result;
    }

    // Плавна зупинка, нові задачі не приймаємо, але вже додані - виконуємо
    void shutdown() {
        tasks_.stop();
        for (auto& w : workers_) {
            if (w.joinable()) w.join();
        }
    }

    size_t size() const { return workers_.size(); }

private:
    std::vector<std::thread> workers_;
    SafeQueue<std::function<void()>> tasks_;
};
