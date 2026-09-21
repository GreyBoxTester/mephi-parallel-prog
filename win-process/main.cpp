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

struct SharedState {
    int32_t stop;
    int32_t found;
    uint64_t result;
};

int worker_main(int argc, char** argv) {
    if (argc != 6) {
        return 2;
    }
    size_t parsed = 0;
    const uint64_t target = std::stoull(argv[2], &parsed, 16);
    if (argv[2][parsed] != '\0') {
        return 2;
    }
    const int32_t worker = (int32_t)std::stoi(argv[3]);
    HANDLE mapping = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, argv[4]);
    HANDLE semaphore = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, argv[5]);
    if (!mapping || !semaphore) {
        return 2;
    }
    SharedState* state = (SharedState*)MapViewOfFile(
        mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedState));
    if (!state) {
        CloseHandle(semaphore);
        CloseHandle(mapping);
        return 2;
    }

    const crc64::Crc64 crc = crc64::Crc64::make();
    const uint64_t begin = search_space * worker / worker_count;
    const uint64_t end = search_space * (worker + 1) / worker_count;
    for (uint64_t i = begin; i < end; i++) {
        if (i % stop_check_interval == 0) {
            WaitForSingleObject(semaphore, INFINITE);
            const bool stop = state->stop != 0;
            ReleaseSemaphore(semaphore, 1, nullptr);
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
        if (crc.compute(password, password_length) == target) {
            WaitForSingleObject(semaphore, INFINITE);
            if (!state->found) {
                state->result = i;
                state->found = 1;
                state->stop = 1;
            }
            ReleaseSemaphore(semaphore, 1, nullptr);
            break;
        }
    }

    UnmapViewOfFile(state);
    CloseHandle(semaphore);
    CloseHandle(mapping);
    return 0;
}

int main(int argc, char** argv) {
    try {
        if (argc > 1 && std::string_view(argv[1]) == "--worker") {
            return worker_main(argc, argv);
        }
        if (argc != 2) {
            throw std::invalid_argument("usage: PROGRAM <crc64-hex>");
        }
        size_t parsed = 0;
        std::stoull(argv[1], &parsed, 16);
        if (argv[1][parsed] != '\0') {
            throw std::invalid_argument("invalid CRC64 hex value");
        }

        const std::string id = std::to_string(GetCurrentProcessId());
        const std::string mapping_name = "Local\\mephi_crc64_map_" + id;
        const std::string semaphore_name = "Local\\mephi_crc64_sem_" + id;
        HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
            0, sizeof(SharedState), mapping_name.c_str());
        HANDLE semaphore = CreateSemaphoreA(nullptr, 1, 1, semaphore_name.c_str());
        if (!mapping || !semaphore) {
            throw std::runtime_error("shared mapping or semaphore creation failed");
        }
        SharedState* state = (SharedState*)MapViewOfFile(
            mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedState));
        if (!state) {
            CloseHandle(semaphore);
            CloseHandle(mapping);
            throw std::runtime_error("MapViewOfFile failed");
        }
        state->stop = 0;
        state->found = 0;

        char path[MAX_PATH];
        if (!GetModuleFileNameA(nullptr, path, MAX_PATH)) {
            throw std::runtime_error("GetModuleFileName failed");
        }
        std::vector<PROCESS_INFORMATION> children;
        for (int32_t i = 0; i < worker_count; i++) {
            std::string command = "\"" + std::string(path) + "\" --worker " +
                std::string(argv[1]) + " " + std::to_string(i) + " " +
                mapping_name + " " + semaphore_name;
            STARTUPINFOA startup{};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION child{};
            if (!CreateProcessA(path, command.data(), nullptr, nullptr, FALSE, 0,
                    nullptr, nullptr, &startup, &child)) {
                WaitForSingleObject(semaphore, INFINITE);
                state->stop = 1;
                ReleaseSemaphore(semaphore, 1, nullptr);
                break;
            }
            children.push_back(child);
        }

        bool failed = children.size() != (size_t)worker_count;
        for (const PROCESS_INFORMATION& child : children) {
            WaitForSingleObject(child.hProcess, INFINITE);
            DWORD exit_code = 0;
            GetExitCodeProcess(child.hProcess, &exit_code);
            if (exit_code != 0) {
                failed = true;
            }
            CloseHandle(child.hThread);
            CloseHandle(child.hProcess);
        }
        const std::optional<uint64_t> result = state->found
            ? std::optional<uint64_t>(state->result) : std::nullopt;
        UnmapViewOfFile(state);
        CloseHandle(semaphore);
        CloseHandle(mapping);
        if (failed) {
            throw std::runtime_error("CreateProcess worker failed");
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
