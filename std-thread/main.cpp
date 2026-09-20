#include "bruteforce.h"

#include <atomic>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    try {
        const auto config = bruteforce::parse(argc, argv);
        const auto crc = crc64::Crc64::make();
        bruteforce::ThreadResult result;
        std::vector<std::thread> threads;
        threads.reserve(bruteforce::worker_count);
        try {
            for (int32_t i = 0; i < bruteforce::worker_count; i++) {
                threads.emplace_back([&, i] {
                    const auto [begin, end] = bruteforce::range(i);
                    const auto found = bruteforce::search(config, crc, begin, end,
                        [&] { return result.stop.load(); });
                    if (found) {
                        result.publish(*found);
                    }
                });
            }
        } catch (...) {
            result.stop.store(true);
            for (auto& thread : threads) {
                thread.join();
            }
            throw;
        }
        for (auto& thread : threads) {
            thread.join();
        }
        const auto found = result.get();
        bruteforce::print_result(config, found);
        return found ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
