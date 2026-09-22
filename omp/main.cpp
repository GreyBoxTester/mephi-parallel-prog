#include "crc64.h"
#include "SearchConfig.h"

#include <cstdint>
#include <iostream>
#include <omp.h>
#include <optional>
#include <stdexcept>
#include <string>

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

        std::optional<uint64_t> result;
        bool stop = false;
        bool wrongThreadCount = false;
        omp_set_dynamic(0);
        #pragma omp parallel num_threads(config.workerCount)
        {
            if (omp_get_num_threads() != config.workerCount) {
                #pragma omp atomic write
                wrongThreadCount = true;
            } else {
                const int32_t worker = (int32_t)omp_get_thread_num();
                const uint64_t begin = config.searchSpace * worker / config.workerCount;
                const uint64_t end = config.searchSpace * (worker + 1) / config.workerCount;
                std::string password(config.passwordLength, '\0');
                for (uint64_t i = begin; i < end; i++) {
                    if (i % stopCheckInterval == 0) {
                        bool stopped = false;
                        #pragma omp atomic read
                        stopped = stop;
                        if (stopped) {
                            break;
                        }
                    }
                    uint64_t value = i;
                    for (int32_t j = config.passwordLength; j > 0; j--) {
                        password[j - 1] = config.alphabet[value % config.alphabet.size()];
                        value /= config.alphabet.size();
                    }
                    if (crc.compute(password.data(), password.size()) == config.target) {
                        #pragma omp critical
                        {
                            if (!result) {
                                result = i;
                            }
                        }
                        #pragma omp atomic write
                        stop = true;
                        break;
                    }
                }
            }
        }
        if (wrongThreadCount) {
            throw std::runtime_error("OpenMP did not start the requested worker count");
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
