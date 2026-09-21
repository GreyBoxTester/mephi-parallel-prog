#include "crc64.h"

#include <pthread.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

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
    pthread_mutex_t mutex;
    int32_t stop;
    int32_t found;
    uint64_t result;
};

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
        SharedState* state = (SharedState*)mmap(nullptr, sizeof(SharedState),
            PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        if (state == MAP_FAILED) {
            throw std::runtime_error("mmap failed");
        }
        state->stop = 0;
        state->found = 0;

        pthread_mutexattr_t attr;
        if (pthread_mutexattr_init(&attr) != 0) {
            munmap(state, sizeof(SharedState));
            throw std::runtime_error("pthread_mutexattr_init failed");
        }
        if (pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED) != 0 ||
            pthread_mutex_init(&state->mutex, &attr) != 0) {
            pthread_mutexattr_destroy(&attr);
            munmap(state, sizeof(SharedState));
            throw std::runtime_error("process-shared mutex initialization failed");
        }
        pthread_mutexattr_destroy(&attr);

        std::vector<pid_t> children;
        for (int32_t worker = 0; worker < worker_count; worker++) {
            const pid_t pid = fork();
            if (pid == 0) {
                const uint64_t begin = search_space * worker / worker_count;
                const uint64_t end = search_space * (worker + 1) / worker_count;
                for (uint64_t i = begin; i < end; i++) {
                    if (i % stop_check_interval == 0) {
                        pthread_mutex_lock(&state->mutex);
                        const bool stop = state->stop != 0;
                        pthread_mutex_unlock(&state->mutex);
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
                        pthread_mutex_lock(&state->mutex);
                        if (!state->found) {
                            state->result = i;
                            state->found = 1;
                            state->stop = 1;
                        }
                        pthread_mutex_unlock(&state->mutex);
                        break;
                    }
                }
                _exit(0);
            }
            if (pid < 0) {
                pthread_mutex_lock(&state->mutex);
                state->stop = 1;
                pthread_mutex_unlock(&state->mutex);
                break;
            }
            children.push_back(pid);
        }

        bool failed = children.size() != (size_t)worker_count;
        for (pid_t pid : children) {
            int status = 0;
            if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) ||
                WEXITSTATUS(status) != 0) {
                failed = true;
            }
        }
        const std::optional<uint64_t> result = state->found
            ? std::optional<uint64_t>(state->result) : std::nullopt;
        pthread_mutex_destroy(&state->mutex);
        munmap(state, sizeof(SharedState));
        if (failed) {
            throw std::runtime_error("fork worker failed");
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
