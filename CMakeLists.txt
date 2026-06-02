cmake_minimum_required(VERSION 3.16)
project(SpikeDetector LANGUAGES CXX)

# 抑制 FetchContent 时间戳策略警告
cmake_policy(SET CMP0135 NEW)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

# libtiff — FetchContent auto-download, zero pre-install
include(FetchContent)
FetchContent_Declare(
    libtiff
    URL https://download.osgeo.org/libtiff/tiff-4.6.0.tar.gz
    URL_HASH SHA256=88b3979e6d5c7e32b50d7ec72fb15af724f6ab2cbf7e10880c360a77e4b5d99a
)
FetchContent_MakeAvailable(libtiff)

# Core algorithm library (header-only)
add_library(spike_detector_hdr INTERFACE)
target_include_directories(spike_detector_hdr INTERFACE src)
target_compile_features(spike_detector_hdr INTERFACE cxx_std_17)

# CLI frontend
add_executable(spike_detect src/spike_detect_cli.cpp)
target_link_libraries(spike_detect PRIVATE TIFF::tiff)
target_include_directories(spike_detect PRIVATE src)

# DSM generator
add_executable(dsm_generator src/dsm_generator.cpp)
target_link_libraries(dsm_generator PRIVATE TIFF::tiff)

# Unit tests
enable_testing()
add_executable(test_spike_detector test/test_spike_detector.cpp)
target_link_libraries(test_spike_detector PRIVATE TIFF::tiff)
target_include_directories(test_spike_detector PRIVATE src)
add_test(NAME spike_detector_tests COMMAND test_spike_detector)
