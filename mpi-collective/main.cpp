#include "crc64.h"
#include "search_config.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <mpi.h>
#include <optional>
#include <string>

constexpr uint64_t chunkSize = 4096;

int main(int argc, char** argv) {
    try {
        search::Config config = {};
        ProgramOptionParser parser(
            {
                {"-alphabet", stringCallback(config.alphabet)},
                {"-length", intCallback(config.passwordLength)},
            },
            search::targetCallback(config)
        );
        parser.parse(argc, (const char**)argv);
        search::validate(config);
        MPI_Init(&argc, &argv);
        int rank = 0;
        int size = 0;
        MPI_Comm_rank(MPI_COMM_WORLD, &rank);
        MPI_Comm_size(MPI_COMM_WORLD, &size);
        config.workerCount = size;

        const crc64::Crc64 crc = crc64::Crc64::make();
        const uint64_t begin = config.searchSpace * (uint64_t)rank / config.workerCount;
        const uint64_t end = config.searchSpace * (uint64_t)(rank + 1) / config.workerCount;
        const uint64_t longestRange = (config.searchSpace + config.workerCount - 1) / config.workerCount;
        const uint64_t rounds = (longestRange + chunkSize - 1) / chunkSize;
        std::optional<uint64_t> result;
        std::string password(config.passwordLength, '\0');

        for (uint64_t round = 0; round < rounds; round++) {
            const uint64_t first = std::min(begin + round * chunkSize, end);
            const uint64_t last = std::min(first + chunkSize, end);
            std::optional<uint64_t> local;
            for (uint64_t i = first; i < last; i++) {
                uint64_t value = i;
                for (int32_t j = config.passwordLength; j > 0; j--) {
                    password[j - 1] = config.alphabet[value % config.alphabet.size()];
                    value /= config.alphabet.size();
                }
                if (crc.compute(password.data(), password.size()) == config.target) {
                    local = i;
                    break;
                }
            }

            const uint64_t localFound = local ? 1 : 0;
            uint64_t anyFound = 0;
            MPI_Allreduce(&localFound, &anyFound, 1, MPI_UINT64_T, MPI_MAX, MPI_COMM_WORLD);
            if (anyFound) {
                const uint64_t localIndex = local.value_or(0);
                uint64_t resultIndex = 0;
                MPI_Allreduce(&localIndex, &resultIndex, 1, MPI_UINT64_T, MPI_MAX, MPI_COMM_WORLD);
                result = resultIndex;
                break;
            }
        }

        if (rank == 0) {
            if (!result) {
                std::cout << "Password not found\n";
            } else {
                uint64_t value = *result;
                for (int32_t i = config.passwordLength; i > 0; i--) {
                    password[i - 1] = config.alphabet[value % config.alphabet.size()];
                    value /= config.alphabet.size();
                }
                std::cout << password << '\n';
            }
        }
        MPI_Finalize();
        return result ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
