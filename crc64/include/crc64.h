#pragma once

#include <cstddef>
#include <cstdint>

#if defined(__CUDACC__)
#define CRC64_HOST_DEVICE __host__ __device__
#else
#define CRC64_HOST_DEVICE
#endif

namespace crc64 {

// CRC-64/ECMA-182: polynomial 0x42F0E1EBA9EA3693, init 0, xorout 0.
class Crc64 {
public:
    uint64_t table[256];

    CRC64_HOST_DEVICE static constexpr Crc64 make() noexcept;

    CRC64_HOST_DEVICE uint64_t compute(const uint8_t* data, size_t size) const noexcept {
        uint64_t crc = 0;
        for (size_t i = 0; i < size; i++) {
            crc = (crc << 8) ^ table[(uint8_t)((crc >> 56) ^ data[i])];
        }
        return crc;
    }
};

CRC64_HOST_DEVICE constexpr Crc64 Crc64::make() noexcept {
    Crc64 result{};
    for (size_t i = 0; i < 256; i++) {
        uint64_t crc = (uint64_t)i << 56;
        for (size_t j = 0; j < 8; j++) {
            crc = (crc & 0x8000000000000000ULL)
                ? (crc << 1) ^ 0x42F0E1EBA9EA3693ULL
                : crc << 1;
        }
        result.table[i] = crc;
    }
    return result;
}

} // namespace crc64

#undef CRC64_HOST_DEVICE
