#include "bruteforce.h"

#include <atomic>
#include <pthread.h>
#include <vector>

struct Worker {
    const bruteforce::Config* config;
    const crc64::Crc64* crc;
    bruteforce::ThreadResult* result;
    int32_t index;
};

void* run_worker(void* argument) {
    auto& worker = *(Worker*)argument;
    const auto [begin, end] = bruteforce::range(worker.index);
    const auto found = bruteforce::search(*worker.config, *worker.crc, begin, end,
        [&] { return worker.result->stop.load(); });
    if (found) {
        worker.result->publish(*found);
    }
    return nullptr;
}

int main(int argc, char** argv) {
    try {
        const auto config = bruteforce::parse(argc, argv);
        const auto crc = crc64::Crc64::make();
        bruteforce::ThreadResult result;
        std::vector<pthread_t> threads(bruteforce::worker_count);
        std::vector<Worker> workers(bruteforce::worker_count);
        int32_t created = 0;
        for (int32_t i = 0; i < bruteforce::worker_count; i++) {
            workers[i] = {&config, &crc, &result, i};
            if (pthread_create(&threads[i], nullptr, run_worker, &workers[i]) != 0) {
                result.stop.store(true);
                break;
            }
            created++;
        }
        for (int32_t i = 0; i < created; i++) {
            pthread_join(threads[i], nullptr);
        }
        if (created != bruteforce::worker_count) {
            throw std::runtime_error("pthread_create failed");
        }
        const auto found = result.get();
        bruteforce::print_result(config, found);
        return found ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
