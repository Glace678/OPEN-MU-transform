# Responsibility: Standalone C++20 CMake project for camera aspect and frustum cache unit tests.
# Invariant: Compiles Camera/CameraConfig.h directly with doctest and no Win32/OpenGL dependencies.
cmake_minimum_required(VERSION 3.20)
project(CameraAspectAndFrustumCacheTests LANGUAGES CXX)

include(CTest)

add_executable(camera_aspect_and_frustum_cache_tests
    CameraAspectAndFrustumCacheTests.cpp
)
target_compile_features(camera_aspect_and_frustum_cache_tests PRIVATE cxx_std_20)
target_include_directories(camera_aspect_and_frustum_cache_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src/source"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/doctest"
)

if(MSVC)
    target_compile_options(camera_aspect_and_frustum_cache_tests PRIVATE /utf-8 /EHsc /W4 /WX)
else()
    target_compile_options(camera_aspect_and_frustum_cache_tests PRIVATE -Wall -Wextra -Werror)
endif()

add_test(NAME camera_aspect_and_frustum_cache_tests COMMAND camera_aspect_and_frustum_cache_tests)
