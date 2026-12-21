#pragma once
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <random>
#include <string>
#include <vector>

// Генерує файл з synthetic-логами веб-сервера
inline void generate_log_file(const std::string& path, size_t count, uint32_t seed = 42) {
    std::mt19937 rng(seed);
    const std::vector<std::string> ips = {
        "192.168.1.14", "10.0.0.85", "172.16.4.12", "10.0.0.103", "185.23.14.9",
        "192.168.1.99", "91.204.12.3", "45.67.89.11", "203.0.113.7", "198.51.100.42",
        "8.8.4.4", "77.88.55.60", "31.13.72.36", "104.16.0.1", "212.58.244.20"};
    const std::vector<std::string> methods = {"GET", "GET", "GET", "POST", "PUT", "DELETE"};
    const std::vector<std::string> urls = {
        "/api/v1/products", "/api/v1/login", "/api/v1/orders", "/api/v1/cart",
        "/api/v1/search?q=laptop", "/api/v1/orders/842", "/api/v1/profile",
        "/api/v1/payments", "/api/v1/recommendations", "/api/v1/categories"};
    // Вагова вибірка кодів: більшість 200, трохи помилок
    const std::vector<int> codes = {200, 200, 200, 200, 200, 201, 404, 401, 500, 502, 503};

    std::ofstream out(path);
    int sec = 0;
    for (size_t i = 0; i < count; ++i) {
        if (rng() % 3 == 0) ++sec;                       // час поступово росте
        int h = 10 + (sec / 3600) % 14, m = (sec / 60) % 60, s = sec % 60;
        char ts[32];
        std::snprintf(ts, sizeof ts, "2026-11-19T%02d:%02d:%02d", h, m, s);
        int code = codes[rng() % codes.size()];
        int ms = 10 + rng() % (code >= 500 ? 500 : 200);
        out << ips[rng() % ips.size()] << " [" << ts << "] \""
            << methods[rng() % methods.size()] << ' ' << urls[rng() % urls.size()]
            << " HTTP/1.1\" " << code << ' ' << ms << "ms\n";
    }
}
