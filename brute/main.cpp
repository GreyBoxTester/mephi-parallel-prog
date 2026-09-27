#include "crc64.h"
#include "SearchConfig.h"

#include <cstdint>
#include <iostream>
#include <optional>
#include <string>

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

        const crc64::Crc64 crc = crc64::Crc64::make();

        std::optional<uint64_t> result;
        std::string password(config.passwordLength, '\0');
        for (uint64_t i = 0; i < config.searchSpace; i++) {
            uint64_t value = i;
            for (int32_t j = config.passwordLength; j > 0; j--) {
                password[j - 1] = config.alphabet[value % config.alphabet.size()];
                value /= config.alphabet.size();
            }
            if (crc.compute(password.data(), password.size()) == config.target) {
                result = i;
                break;
            }
        }

        if (!result) {
            std::cout << "Password not found\n";
            return 1;
        }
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
