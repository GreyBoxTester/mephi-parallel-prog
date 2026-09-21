cmake_minimum_required(VERSION 3.20)
project(cuda-crc64-bruteforce LANGUAGES CXX)

if(NOT TARGET crc64::crc64)
    add_subdirectory(../crc64 ${CMAKE_CURRENT_BINARY_DIR}/crc64)
endif()

if(BUILD_CUDA)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        string(APPEND CMAKE_CUDA_FLAGS " -U_GNU_SOURCE -D_XOPEN_SOURCE=700")
    endif()
    enable_language(CUDA)
    if(NOT TARGET bruteforce::common)
        add_subdirectory(../common ${CMAKE_CURRENT_BINARY_DIR}/common)
    endif()
    add_executable(cuda-crc64-bruteforce main.cu)
    target_link_libraries(cuda-crc64-bruteforce PRIVATE bruteforce::common)
    set_target_properties(cuda-crc64-bruteforce PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        CUDA_STANDARD 20
        CUDA_STANDARD_REQUIRED ON
        CUDA_EXTENSIONS OFF
    )
endif()
