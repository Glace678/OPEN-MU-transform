# Responsibility: register standalone C++20 camera unit tests.
# Entry point: mu_add_test targets for pure camera math helpers.
# Collaborators: MuMain/tests/CMakeLists.txt and doctest.
# Invariant: tests here require no OpenGL, SDL, or Win32 dependencies.
mu_add_test(
    NAME camera_aspect_and_frustum_cache_tests
    SOURCES CameraAspectAndFrustumCacheTests.cpp
)

mu_add_test(
    NAME test_custom_camera_distance
    SOURCES test_custom_camera_distance.cpp
)

mu_add_test(
    NAME test_camera_boundaries
    SOURCES test_camera_boundaries.cpp
)

mu_add_test(
    NAME test_orbital_frustum_cache
    SOURCES
        test_orbital_frustum_cache.cpp
        "${CMAKE_SOURCE_DIR}/src/source/Camera/Frustum.cpp"
)
target_include_directories(test_orbital_frustum_cache BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/shims"
)
