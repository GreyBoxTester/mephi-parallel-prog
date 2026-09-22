#include "search_config.h"

#include <charconv>
#include <limits>
#include <stdexcept>
#include <vector>

namespace search {

OptionCallback targetCallback(Config& config) {
    return OptionCallback([&config](std::vector<std::string_view> parameters) {
        if (config.targetProvided) {
            throw std::invalid_argument("CRC64 value was provided more than once");
        }
        const std::string_view value = parameters[0];
        const auto result = std::from_chars(value.data(), value.data() + value.size(), config.target, 16);
        if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) {
            throw std::invalid_argument("invalid CRC64 hex value");
        }
        config.targetProvided = true;
    }, 1);
}

void validate(Config& config) {
    if (!config.targetProvided) {
        throw std::invalid_argument("CRC64 value is required");
    }
    if (config.workerCount <= 0) {
        throw std::invalid_argument("worker count must be a positive integer");
    }
    if (config.passwordLength <= 0 || config.passwordLength > maxPasswordLength) {
        throw std::invalid_argument("password length must be from 1 to " + std::to_string(maxPasswordLength));
    }
    if (config.alphabet.empty()) {
        throw std::invalid_argument("alphabet must not be empty");
    }

    bool used[256] = {};
    for (char symbol : config.alphabet) {
        const uint8_t index = (uint8_t)symbol;
        if (used[index]) {
            throw std::invalid_argument("alphabet symbols must be unique");
        }
        used[index] = true;
    }

    config.searchSpace = 1;
    for (int32_t i = 0; i < config.passwordLength; i++) {
        if (config.searchSpace > std::numeric_limits<uint64_t>::max() / config.alphabet.size()) {
            throw std::invalid_argument("search space does not fit in uint64_t");
        }
        config.searchSpace *= config.alphabet.size();
    }
}

} // namespace search
