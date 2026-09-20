#include "bruteforce.h"

int main(int argc, char** argv) {
    try {
        const auto config = bruteforce::parse(argc, argv);
        const auto crc = crc64::Crc64::make();
        const auto result = bruteforce::search(config, crc, 0, bruteforce::search_space);
        bruteforce::print_result(config, result);
        return result ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
