#include "bruteforce.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <vector>

struct Worker {
    const bruteforce::Config* config;
    const crc64::Crc64* crc;
    bruteforce::ThreadResult* result;
    int32_t index;
};

DWORD WINAPI run_worker(void* argument) {
    auto& worker = *(Worker*)argument;
    const auto [begin, end] = bruteforce::range(worker.index);
    const auto found = bruteforce::search(*worker.config, *worker.crc, begin, end,
        [&] { return worker.result->stop.load(); });
    if (found) {
        worker.result->publish(*found);
    }
    return 0;
}

int main(int argc, char** argv) {
    try {
        const auto config = bruteforce::parse(argc, argv);
        const auto crc = crc64::Crc64::make();
        bruteforce::ThreadResult result;
        std::vector<Worker> workers(bruteforce::worker_count);
        std::vector<HANDLE> handles;
        for (int32_t i = 0; i < bruteforce::worker_count; i++) {
            workers[i] = {&config, &crc, &result, i};
            HANDLE handle = CreateThread(nullptr, 0, run_worker, &workers[i], 0, nullptr);
            if (!handle) {
                result.stop.store(true);
                break;
            }
            handles.push_back(handle);
        }
        if (!handles.empty()) {
            WaitForMultipleObjects((DWORD)handles.size(), handles.data(), TRUE, INFINITE);
        }
        for (HANDLE handle : handles) {
            CloseHandle(handle);
        }
        if (handles.size() != (size_t)bruteforce::worker_count) {
            throw std::runtime_error("CreateThread failed");
        }
        const auto found = result.get();
        bruteforce::print_result(config, found);
        return found ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
