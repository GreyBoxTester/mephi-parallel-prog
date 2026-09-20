#include "bruteforce.h"

#include <atomic>
#include <omp.h>

int main(int argc, char** argv) {
    try {
        const auto config = bruteforce::parse(argc, argv);
        const auto crc = crc64::Crc64::make();
        bruteforce::ThreadResult result;
        std::atomic<bool> wrong_thread_count = false;
        omp_set_dynamic(0);
#pragma omp parallel num_threads(bruteforce::worker_count)
        {
            if (omp_get_num_threads() != bruteforce::worker_count) {
                wrong_thread_count.store(true);
            } else {
                const auto [begin, end] = bruteforce::range(omp_get_thread_num());
                const auto found = bruteforce::search(config, crc, begin, end,
                    [&] { return result.stop.load(); });
                if (found) {
                    result.publish(*found);
                }
            }
        }
        if (wrong_thread_count) {
            throw std::runtime_error("OpenMP did not start four threads");
        }
        const auto found = result.get();
        bruteforce::print_result(config, found);
        return found ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
