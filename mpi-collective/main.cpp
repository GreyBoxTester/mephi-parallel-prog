#include "crc64.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <mpi.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

constexpr uint64_t search_space = 3521614606208ULL;
constexpr int32_t worker_count = 4;
constexpr int32_t password_length = 7;
constexpr uint64_t chunk_size = 4096;
constexpr std::string_view alphabet =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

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

        MPI_Init(&argc, &argv);
        int rank = 0;
        int size = 0;
        MPI_Comm_rank(MPI_COMM_WORLD, &rank);
        MPI_Comm_size(MPI_COMM_WORLD, &size);
        if (size != worker_count) {
            if (rank == 0) {
                std::cerr << "run with four MPI processes\n";
            }
            MPI_Finalize();
            return 2;
        }

        const crc64::Crc64 crc = crc64::Crc64::make();
        const uint64_t begin = search_space * (uint64_t)rank / worker_count;
        const uint64_t end = search_space * (uint64_t)(rank + 1) / worker_count;
        const uint64_t longest_range =
            (search_space + worker_count - 1) / worker_count;
        const uint64_t rounds = (longest_range + chunk_size - 1) / chunk_size;
        std::optional<uint64_t> result;

        for (uint64_t round = 0; round < rounds; round++) {
            const uint64_t first = std::min(begin + round * chunk_size, end);
            const uint64_t last = std::min(first + chunk_size, end);
            std::optional<uint64_t> local;
            for (uint64_t i = first; i < last; i++) {
                uint8_t password[password_length];
                uint64_t value = i;
                for (int32_t j = password_length; j > 0; j--) {
                    password[j - 1] = (uint8_t)alphabet[value % alphabet.size()];
                    value /= alphabet.size();
                }
                if (crc.compute(password, password_length) == target) {
                    local = i;
                    break;
                }
            }

            const uint64_t local_found = local ? 1 : 0;
            uint64_t any_found = 0;
            MPI_Allreduce(&local_found, &any_found, 1, MPI_UINT64_T, MPI_MAX,
                MPI_COMM_WORLD);
            if (any_found) {
                const uint64_t local_index = local.value_or(0);
                uint64_t result_index = 0;
                MPI_Allreduce(&local_index, &result_index, 1, MPI_UINT64_T,
                    MPI_MAX, MPI_COMM_WORLD);
                result = result_index;
                break;
            }
        }

        if (rank == 0) {
            if (!result) {
                std::cout << "Password not found\n";
            } else {
                uint8_t password[password_length];
                uint64_t value = *result;
                for (int32_t i = password_length; i > 0; i--) {
                    password[i - 1] = (uint8_t)alphabet[value % alphabet.size()];
                    value /= alphabet.size();
                }
                std::cout << std::string((const char*)password, password_length) << '\n';
            }
        }
        MPI_Finalize();
        return result ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
