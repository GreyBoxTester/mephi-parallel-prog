#include "crc64.h"
#include "ProgramOptionParser.h"

#include <cstdint>
#include <iostream>
#include <iomanip>
#include <optional>
#include <string>

int main(int argc, char** argv) {
    try {
        std::string pass; 
        ProgramOptionParser parser({}, stringCallback(pass));
        parser.parse(argc, (const char**)argv);
        
        const crc64::Crc64 crc = crc64::Crc64::make();
        std::cout << std::hex << crc.compute(pass.c_str(), pass.size()) << std::endl;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
