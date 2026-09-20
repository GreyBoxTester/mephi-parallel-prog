cmake_minimum_required(VERSION 3.20)
project(cuda-crc64-bruteforce LANGUAGES CXX)

if(NOT TARGET crc64::crc64)
    add_subdirectory(../crc64 ${CMAKE_CURRENT_BINARY_DIR}/crc64)
endif()

if(BUILD_CUDA)
    enable_language(CUDA)
    file(GLOB CUDA_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cu")
    add_executable(cuda-crc64-bruteforce ${CUDA_SOURCES})
    target_link_libraries(cuda-crc64-bruteforce PRIVATE crc64::crc64)
    set_target_properties(cuda-crc64-bruteforce PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        CUDA_STANDARD 23
        CUDA_STANDARD_REQUIRED ON
        CUDA_EXTENSIONS OFF
    )
endif()
