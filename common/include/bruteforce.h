#pragma once

#include "crc64.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#if defined(__CUDACC__)
#include <cuda/std/string_view>
#else
#include <string_view>
#endif
#include <utility>

namespace bruteforce {

constexpr uint64_t search_space = 3521614606208ULL;
constexpr int32_t worker_count = 4;
constexpr int32_t password_length = 7;
constexpr uint32_t digit_count = 10;
constexpr uint32_t uppercase_count = 26;
#if defined(__CUDACC__)
constexpr cuda::std::string_view alphabet =
#else
constexpr std::string_view alphabet =
#endif
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

struct Config {
    uint64_t target;
};

struct ThreadResult {
    std::atomic<bool> stop = false;
    std::mutex mutex;
    std::optional<uint64_t> index;

    void publish(uint64_t value) {
        std::lock_guard lock(mutex);
        if (!index) {
            index = value;
            stop.store(true);
        }
    }

    std::optional<uint64_t> get() {
        std::lock_guard lock(mutex);
        return index;
    }
};

inline Config parse(int argc, char** argv) {
    if (argc != 2) {
        throw std::invalid_argument("usage: PROGRAM <crc64-hex>");
    }
    size_t parsed = 0;
    const uint64_t target = std::stoull(argv[1], &parsed, 16);
    if (argv[1][parsed] != '\0') {
        throw std::invalid_argument("invalid CRC64 hex value");
    }

    return {target};
}

inline std::pair<uint64_t, uint64_t> range(int32_t worker) {
    return {search_space * worker / worker_count,
        search_space * (worker + 1) / worker_count};
}

inline void candidate(uint64_t index, uint8_t* output) {
    for (int32_t i = password_length; i > 0; i--) {
        output[i - 1] = (uint8_t)alphabet[index % alphabet.size()];
        index /= alphabet.size();
    }
}

inline std::string password(uint64_t index) {
    uint8_t bytes[password_length];
    candidate(index, bytes);
    return std::string((const char*)bytes, password_length);
}

inline std::optional<uint64_t> search(
    const Config& config, const crc64::Crc64& crc, uint64_t begin, uint64_t end,
    const std::function<bool()>& stop = [] { return false; }) {
    uint8_t bytes[password_length];
    for (uint64_t i = begin; i < end; i++) {
        if ((i & 4095) == 0 && stop()) {
            return std::nullopt;
        }
        candidate(i, bytes);
        if (crc.compute(bytes, password_length) == config.target) {
            return i;
        }
    }
    return std::nullopt;
}

inline void print_result(const Config&, std::optional<uint64_t> index) {
    if (!index) {
        std::cout << "Password not found\n";
    } else {
        std::cout << password(*index) << '\n';
    }
}

} // namespace bruteforce
