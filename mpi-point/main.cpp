#include "crc64.h"
#include "search_config.h"

#include <algorithm>
#include <array>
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

            std::array<uint64_t, 2> message{local ? 1ULL : 0ULL, local.value_or(0)};
            if (rank == 0) {
                result = local;
                for (int source = 1; source < size; source++) {
                    std::array<uint64_t, 2> received = {};
                    MPI_Recv(received.data(), 2, MPI_UINT64_T, source, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
                    if (!result && received[0]) {
                        result = received[1];
                    }
                }
                message = {result ? 1ULL : 0ULL, result.value_or(0)};
                for (int destination = 1; destination < size; destination++) {
                    MPI_Send(message.data(), 2, MPI_UINT64_T, destination, 1, MPI_COMM_WORLD);
                }
            } else {
                MPI_Send(message.data(), 2, MPI_UINT64_T, 0, 0, MPI_COMM_WORLD);
                MPI_Recv(message.data(), 2, MPI_UINT64_T, 0, 1, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
                result = message[0]
                             ? std::optional<uint64_t>(message[1])
                             : std::nullopt;
            }
            if (result) {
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
