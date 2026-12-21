#pragma once
#include <condition_variable>
#include <mutex>
#include <optional>
#include <queue>

// Потокобезпечна черга для патерну "постачальник - споживач".
template <typename T>
class SafeQueue {
public:
    // Додає елемент. Повертає false, якщо черга вже зупинена.
    bool push(T value) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopped_) return false;          // нові елементи не приймаємо
            queue_.push(std::move(value));
        }
        cv_.notify_one();                        // будимо один робочий потік
        return true;
    }

    // Витягує елемент. Блокується, поки черга порожня.
    // Повертає std::nullopt, коли черга зупинена І порожня.
    std::optional<T> pop() {
        std::unique_lock<std::mutex> lock(mutex_);
        // Предикат захищає від хибних пробуджень (spurious wakeups)
        cv_.wait(lock, [this] { return !queue_.empty() || stopped_; });
        if (queue_.empty()) return std::nullopt; // зупинено і даних немає
        T value = std::move(queue_.front());
        queue_.pop();
        return value;
    }

    // Переводить чергу в стан зупинки і будить усі потоки, що чекають.
    void stop() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopped_ = true;
        }
        cv_.notify_all();
    }

    bool stopped() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return stopped_;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<T> queue_;
    bool stopped_ = false;
};
