#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include "log_generator.hpp"
#include "log_stats.hpp"
#include "thread_pool.hpp"

constexpr size_t kBatchSize = 5000;
const std::string kLogFile = "server.log";

using Clock = std::chrono::steady_clock;
static double ms_since(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

// Доповнення пробілами з урахуванням UTF-8 (кирилиця = 2 байти на символ)
static std::string pad(const std::string& s, size_t width) {
    size_t chars = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++chars;
    return s + std::string(width > chars ? width - chars : 0, ' ');
}

// Базова (еталонна) однопотокова обробка
LogStats run_single(const std::string& path, double& elapsed) {
    auto t0 = Clock::now();
    std::ifstream in(path);
    LogStats total;
    std::vector<std::string> batch;
    std::string line;
    while (std::getline(in, line)) {
        batch.push_back(std::move(line));
        if (batch.size() == kBatchSize) {
            reduce_into(total, map_batch(batch));
            batch.clear();
        }
    }
    if (!batch.empty()) reduce_into(total, map_batch(batch));
    elapsed = ms_since(t0);
    return total;
}

// MapReduce на пулі потоків
LogStats run_pool(const std::string& path, size_t threads, double& elapsed) {
    auto t0 = Clock::now();
    ThreadPool pool(threads);
    std::vector<std::future<LogStats>> futures;
    std::ifstream in(path);
    std::vector<std::string> batch;
    std::string line;
    while (std::getline(in, line)) {
        batch.push_back(std::move(line));
        if (batch.size() == kBatchSize) {
            // батч переміщується у задачу -> кожен потік має свою копію даних
            futures.push_back(pool.submit(
                [b = std::move(batch)] { return map_batch(b); }));
            batch.clear();
        }
    }
    if (!batch.empty())
        futures.push_back(pool.submit([b = std::move(batch)] { return map_batch(b); }));

    LogStats total;                                   // фаза Reduce
    for (auto& f : futures) reduce_into(total, f.get());
    elapsed = ms_since(t0);
    return total;
}

int main(int argc, char** argv) {
    // Необов'язковий аргумент: кількість записів (для швидкої перевірки санітайзером)
    const size_t records = argc > 1 ? std::stoul(argv[1]) : 500000;
    std::cout << "Генерація " << records << " записів логів...\n";
    generate_log_file(kLogFile, records);

    std::cout << "Запуск однопотокового аналізу (Baseline)...\n";
    double t_single = 0;
    LogStats base = run_single(kLogFile, t_single);

    struct Row { size_t threads; double time; bool ok; };
    std::vector<Row> rows;
    for (size_t n : {2, 4, 12}) {
        std::cout << "Запуск MapReduce на " << n << " потоках...\n";
        double t = 0;
        LogStats res = run_pool(kLogFile, n, t);
        rows.push_back({n, t, res == base});          // порівняння з еталоном
    }

    // Зведена аналітика
    std::cout << "\n=== Зведена аналітика серверних логів ===\n";
    std::cout << "Усього оброблено запитів: " << base.total_requests << "\n";
    double pct = 100.0 * base.server_errors / base.total_requests;
    std::printf("Помилки сервера (5xx): %llu (%.2f%%)\n", (unsigned long long)base.server_errors, pct);
    std::printf("Середній час відповіді: %.2f мс\n",
                (double)base.total_time_ms / base.total_requests);
    std::cout << "Контрольна сума безпеки: " << base.checksum << "\n";

    std::vector<std::pair<std::string, uint64_t>> top(base.ip_freq.begin(), base.ip_freq.end());
    std::sort(top.begin(), top.end(), [](auto& a, auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    std::cout << "Топ-3 найактивніші IP-адреси:\n";
    for (size_t i = 0; i < 3 && i < top.size(); ++i)
        std::cout << "  " << i + 1 << ". " << std::left << std::setw(14) << top[i].first
                  << " — " << top[i].second << " запитів\n";

    // Порівняльна таблиця
    std::cout << "\n=== Порівняльний бенчмарк (Single-Thread vs MapReduce ThreadPool) ===\n";
    std::cout << pad("Конфігурація", 20) << pad("Час (мс)", 12)
              << pad("Прискорення (S)", 18) << "Валідація\n";
    std::cout << std::string(62, '-') << "\n";
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.2f", t_single);
    std::cout << pad("1 потік (Single)", 20) << pad(buf, 12) << pad("1.00x", 18)
              << "OK (Еталон)\n";
    for (auto& r : rows) {
        std::string name = "Pool (" + std::to_string(r.threads) + " пот.)";
        std::snprintf(buf, sizeof buf, "%.2f", r.time);
        std::string time_s = buf;
        std::snprintf(buf, sizeof buf, "%.2fx", t_single / r.time);
        std::cout << pad(name, 20) << pad(time_s, 12) << pad(buf, 18)
                  << (r.ok ? "OK" : "ПОМИЛКА") << "\n";
    }
    bool all_ok = std::all_of(rows.begin(), rows.end(), [](auto& r) { return r.ok; });
    return all_ok ? 0 : 1;
}
