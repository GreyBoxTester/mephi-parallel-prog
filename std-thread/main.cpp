#include "crc64.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

constexpr uint64_t search_space = 3521614606208ULL;
constexpr int32_t worker_count = 4;
constexpr int32_t password_length = 7;
constexpr uint64_t stop_check_interval = 4096;
constexpr std::string_view alphabet =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            throw std::invalid_argument("usage: PROGRAM <crc64-hex>");
        }
        size_t parsed = 0;
        const uint64_t target = std::stoull(argv[1], &parsed, 16);
        if (argv[1][parsed] != '\0') {
            throw std::invalid_argument("invalid CRC64 hex value");
        }

        const crc64::Crc64 crc = crc64::Crc64::make();
        std::atomic<bool> stop = false;
        std::mutex mutex;
        std::optional<uint64_t> result;
        std::vector<std::thread> threads;
        threads.reserve(worker_count);
        try {
            for (int32_t worker = 0; worker < worker_count; worker++) {
                threads.emplace_back([&, worker] {
                    const uint64_t begin = search_space * worker / worker_count;
                    const uint64_t end = search_space * (worker + 1) / worker_count;
                    for (uint64_t i = begin; i < end; i++) {
                        if (i % stop_check_interval == 0 && stop.load()) {
                            break;
                        }
                        uint8_t password[password_length];
                        uint64_t value = i;
                        for (int32_t j = password_length; j > 0; j--) {
                            password[j - 1] = (uint8_t)alphabet[value % alphabet.size()];
                            value /= alphabet.size();
                        }
                        if (crc.compute(password, password_length) == target) {
                            std::lock_guard lock(mutex);
                            if (!result) {
                                result = i;
                                stop.store(true);
                            }
                            break;
                        }
                    }
                });
            }
        } catch (...) {
            stop.store(true);
            for (std::thread& thread : threads) {
                thread.join();
            }
            throw;
        }
        for (std::thread& thread : threads) {
            thread.join();
        }
        if (!result) {
            std::cout << "Password not found\n";
            return 1;
        }
        uint8_t password[password_length];
        uint64_t value = *result;
        for (int32_t i = password_length; i > 0; i--) {
            password[i - 1] = (uint8_t)alphabet[value % alphabet.size()];
            value /= alphabet.size();
        }
        std::cout << std::string((const char*)password, password_length) << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
