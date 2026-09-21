#include "crc64.h"

#include <pthread.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

constexpr uint64_t search_space = 3521614606208ULL;
constexpr int32_t worker_count = 4;
constexpr int32_t password_length = 7;
constexpr uint64_t stop_check_interval = 4096;
constexpr std::string_view alphabet =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

struct Worker {
    uint64_t target;
    const crc64::Crc64* crc;
    pthread_mutex_t* mutex;
    bool* stop;
    std::optional<uint64_t>* result;
    int32_t index;
};

void* run_worker(void* argument) {
    Worker& worker = *(Worker*)argument;
    const uint64_t begin = search_space * worker.index / worker_count;
    const uint64_t end = search_space * (worker.index + 1) / worker_count;
    for (uint64_t i = begin; i < end; i++) {
        if (i % stop_check_interval == 0) {
            pthread_mutex_lock(worker.mutex);
            const bool stop = *worker.stop;
            pthread_mutex_unlock(worker.mutex);
            if (stop) {
                break;
            }
        }
        uint8_t password[password_length];
        uint64_t value = i;
        for (int32_t j = password_length; j > 0; j--) {
            password[j - 1] = (uint8_t)alphabet[value % alphabet.size()];
            value /= alphabet.size();
        }
        if (worker.crc->compute(password, password_length) == worker.target) {
            pthread_mutex_lock(worker.mutex);
            if (!*worker.result) {
                *worker.result = i;
                *worker.stop = true;
            }
            pthread_mutex_unlock(worker.mutex);
            break;
        }
    }
    return nullptr;
}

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
        pthread_mutex_t mutex;
        if (pthread_mutex_init(&mutex, nullptr) != 0) {
            throw std::runtime_error("pthread_mutex_init failed");
        }
        bool stop = false;
        std::optional<uint64_t> result;
        std::vector<pthread_t> threads(worker_count);
        std::vector<Worker> workers(worker_count);
        int32_t created = 0;
        for (int32_t i = 0; i < worker_count; i++) {
            workers[i] = {target, &crc, &mutex, &stop, &result, i};
            if (pthread_create(&threads[i], nullptr, run_worker, &workers[i]) != 0) {
                pthread_mutex_lock(&mutex);
                stop = true;
                pthread_mutex_unlock(&mutex);
                break;
            }
            created++;
        }
        for (int32_t i = 0; i < created; i++) {
            pthread_join(threads[i], nullptr);
        }
        pthread_mutex_destroy(&mutex);
        if (created != worker_count) {
            throw std::runtime_error("pthread_create failed");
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
