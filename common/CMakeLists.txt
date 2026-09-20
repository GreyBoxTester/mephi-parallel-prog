cmake_minimum_required(VERSION 3.20)
project(bruteforce-common LANGUAGES NONE)

if(NOT TARGET crc64::crc64)
    add_subdirectory(../crc64 ${CMAKE_CURRENT_BINARY_DIR}/crc64)
endif()

add_library(bruteforce-common INTERFACE)
add_library(bruteforce::common ALIAS bruteforce-common)
target_include_directories(bruteforce-common INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(bruteforce-common INTERFACE crc64::crc64)
target_compile_features(bruteforce-common INTERFACE cxx_std_23)
