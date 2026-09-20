#include "bruteforce.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <string>
#include <vector>

struct SharedState {
    int32_t stop;
    int32_t found;
    uint64_t result;
};

int worker_main(int argc, char** argv) {
    if (argc != 6) {
        return 2;
    }
    char* inputs[] = {argv[0], argv[2]};
    const auto config = bruteforce::parse(2, inputs);
    const int32_t index = (int32_t)std::stoi(argv[3]);
    HANDLE mapping = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, argv[4]);
    HANDLE semaphore = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, argv[5]);
    if (!mapping || !semaphore) {
        return 2;
    }
    auto* state = (SharedState*)MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedState));
    if (!state) {
        return 2;
    }
    const auto crc = crc64::Crc64::make();
    const auto [begin, end] = bruteforce::range(index);
    const auto found = bruteforce::search(config, crc, begin, end, [&] {
        WaitForSingleObject(semaphore, INFINITE);
        const bool stop = state->stop != 0;
        ReleaseSemaphore(semaphore, 1, nullptr);
        return stop;
    });
    if (found) {
        WaitForSingleObject(semaphore, INFINITE);
        if (!state->stop) {
            state->result = *found;
            state->found = 1;
            state->stop = 1;
        }
        ReleaseSemaphore(semaphore, 1, nullptr);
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
        const auto config = bruteforce::parse(argc, argv);
        const auto id = std::to_string(GetCurrentProcessId());
        const std::string mapping_name = "Local\\mephi_crc64_map_" + id;
        const std::string semaphore_name = "Local\\mephi_crc64_sem_" + id;
        HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
            0, sizeof(SharedState), mapping_name.c_str());
        HANDLE semaphore = CreateSemaphoreA(nullptr, 1, 1, semaphore_name.c_str());
        if (!mapping || !semaphore) {
            throw std::runtime_error("shared mapping or semaphore creation failed");
        }
        auto* state = (SharedState*)MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedState));
        if (!state) {
            throw std::runtime_error("MapViewOfFile failed");
        }
        state->stop = 0;
        state->found = 0;
        char path[MAX_PATH];
        if (!GetModuleFileNameA(nullptr, path, MAX_PATH)) {
            throw std::runtime_error("GetModuleFileName failed");
        }
        std::vector<PROCESS_INFORMATION> children;
        for (int32_t i = 0; i < bruteforce::worker_count; i++) {
            std::string command = "\"" + std::string(path) + "\" --worker " + std::string(argv[1]) +
                " " + std::to_string(i) + " " + mapping_name + " " + semaphore_name;
            STARTUPINFOA startup{};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION child{};
            if (!CreateProcessA(path, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                    &startup, &child)) {
                WaitForSingleObject(semaphore, INFINITE);
                state->stop = 1;
                ReleaseSemaphore(semaphore, 1, nullptr);
                break;
            }
            children.push_back(child);
        }
        bool failed = children.size() != (size_t)bruteforce::worker_count;
        for (const auto& child : children) {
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
        bruteforce::print_result(config, result);
        return result ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
