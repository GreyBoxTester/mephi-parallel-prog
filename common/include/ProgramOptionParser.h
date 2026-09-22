#pragma once
#include <charconv>
#include <concepts>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class OptionCallback {
public:
    OptionCallback(std::function<void(std::vector<std::string_view>)> callback, int paramCount);
    void operator()(std::vector<std::string_view> params) const;
    int getParameterCount() const;

private:
    std::function<void(std::vector<std::string_view>)> callback_;
    const int paramCount_;
};

class ProgramOptionParser {
public:
    ProgramOptionParser(std::unordered_map<std::string_view, OptionCallback> options);
    ProgramOptionParser(std::unordered_map<std::string_view, OptionCallback> options, OptionCallback defaultCallback);
    void parse(int argc, const char** argv) const;

private:
    std::unordered_map<std::string_view, OptionCallback> options_;
    OptionCallback defaultCallback_;
};

OptionCallback flagCallback(bool& flag);
OptionCallback stringCallback(std::string& str);
OptionCallback pathCallback(std::filesystem::path& path);

OptionCallback intCallback(std::integral auto& num, int base = 10) {
    return OptionCallback(
        [&num, base](std::vector<std::string_view> params) {
            if (std::from_chars(params[0].data(), params[0].data() + params[0].size(), num, base).ec != std::errc{}) {
                throw std::invalid_argument("bad parameter value " + std::string(params[0]));
            }
        },
        1
    );
}

OptionCallback floatCallback(std::floating_point auto& num) {
    return OptionCallback(
        [&num](std::vector<std::string_view> params) {
            if (std::from_chars(params[0].data(), params[0].data() + params[0].size(), num).ec != std::errc{}) {
                throw std::invalid_argument("bad parameter value " + std::string(params[0]));
            }
        },
        1
    );
}
