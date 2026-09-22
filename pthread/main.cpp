#include "crc64.h"
#include "search_config.h"

#include <pthread.h>

#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

constexpr uint64_t stopCheckInterval = 4096;

struct Worker {
    const search::Config* config;
    const crc64::Crc64* crc;
    pthread_mutex_t* mutex;
    bool* stop;
    std::optional<uint64_t>* result;
    int32_t index;
};

void* runWorker(void* argument) {
    Worker& worker = *(Worker*)argument;
    const uint64_t begin = worker.config->searchSpace * worker.index / worker.config->workerCount;
    const uint64_t end = worker.config->searchSpace * (worker.index + 1) / worker.config->workerCount;
    std::string password(worker.config->passwordLength, '\0');
    for (uint64_t i = begin; i < end; i++) {
        if (i % stopCheckInterval == 0) {
            pthread_mutex_lock(worker.mutex);
            const bool stop = *worker.stop;
            pthread_mutex_unlock(worker.mutex);
            if (stop) {
                break;
            }
        }
        uint64_t value = i;
        for (int32_t j = worker.config->passwordLength; j > 0; j--) {
            password[j - 1] = worker.config->alphabet[value % worker.config->alphabet.size()];
            value /= worker.config->alphabet.size();
        }
        if (worker.crc->compute(password.data(), password.size()) == worker.config->target) {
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
        search::Config config = {};
        ProgramOptionParser parser(
            {
                {"-workers", intCallback(config.workerCount)},
                {"-alphabet", stringCallback(config.alphabet)},
                {"-length", intCallback(config.passwordLength)},
            },
            search::targetCallback(config)
        );
        parser.parse(argc, (const char**)argv);
        search::validate(config);
        const crc64::Crc64 crc = crc64::Crc64::make();
        pthread_mutex_t mutex;
        if (pthread_mutex_init(&mutex, nullptr) != 0) {
            throw std::runtime_error("pthread_mutex_init failed");
        }
        bool stop = false;
        std::optional<uint64_t> result;
        std::vector<pthread_t> threads(config.workerCount);
        std::vector<Worker> workers(config.workerCount);
        int32_t created = 0;
        for (int32_t i = 0; i < config.workerCount; i++) {
            workers[i] = {&config, &crc, &mutex, &stop, &result, i};
            if (pthread_create(&threads[i], nullptr, runWorker, &workers[i]) != 0) {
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
        if (created != config.workerCount) {
            throw std::runtime_error("pthread_create failed");
        }
        if (!result) {
            std::cout << "Password not found\n";
            return 1;
        }
        std::string password(config.passwordLength, '\0');
        uint64_t value = *result;
        for (int32_t i = config.passwordLength; i > 0; i--) {
            password[i - 1] = config.alphabet[value % config.alphabet.size()];
            value /= config.alphabet.size();
        }
        std::cout << password << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
