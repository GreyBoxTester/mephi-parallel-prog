cmake_minimum_required(VERSION 3.20)
project(search-common LANGUAGES CXX)

add_library(search-common src/ProgramOptionParser.cpp src/SearchConfig.cpp)
add_library(search::common ALIAS search-common)
target_include_directories(search-common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(search-common PUBLIC cxx_std_23)
