#pragma once

#include "ProgramOptionParser.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace search {

constexpr int32_t defaultWorkerCount = 4;
constexpr int32_t defaultPasswordLength = 7;
constexpr int32_t maxPasswordLength = 64;
constexpr std::string_view defaultAlphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

struct Config {
    uint64_t target = 0;
    int32_t workerCount = defaultWorkerCount;
    int32_t passwordLength = defaultPasswordLength;
    std::string alphabet = std::string(defaultAlphabet);
    uint64_t searchSpace = 0;
    bool targetProvided = false;
};

OptionCallback targetCallback(Config& config);
void validate(Config& config);

} // namespace search
