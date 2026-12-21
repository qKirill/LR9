#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

// Результат фази Map для одного батча (і підсумок після Reduce).
struct LogStats {
    uint64_t total_requests = 0;
    uint64_t server_errors = 0;        // коди 5xx
    uint64_t total_time_ms = 0;
    uint64_t checksum = 0;             // сума контрольних хешів
    std::unordered_map<std::string, uint64_t> ip_freq;
    std::unordered_map<std::string, uint64_t> url_freq;

    bool operator==(const LogStats& o) const {
        return total_requests == o.total_requests && server_errors == o.server_errors &&
               total_time_ms == o.total_time_ms && checksum == o.checksum &&
               ip_freq == o.ip_freq && url_freq == o.url_freq;
    }
};

// Імітація ресурсомісткої роботи: багато ітерацій FNV-1a хешу
inline uint64_t heavy_hash(const std::string& s, int iterations = 200) {
    uint64_t h = 1469598103934665603ULL;
    for (int it = 0; it < iterations; ++it) {
        for (unsigned char c : s) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        h ^= static_cast<uint64_t>(it);
    }
    return h;
}

// MAP: обробка одного блоку рядків, ізольовано (без спільних даних)
inline LogStats map_batch(const std::vector<std::string>& lines) {
    LogStats st;
    for (const auto& line : lines) {
        // Формат: IP [time] "METHOD URL HTTP/1.1" CODE TIMEms
        size_t sp = line.find(' ');
        size_t q1 = line.find('"');
        if (sp == std::string::npos || q1 == std::string::npos) continue;   // биті рядки
        size_t q2 = line.find('"', q1 + 1);
        if (q2 == std::string::npos) continue;

        std::string ip = line.substr(0, sp);

        size_t m_end = line.find(' ', q1 + 1);                 // кінець методу
        size_t u_end = line.find(' ', m_end + 1);              // кінець URL
        std::string url = line.substr(m_end + 1, u_end - m_end - 1);

        int code = 0;
        unsigned long long ms = 0;
        if (std::sscanf(line.c_str() + q2 + 1, " %d %llums", &code, &ms) != 2) continue;

        ++st.total_requests;
        if (code >= 500 && code <= 599) ++st.server_errors;
        st.total_time_ms += ms;
        ++st.ip_freq[ip];
        ++st.url_freq[url];
        st.checksum += heavy_hash(line);                       // ресурсомістка операція
    }
    return st;
}

// REDUCE: злиття часткового результату у загальний
inline void reduce_into(LogStats& total, const LogStats& part) {
    total.total_requests += part.total_requests;
    total.server_errors += part.server_errors;
    total.total_time_ms += part.total_time_ms;
    total.checksum += part.checksum;
    for (const auto& [k, v] : part.ip_freq) total.ip_freq[k] += v;
    for (const auto& [k, v] : part.url_freq) total.url_freq[k] += v;
}
