cmake_minimum_required(VERSION 3.20)
project(warppulse_dist_consumer CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
 add_compile_options(/W4 /permissive-)
endif()

set(WARPPULSE_DIST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../build/out/dist" CACHE PATH "Path to dist bundle")

find_path(VULKAN_INCLUDE_DIR vulkan/vulkan.h
 HINTS "C:/VulkanSDK/1.4.341.0/Include" "$ENV{VULKAN_SDK}/Include"
 REQUIRED)
find_library(VULKAN_LIBRARY NAMES vulkan-1
 HINTS "C:/VulkanSDK/1.4.341.0/Lib" "$ENV{VULKAN_SDK}/Lib"
 REQUIRED)

add_executable(dist_consumer main.cpp)
target_include_directories(dist_consumer PRIVATE
 "${WARPPULSE_DIST_DIR}/include"
 "${VULKAN_INCLUDE_DIR}")
target_compile_definitions(dist_consumer PRIVATE
 WARPPULSE_DEFAULT_DIST_DIR="${WARPPULSE_DIST_DIR}")
target_link_libraries(dist_consumer PRIVATE d3d11 d3d12 dxgi "${VULKAN_LIBRARY}")
