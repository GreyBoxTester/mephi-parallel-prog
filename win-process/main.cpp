#include "crc64.h"
#include "search_config.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <charconv>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

constexpr uint64_t stopCheckInterval = 4096;

struct SharedState {
    int32_t stop;
    int32_t found;
    uint64_t result;
    uint64_t target;
    uint64_t searchSpace;
    int32_t workerCount;
    int32_t passwordLength;
    int32_t alphabetLength;
    char alphabet[256];
};

int workerMain(int argc, char** argv) {
    if (argc != 5) {
        return 2;
    }
    int32_t worker = 0;
    const std::string_view workerText = argv[2];
    const auto parsed = std::from_chars(workerText.data(), workerText.data() + workerText.size(), worker);
    if (parsed.ec != std::errc{} || parsed.ptr != workerText.data() + workerText.size() || worker < 0) {
        return 2;
    }
    HANDLE mapping = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, argv[3]);
    HANDLE semaphore = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, argv[4]);
    if (!mapping || !semaphore) {
        return 2;
    }
    SharedState* state = (SharedState*)MapViewOfFile(
        mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedState)
    );
    if (!state) {
        CloseHandle(semaphore);
        CloseHandle(mapping);
        return 2;
    }

    const crc64::Crc64 crc = crc64::Crc64::make();
    const std::string_view alphabet(state->alphabet, state->alphabetLength);
    const uint64_t begin = state->searchSpace * worker / state->workerCount;
    const uint64_t end = state->searchSpace * (worker + 1) / state->workerCount;
    std::string password(state->passwordLength, '\0');
    for (uint64_t i = begin; i < end; i++) {
        if (i % stopCheckInterval == 0) {
            WaitForSingleObject(semaphore, INFINITE);
            const bool stop = state->stop != 0;
            ReleaseSemaphore(semaphore, 1, nullptr);
            if (stop) {
                break;
            }
        }
        uint64_t value = i;
        for (int32_t j = state->passwordLength; j > 0; j--) {
            password[j - 1] = alphabet[value % alphabet.size()];
            value /= alphabet.size();
        }
        if (crc.compute(password.data(), password.size()) == state->target) {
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
            return workerMain(argc, argv);
        }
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

        const std::string id = std::to_string(GetCurrentProcessId());
        const std::string mappingName = "Local\\mephi_crc64_map_" + id;
        const std::string semaphoreName = "Local\\mephi_crc64_sem_" + id;
        HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(SharedState), mappingName.c_str());
        HANDLE semaphore = CreateSemaphoreA(nullptr, 1, 1, semaphoreName.c_str());
        if (!mapping || !semaphore) {
            throw std::runtime_error("shared mapping or semaphore creation failed");
        }
        SharedState* state = (SharedState*)MapViewOfFile(
            mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedState)
        );
        if (!state) {
            CloseHandle(semaphore);
            CloseHandle(mapping);
            throw std::runtime_error("MapViewOfFile failed");
        }
        state->stop = 0;
        state->found = 0;
        state->target = config.target;
        state->searchSpace = config.searchSpace;
        state->workerCount = config.workerCount;
        state->passwordLength = config.passwordLength;
        state->alphabetLength = (int32_t)config.alphabet.size();
        config.alphabet.copy(state->alphabet, config.alphabet.size());

        char path[MAX_PATH];
        if (!GetModuleFileNameA(nullptr, path, MAX_PATH)) {
            throw std::runtime_error("GetModuleFileName failed");
        }
        std::vector<PROCESS_INFORMATION> children;
        for (int32_t i = 0; i < config.workerCount; i++) {
            std::string command = "\"" + std::string(path) + "\" --worker " + std::to_string(i) + " " + mappingName + " " + semaphoreName;
            STARTUPINFOA startup = {};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION child = {};
            if (!CreateProcessA(path, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &child)) {
                WaitForSingleObject(semaphore, INFINITE);
                state->stop = 1;
                ReleaseSemaphore(semaphore, 1, nullptr);
                break;
            }
            children.push_back(child);
        }

        bool failed = children.size() != (size_t)config.workerCount;
        for (const PROCESS_INFORMATION& child : children) {
            WaitForSingleObject(child.hProcess, INFINITE);
            DWORD exitCode = 0;
            GetExitCodeProcess(child.hProcess, &exitCode);
            if (exitCode != 0) {
                failed = true;
            }
            CloseHandle(child.hThread);
            CloseHandle(child.hProcess);
        }
        const std::optional<uint64_t> result = state->found
                                                   ? std::optional<uint64_t>(state->result)
                                                   : std::nullopt;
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
