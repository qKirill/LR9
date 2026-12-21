#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include "thread_pool.hpp"

int main() {
    // ---------- Тест 1: виняток та std::future ----------
    std::cout << "=== Тест 1: Перевірка винятків та std::future ===\n";
    {
        ThreadPool pool(4);
        auto f1 = pool.submit([](int a, int b) { return a * b; }, 6, 7);
        auto f2 = pool.submit([] { return std::string("Успішне обчислення"); });
        auto f3 = pool.submit([]() -> int {
            throw std::runtime_error("Помилка обчислення всередині робочого потоку!");
        });

        std::cout << "Результат f1: " << f1.get() << "\n";
        std::cout << "Результат f2: " << f2.get() << "\n";
        std::cout << "Очікуємо результат аварійної задачі...\n";
        try {
            f3.get();
        } catch (const std::exception& e) {
            std::cout << "[OK] Виняток успішно перехоплено у main: " << e.what() << "\n";
        }

        pool.shutdown();
        try {
            pool.submit([] { return 1; });
        } catch (const std::runtime_error& e) {
            std::cout << "[OK] Заблоковано submit після зупинки: " << e.what() << "\n";
        }
    }

    // ---------- Тест 2: стрес-тест ----------
    std::cout << "\n=== Тест 2: Багатопотоковий стрес-тест (10 000 задач) ===\n";
    constexpr int kProducers = 4;
    constexpr int kTasksPerProducer = 2500;
    std::atomic<int> counter{0};
    {
        ThreadPool pool;   // розмір = кількість логічних ядер
        std::vector<std::thread> producers;
        for (int p = 0; p < kProducers; ++p) {
            producers.emplace_back([&pool, &counter] {
                for (int i = 0; i < kTasksPerProducer; ++i) {
                    pool.submit([&counter] { counter.fetch_add(1, std::memory_order_relaxed); });
                }
            });
        }
        for (auto& t : producers) t.join();
        pool.shutdown();   // плавна зупинка: дочекаємось усіх задач
    }
    const int expected = kProducers * kTasksPerProducer;
    std::cout << "Очікувано виконаних задач: " << expected << "\n";
    std::cout << "Фактично виконано задач:   " << counter.load() << "\n";
    if (counter.load() == expected)
        std::cout << "[OK] Стрес-тест пройдено без втрат і взаємних блокувань!\n";
    else
        std::cout << "[FAIL] Задачі були втрачені!\n";
    return counter.load() == expected ? 0 : 1;
}
