#include "crc64.h"

#include <cuda/std/array>
#include <cuda_runtime.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

constexpr uint64_t search_space = 3521614606208ULL;
constexpr uint32_t worker_count = 4;
constexpr int32_t password_length = 7;
constexpr uint32_t threads_per_block = 256;
constexpr std::string_view host_alphabet =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

__constant__ crc64::Crc64 device_crc;
__constant__ cuda::std::array alphabet{
    (uint8_t)'0', (uint8_t)'1', (uint8_t)'2', (uint8_t)'3', (uint8_t)'4',
    (uint8_t)'5', (uint8_t)'6', (uint8_t)'7', (uint8_t)'8', (uint8_t)'9',
    (uint8_t)'A', (uint8_t)'B', (uint8_t)'C', (uint8_t)'D', (uint8_t)'E',
    (uint8_t)'F', (uint8_t)'G', (uint8_t)'H', (uint8_t)'I', (uint8_t)'J',
    (uint8_t)'K', (uint8_t)'L', (uint8_t)'M', (uint8_t)'N', (uint8_t)'O',
    (uint8_t)'P', (uint8_t)'Q', (uint8_t)'R', (uint8_t)'S', (uint8_t)'T',
    (uint8_t)'U', (uint8_t)'V', (uint8_t)'W', (uint8_t)'X', (uint8_t)'Y',
    (uint8_t)'Z', (uint8_t)'a', (uint8_t)'b', (uint8_t)'c', (uint8_t)'d',
    (uint8_t)'e', (uint8_t)'f', (uint8_t)'g', (uint8_t)'h', (uint8_t)'i',
    (uint8_t)'j', (uint8_t)'k', (uint8_t)'l', (uint8_t)'m', (uint8_t)'n',
    (uint8_t)'o', (uint8_t)'p', (uint8_t)'q', (uint8_t)'r', (uint8_t)'s',
    (uint8_t)'t', (uint8_t)'u', (uint8_t)'v', (uint8_t)'w', (uint8_t)'x',
    (uint8_t)'y', (uint8_t)'z'};

__global__ void search_kernel(uint64_t target, uint32_t* found, uint64_t* result) {
    const uint64_t begin = search_space * blockIdx.x / gridDim.x;
    const uint64_t end = search_space * (blockIdx.x + 1) / gridDim.x;
    for (uint64_t i = begin + threadIdx.x; i < end; i += blockDim.x) {
        if (atomicAdd(found, (uint32_t)0) != 0) {
            return;
        }
        uint8_t password[password_length];
        uint64_t value = i;
        for (int32_t j = password_length; j > 0; j--) {
            password[j - 1] = alphabet[value % alphabet.size()];
            value /= alphabet.size();
        }
        if (device_crc.compute(password, password_length) == target) {
            if (atomicCAS(found, (uint32_t)0, (uint32_t)1) == 0) {
                *result = i;
                atomicExch(found, (uint32_t)2);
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
    uint32_t* device_found = nullptr;
    uint64_t* device_result = nullptr;
    try {
        if (argc != 2) {
            throw std::invalid_argument("usage: PROGRAM <crc64-hex>");
        }
        size_t parsed = 0;
        const uint64_t target = std::stoull(argv[1], &parsed, 16);
        if (argv[1][parsed] != '\0') {
            throw std::invalid_argument("invalid CRC64 hex value");
        }

        const crc64::Crc64 crc = crc64::Crc64::make();
        check(cudaMemcpyToSymbol(device_crc, &crc, sizeof(crc)));
        check(cudaMalloc((void**)&device_found, sizeof(*device_found)));
        check(cudaMalloc((void**)&device_result, sizeof(*device_result)));
        check(cudaMemset(device_found, 0, sizeof(*device_found)));
        search_kernel<<<worker_count, threads_per_block>>>(
            target, device_found, device_result);
        check(cudaGetLastError());
        check(cudaDeviceSynchronize());

        uint32_t found = 0;
        check(cudaMemcpy(&found, device_found, sizeof(found), cudaMemcpyDeviceToHost));
        std::optional<uint64_t> result;
        if (found == 2) {
            uint64_t index = 0;
            check(cudaMemcpy(&index, device_result, sizeof(index), cudaMemcpyDeviceToHost));
            result = index;
        }
        check(cudaFree(device_found));
        device_found = nullptr;
        check(cudaFree(device_result));
        device_result = nullptr;

        if (!result) {
            std::cout << "Password not found\n";
            return 1;
        }
        uint8_t password[password_length];
        uint64_t value = *result;
        for (int32_t i = password_length; i > 0; i--) {
            password[i - 1] = (uint8_t)host_alphabet[value % host_alphabet.size()];
            value /= host_alphabet.size();
        }
        std::cout << std::string((const char*)password, password_length) << '\n';
        return 0;
    } catch (const std::exception& error) {
        if (device_found) {
            cudaFree(device_found);
        }
        if (device_result) {
            cudaFree(device_result);
        }
        std::cerr << error.what() << '\n';
        return 2;
    }
}
