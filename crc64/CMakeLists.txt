cmake_minimum_required(VERSION 3.20)
project(crc64 LANGUAGES NONE)

option(BUILD_CUDA "Build the CUDA brute-force program" OFF)

add_library(crc64 INTERFACE)
add_library(crc64::crc64 ALIAS crc64)

target_include_directories(crc64 INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(crc64 INTERFACE cxx_std_23)
