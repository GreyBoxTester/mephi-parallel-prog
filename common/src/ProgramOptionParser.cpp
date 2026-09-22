#include "ProgramOptionParser.h"
#include <stdexcept>

OptionCallback::OptionCallback(std::function<void(std::vector<std::string_view>)> callback, int paramCount)
    : callback_(std::move(callback)), paramCount_(paramCount) {}

void OptionCallback::operator()(std::vector<std::string_view> params) const {
    callback_(std::move(params));
}

int OptionCallback::getParameterCount() const {
    return paramCount_;
}

ProgramOptionParser::ProgramOptionParser(std::unordered_map<std::string_view, OptionCallback> options)
    : ProgramOptionParser(
          std::move(options),
          OptionCallback([](std::vector<std::string_view> params) {
              throw std::runtime_error("unexpected parameter " + std::string(params[0]));
          },
                         1)
      ) {}

ProgramOptionParser::ProgramOptionParser(std::unordered_map<std::string_view, OptionCallback> options, OptionCallback defaultCallback)
    : options_(std::move(options)), defaultCallback_(std::move(defaultCallback)) {
    if (defaultCallback_.getParameterCount() != 1) {
        throw std::invalid_argument("default callback has to have one input parameter");
    }
}

void ProgramOptionParser::parse(int argc, const char** argv) const {
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] != '-') {
            defaultCallback_({argv[i]});
            continue;
        }

        std::string_view option = argv[i] + 1;
        auto it = options_.find(option);
        if (it == options_.end()) {
            throw std::runtime_error("invalid option " + std::string(argv[i]));
        }

        const OptionCallback& callback = it->second;
        std::vector<std::string_view> params;
        for (int j = 0; j < callback.getParameterCount(); j++) {
            i++;
            if (i >= argc) {
                throw std::runtime_error("not enough parameters for option " + std::string(it->first));
            }
            params.push_back(argv[i]);
        }

        callback(std::move(params));
    }
}

OptionCallback flagCallback(bool& flag) {
    return OptionCallback([&flag](std::vector<std::string_view>) { flag = true; }, 0);
}

OptionCallback stringCallback(std::string& str) {
    return OptionCallback([&str](std::vector<std::string_view> params) { str = params[0]; }, 1);
}

OptionCallback pathCallback(std::filesystem::path& path) {
    return OptionCallback([&path](std::vector<std::string_view> params) { path = params[0]; }, 1);
}
