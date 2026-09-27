#include "crc64.h"
#include "SearchConfig.h"

#include <atomic>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

constexpr uint64_t stopCheckInterval = 4096;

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

        std::atomic<bool> stop = false;
        std::mutex mutex;
        std::optional<uint64_t> result;
        std::vector<std::thread> threads;
        threads.reserve(config.workerCount);
        try {
            for (int32_t worker = 0; worker < config.workerCount; worker++) {
                threads.emplace_back([&, worker] {
                    const uint64_t begin = config.searchSpace * worker / config.workerCount;
                    const uint64_t end = config.searchSpace * (worker + 1) / config.workerCount;
                    std::string password(config.passwordLength, '\0');
                    for (uint64_t i = begin; i < end; i++) {
                        if (i % stopCheckInterval == 0 && stop.load()) {
                            break;
                        }

                        uint64_t value = i;
                        for (int32_t j = config.passwordLength; j > 0; j--) {
                            password[j - 1] = config.alphabet[value % config.alphabet.size()];
                            value /= config.alphabet.size();
                        }

                        if (crc.compute(password.data(), password.size()) == config.target) {
                            std::lock_guard lock(mutex);
                            if (!result) {
                                result = i;
                                stop.store(true);
                            }
                            break;
                        }
                    }
                });
            }
        } catch (...) {
            stop.store(true);
            for (std::thread& thread : threads) {
                thread.join();
            }
            throw;
        }

        for (std::thread& thread : threads) {
            thread.join();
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
