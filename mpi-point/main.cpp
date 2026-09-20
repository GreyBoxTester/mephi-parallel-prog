#include "bruteforce.h"

#include <algorithm>
#include <array>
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
            std::array<uint64_t, 2> message{local ? 1ULL : 0ULL, local.value_or(0)};
            if (rank == 0) {
                result = local;
                for (int32_t source = 1; source < size; source++) {
                    std::array<uint64_t, 2> received{};
                    MPI_Recv(received.data(), 2, MPI_UINT64_T, source, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
                    if (received[0]) {
                        result = received[1];
                    }
                }
                message = {result ? 1ULL : 0ULL, result.value_or(0)};
                for (int32_t destination = 1; destination < size; destination++) {
                    MPI_Send(message.data(), 2, MPI_UINT64_T, destination, 1, MPI_COMM_WORLD);
                }
            } else {
                MPI_Send(message.data(), 2, MPI_UINT64_T, 0, 0, MPI_COMM_WORLD);
                MPI_Recv(message.data(), 2, MPI_UINT64_T, 0, 1, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
                result = message[0] ? std::optional<uint64_t>(message[1]) : std::nullopt;
            }
            if (result) {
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
