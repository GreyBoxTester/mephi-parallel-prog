#include "bruteforce.h"

#include <cuda/atomic>
#include <cuda_runtime.h>

#include <stdexcept>

__constant__ crc64::Crc64 device_crc;
constexpr uint32_t cuda_threads_per_block = 256;

__device__ uint8_t symbol(uint32_t digit) {
    if (digit < bruteforce::digit_count) {
        return (uint8_t)('0' + digit);
    }
    if (digit < bruteforce::digit_count + bruteforce::uppercase_count) {
        return (uint8_t)('A' + digit - bruteforce::digit_count);
    }
    return (uint8_t)('a' + digit - bruteforce::digit_count - bruteforce::uppercase_count);
}

__global__ void search_kernel(uint64_t target, uint32_t* found, uint64_t* result) {
    cuda::atomic_ref<uint32_t, cuda::thread_scope_device> found_ref(*found);
    const uint64_t begin = bruteforce::search_space * blockIdx.x / gridDim.x;
    const uint64_t end = bruteforce::search_space * (blockIdx.x + 1) / gridDim.x;
    for (uint64_t i = begin + threadIdx.x; i < end; i += blockDim.x) {
        if (found_ref.load() != 0) {
            return;
        }
        uint8_t password[bruteforce::password_length];
        uint64_t value = i;
        for (int32_t j = bruteforce::password_length; j > 0; j--) {
            password[j - 1] = symbol((uint32_t)(value % bruteforce::alphabet.size()));
            value /= bruteforce::alphabet.size();
        }
        if (device_crc.compute(password, bruteforce::password_length) == target) {
            uint32_t expected = 0;
            if (found_ref.compare_exchange_strong(expected, 1)) {
                *result = i;
                found_ref.store(2);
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
        const auto config = bruteforce::parse(argc, argv);
        const auto crc = crc64::Crc64::make();
        check(cudaMemcpyToSymbol(device_crc, &crc, sizeof(crc)));
        check(cudaMalloc((void**)&device_found, sizeof(*device_found)));
        check(cudaMalloc((void**)&device_result, sizeof(*device_result)));
        check(cudaMemset(device_found, 0, sizeof(*device_found)));
        search_kernel<<<bruteforce::worker_count, cuda_threads_per_block>>>(
            config.target, device_found, device_result);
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
        bruteforce::print_result(config, result);
        return result ? 0 : 1;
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
