cmake_minimum_required(VERSION 3.20)
project(warppulse_sdk_minimal C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(sdk_minimal main.c)
target_include_directories(sdk_minimal PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../warppulse/include")
