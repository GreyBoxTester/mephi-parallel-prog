#include "crc64.h"
#include "search_config.h"

#include <cuda_runtime.h>

#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

constexpr uint32_t threadsPerBlock = 256;
constexpr uint32_t resultClaimed = 1;
constexpr uint32_t resultReady = 2;

__constant__ crc64::Crc64 deviceCrc;

__global__ void searchKernel(uint64_t target, uint64_t searchSpace, int32_t passwordLength, const char* alphabet, size_t alphabetSize, uint32_t* found, uint64_t* result) {
    const uint64_t begin = searchSpace * blockIdx.x / gridDim.x;
    const uint64_t end = searchSpace * (blockIdx.x + 1) / gridDim.x;
    for (uint64_t i = begin + threadIdx.x; i < end; i += blockDim.x) {
        if (atomicAdd(found, (uint32_t)0) != 0) {
            return;
        }
        char password[search::maxPasswordLength];
        uint64_t value = i;
        for (int32_t j = passwordLength; j > 0; j--) {
            password[j - 1] = alphabet[value % alphabetSize];
            value /= alphabetSize;
        }
        if (deviceCrc.compute(password, passwordLength) == target) {
            if (atomicCAS(found, (uint32_t)0, resultClaimed) == 0) {
                *result = i;
                atomicExch(found, resultReady);
            }
            return;
        }
    }
}

void check(cudaError_t status) {
    if (status != cudaSuccess) {
        throw std::runtime_error(cudaGetErrorString(status));
    }
}

int main(int argc, char** argv) {
    uint32_t* deviceFound = nullptr;
    uint64_t* deviceResult = nullptr;
    char* deviceAlphabet = nullptr;
    try {
        search::Config config = {};
        ProgramOptionParser parser(
            {
                {"-workers", intCallback(config.workerCount)},
                {"-alphabet", stringCallback(config.alphabet)},
                {"-length", intCallback(config.passwordLength)},
            },
            search::targetCallback(config)
        );
        parser.parse(argc, (const char**)argv);
        search::validate(config);
        const crc64::Crc64 crc = crc64::Crc64::make();
        check(cudaMemcpyToSymbol(deviceCrc, &crc, sizeof(crc)));
        check(cudaMalloc((void**)&deviceFound, sizeof(*deviceFound)));
        check(cudaMalloc((void**)&deviceResult, sizeof(*deviceResult)));
        check(cudaMalloc((void**)&deviceAlphabet, config.alphabet.size()));
        check(cudaMemcpy(deviceAlphabet, config.alphabet.data(), config.alphabet.size(), cudaMemcpyHostToDevice));
        check(cudaMemset(deviceFound, 0, sizeof(*deviceFound)));
        searchKernel<<<config.workerCount, threadsPerBlock>>>(config.target, config.searchSpace, config.passwordLength, deviceAlphabet, config.alphabet.size(), deviceFound, deviceResult);
        check(cudaGetLastError());
        check(cudaDeviceSynchronize());

        uint32_t found = 0;
        check(cudaMemcpy(&found, deviceFound, sizeof(found), cudaMemcpyDeviceToHost));
        std::optional<uint64_t> result;
        if (found == resultReady) {
            uint64_t index = 0;
            check(cudaMemcpy(&index, deviceResult, sizeof(index), cudaMemcpyDeviceToHost));
            result = index;
        }
        check(cudaFree(deviceFound));
        deviceFound = nullptr;
        check(cudaFree(deviceResult));
        deviceResult = nullptr;
        check(cudaFree(deviceAlphabet));
        deviceAlphabet = nullptr;

        if (!result) {
            std::cout << "Password not found\n";
            return 1;
        }
        std::string password(config.passwordLength, '\0');
        uint64_t value = *result;
        for (int32_t i = config.passwordLength; i > 0; i--) {
            password[i - 1] = config.alphabet[value % config.alphabet.size()];
            value /= config.alphabet.size();
        }
        std::cout << password << '\n';
        return 0;
    } catch (const std::exception& error) {
        if (deviceFound) {
            cudaFree(deviceFound);
        }
        if (deviceResult) {
            cudaFree(deviceResult);
        }
        if (deviceAlphabet) {
            cudaFree(deviceAlphabet);
        }
        std::cerr << error.what() << '\n';
        return 2;
    }
}
