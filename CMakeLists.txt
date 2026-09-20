cmake_minimum_required(VERSION 3.20)
project(mephi-parallel-prog LANGUAGES NONE)

add_subdirectory(crc64)
add_subdirectory(common)
add_subdirectory(brute)
add_subdirectory(omp)
add_subdirectory(win-thread)
add_subdirectory(cuda)
