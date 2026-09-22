#include "crc64.h"
#include "search_config.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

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
    HANDLE stopEvent;
    CRITICAL_SECTION* criticalSection;
    std::optional<uint64_t>* result;
    int32_t index;
};

DWORD WINAPI runWorker(void* argument) {
    Worker& worker = *(Worker*)argument;
    const uint64_t begin = worker.config->searchSpace * worker.index / worker.config->workerCount;
    const uint64_t end = worker.config->searchSpace * (worker.index + 1) / worker.config->workerCount;
    std::string password(worker.config->passwordLength, '\0');
    for (uint64_t i = begin; i < end; i++) {
        if (i % stopCheckInterval == 0 && WaitForSingleObject(worker.stopEvent, 0) == WAIT_OBJECT_0) {
            break;
        }
        uint64_t value = i;
        for (int32_t j = worker.config->passwordLength; j > 0; j--) {
            password[j - 1] = worker.config->alphabet[value % worker.config->alphabet.size()];
            value /= worker.config->alphabet.size();
        }
        if (worker.crc->compute(password.data(), password.size()) == worker.config->target) {
            EnterCriticalSection(worker.criticalSection);
            if (!*worker.result) {
                *worker.result = i;
                SetEvent(worker.stopEvent);
            }
            LeaveCriticalSection(worker.criticalSection);
            break;
        }
    }
    return 0;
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
        
        std::optional<uint64_t> result;
        CRITICAL_SECTION criticalSection;
        InitializeCriticalSection(&criticalSection);
        
        HANDLE stopEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
        if (!stopEvent) {
            DeleteCriticalSection(&criticalSection);
            throw std::runtime_error("CreateEvent failed");
        }

        std::vector<Worker> workers(config.workerCount);
        std::vector<HANDLE> handles;
        for (int32_t i = 0; i < config.workerCount; i++) {
            workers[i] = {&config, &crc, stopEvent, &criticalSection, &result, i};
            HANDLE handle = CreateThread(nullptr, 0, runWorker, &workers[i], 0, nullptr);
            if (!handle) {
                SetEvent(stopEvent);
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
        CloseHandle(stopEvent);
        DeleteCriticalSection(&criticalSection);
        if (handles.size() != (size_t)config.workerCount) {
            throw std::runtime_error("CreateThread failed");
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
