#include "crc64.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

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
    HANDLE stop_event;
    CRITICAL_SECTION* critical_section;
    std::optional<uint64_t>* result;
    int32_t index;
};

DWORD WINAPI run_worker(void* argument) {
    Worker& worker = *(Worker*)argument;
    const uint64_t begin = search_space * worker.index / worker_count;
    const uint64_t end = search_space * (worker.index + 1) / worker_count;
    for (uint64_t i = begin; i < end; i++) {
        if (i % stop_check_interval == 0 &&
            WaitForSingleObject(worker.stop_event, 0) == WAIT_OBJECT_0) {
            break;
        }
        uint8_t password[password_length];
        uint64_t value = i;
        for (int32_t j = password_length; j > 0; j--) {
            password[j - 1] = (uint8_t)alphabet[value % alphabet.size()];
            value /= alphabet.size();
        }
        if (worker.crc->compute(password, password_length) == worker.target) {
            EnterCriticalSection(worker.critical_section);
            if (!*worker.result) {
                *worker.result = i;
                SetEvent(worker.stop_event);
            }
            LeaveCriticalSection(worker.critical_section);
            break;
        }
    }
    return 0;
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
        std::optional<uint64_t> result;
        CRITICAL_SECTION critical_section;
        InitializeCriticalSection(&critical_section);
        HANDLE stop_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
        if (!stop_event) {
            DeleteCriticalSection(&critical_section);
            throw std::runtime_error("CreateEvent failed");
        }

        std::vector<Worker> workers(worker_count);
        std::vector<HANDLE> handles;
        for (int32_t i = 0; i < worker_count; i++) {
            workers[i] = {target, &crc, stop_event, &critical_section, &result, i};
            HANDLE handle = CreateThread(nullptr, 0, run_worker, &workers[i], 0, nullptr);
            if (!handle) {
                SetEvent(stop_event);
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
        CloseHandle(stop_event);
        DeleteCriticalSection(&critical_section);
        if (handles.size() != (size_t)worker_count) {
            throw std::runtime_error("CreateThread failed");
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
