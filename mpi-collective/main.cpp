#include "bruteforce.h"

#include <algorithm>
#include <mpi.h>

int main(int argc, char** argv) {
    try {
        const auto config = bruteforce::parse(argc, argv);
        MPI_Init(&argc, &argv);
        int rank = 0;
        int size = 0;
        MPI_Comm_rank(MPI_COMM_WORLD, &rank);
        MPI_Comm_size(MPI_COMM_WORLD, &size);
        if (size != bruteforce::worker_count) {
            if (rank == 0) {
                std::cerr << "run with four MPI processes\n";
            }
            MPI_Finalize();
            return 2;
        }
        const auto crc = crc64::Crc64::make();
        const auto [begin, end] = bruteforce::range(rank);
        constexpr uint64_t chunk = 4096;
        const uint64_t longest_range =
            (bruteforce::search_space + bruteforce::worker_count - 1) /
            bruteforce::worker_count;
        const uint64_t rounds = (longest_range + chunk - 1) / chunk;
        std::optional<uint64_t> result;
        for (uint64_t round = 0; round < rounds; round++) {
            const uint64_t first = std::min(begin + round * chunk, end);
            const uint64_t last = std::min(first + chunk, end);
            const auto local = bruteforce::search(config, crc, first, last);
            const uint64_t local_found = local ? 1 : 0;
            uint64_t any_found = 0;
            MPI_Allreduce(&local_found, &any_found, 1, MPI_UINT64_T, MPI_MAX, MPI_COMM_WORLD);
            if (any_found) {
                const uint64_t local_index = local.value_or(0);
                uint64_t result_index = 0;
                MPI_Allreduce(&local_index, &result_index, 1, MPI_UINT64_T, MPI_MAX, MPI_COMM_WORLD);
                result = result_index;
                break;
            }
        }
        if (rank == 0) {
            bruteforce::print_result(config, result);
        }
        MPI_Finalize();
        return result ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
