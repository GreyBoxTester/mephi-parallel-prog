#include "bruteforce.h"

#include <pthread.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <vector>

struct SharedState {
    pthread_mutex_t mutex;
    int32_t stop;
    int32_t found;
    uint64_t result;
};

int main(int argc, char** argv) {
    try {
        const auto config = bruteforce::parse(argc, argv);
        const auto crc = crc64::Crc64::make();
        auto* state = (SharedState*)mmap(nullptr, sizeof(SharedState), PROT_READ | PROT_WRITE,
            MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        if (state == MAP_FAILED) {
            throw std::runtime_error("mmap failed");
        }
        state->stop = 0;
        state->found = 0;
        pthread_mutexattr_t attr;
        if (pthread_mutexattr_init(&attr) != 0 ||
            pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED) != 0 ||
            pthread_mutex_init(&state->mutex, &attr) != 0) {
            throw std::runtime_error("process-shared mutex initialization failed");
        }
        pthread_mutexattr_destroy(&attr);

        std::vector<pid_t> children;
        for (int32_t i = 0; i < bruteforce::worker_count; i++) {
            const pid_t pid = fork();
            if (pid == 0) {
                const auto [begin, end] = bruteforce::range(i);
                const auto found = bruteforce::search(config, crc, begin, end, [&] {
                    pthread_mutex_lock(&state->mutex);
                    const bool stop = state->stop != 0;
                    pthread_mutex_unlock(&state->mutex);
                    return stop;
                });
                if (found) {
                    pthread_mutex_lock(&state->mutex);
                    if (!state->stop) {
                        state->result = *found;
                        state->found = 1;
                        state->stop = 1;
                    }
                    pthread_mutex_unlock(&state->mutex);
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

        bool failed = children.size() != (size_t)bruteforce::worker_count;
        for (const pid_t pid : children) {
            int status = 0;
            if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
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
        bruteforce::print_result(config, result);
        return result ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
