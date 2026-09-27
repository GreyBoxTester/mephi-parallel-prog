#include "crc64.h"
#include "ProgramOptionParser.h"

#include <iomanip>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    try {
        std::string password;
        ProgramOptionParser parser({}, stringCallback(password));
        parser.parse(argc, (const char**)argv);

        const crc64::Crc64 crc = crc64::Crc64::make();

        std::cout << std::hex << std::setfill('0') << std::setw(16) << crc.compute(password.data(), password.size()) << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
