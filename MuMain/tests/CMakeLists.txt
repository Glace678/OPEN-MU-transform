# 职责：注册客户端原生测试；隔离每一类验收依赖。
# Test tree. New test modules go in their own subdirectory and call
# add_subdirectory() below. Keep the entry point here minimal — module
# CMakeLists.txt files own their own sources, link, and call mu_add_test().

include(third_party/doctest/doctest.cmake)

add_test(
    NAME client_library_platform_config
    COMMAND "${CMAKE_COMMAND}" -P
        "${CMAKE_SOURCE_DIR}/cmake/tests/ClientLibraryPlatformTests.cmake")
add_test(
    NAME client_library_universal_macos_rejected
    COMMAND "${CMAKE_COMMAND}" -P
        "${CMAKE_SOURCE_DIR}/cmake/tests/UniversalMacOSClientLibraryTest.cmake")
set_tests_properties(
    client_library_universal_macos_rejected
    PROPERTIES WILL_FAIL TRUE)
add_test(
    NAME windows_startup_borderless_fullscreen
    COMMAND "${CMAKE_COMMAND}" -P
        "${CMAKE_SOURCE_DIR}/cmake/tests/WindowsStartupFullscreenTests.cmake")
add_test(
    NAME client_host_shutdown_order
    COMMAND "${CMAKE_COMMAND}" -P
        "${CMAKE_SOURCE_DIR}/cmake/tests/ClientHostShutdownOrderTests.cmake")
add_test(
    NAME windows_startup_cleanup_guard
    COMMAND "${CMAKE_COMMAND}" -P
        "${CMAKE_SOURCE_DIR}/cmake/tests/WindowsStartupCleanupTests.cmake")

# When cross-compiling Windows binaries on a non-Windows host (CI's Linux
# runner, WSL/MinGW), wine has to launch the .exe. Setting this once makes
# both add_test and doctest_discover_tests pick it up via the
# CROSSCOMPILING_EMULATOR target property.
if(WIN32 AND NOT CMAKE_HOST_WIN32 AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
    find_program(WINE_EXECUTABLE wine)
    if(NOT WINE_EXECUTABLE)
        message(FATAL_ERROR
            "BUILD_TESTING=ON on a non-Windows host requires wine to run "
            "the cross-compiled test binaries. Install it (Ubuntu/Debian: "
            "sudo apt-get install wine wine32) or configure with "
            "-DBUILD_TESTING=OFF.")
    endif()
    set(CMAKE_CROSSCOMPILING_EMULATOR ${WINE_EXECUTABLE} CACHE STRING "" FORCE)
endif()

add_library(mu_test_main STATIC main.cpp)
target_include_directories(mu_test_main PUBLIC third_party/doctest)
target_compile_features(mu_test_main PUBLIC cxx_std_20)
# Test sources contain non-ASCII wide string literals. MSVC defaults to the
# system codepage when reading sources, which mangles UTF-8 characters into
# wrong codepoints and breaks every non-Latin language test. /utf-8 forces
# both the source charset and the narrow execution charset to UTF-8; the wide
# execution charset stays UTF-16 (Windows wchar_t).
if(MSVC)
    # CMake 4 no longer supplies /EHsc for this generator. doctest requires
    # C++ exception support for its normal assertion and test-runner paths.
    target_compile_options(mu_test_main PUBLIC /utf-8 /EHsc)
    # Keep Windows SDK min/max macros out of shared C++20 test headers.
    target_compile_definitions(mu_test_main PUBLIC NOMINMAX)
endif()

# Helper for module CMakeLists. Usage:
#   mu_add_test(NAME <test_name> SOURCES a.cpp b.cpp LINK_LIBS lib1 lib2)
# Registers each TEST_CASE inside the binary as its own CTest entry, so
# failures point at the specific case in CI logs.
function(mu_add_test)
    cmake_parse_arguments(MAT "" "NAME" "SOURCES;LINK_LIBS;PROPERTIES" ${ARGN})
    add_executable(${MAT_NAME} ${MAT_SOURCES})
    target_link_libraries(${MAT_NAME} PRIVATE mu_test_main ${MAT_LINK_LIBS})
    target_include_directories(${MAT_NAME} PRIVATE
        ${CMAKE_SOURCE_DIR}/src/source
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest
    )
    if(MSVC)
        target_compile_options(${MAT_NAME} PRIVATE /utf-8)
    endif()
    if(MAT_PROPERTIES)
        doctest_discover_tests(${MAT_NAME} PROPERTIES ${MAT_PROPERTIES})
    else()
        doctest_discover_tests(${MAT_NAME})
    endif()
endfunction()

# Architectural dependency guard: only the two reviewed compatibility shims may depend upward.
# Resolve the host interpreter explicitly. When cross-compiling for Windows the
# imported Python3::Interpreter target can point at a target-platform executable,
# which CTest then runs through the cross emulator.
find_program(HOST_PYTHON_EXECUTABLE NAMES python3 python NO_CMAKE_FIND_ROOT_PATH)
if(HOST_PYTHON_EXECUTABLE)
  add_test(NAME arch_core_includes
           COMMAND "${HOST_PYTHON_EXECUTABLE}"
                   "${CMAKE_CURRENT_SOURCE_DIR}/arch/check_includes.py")
  add_test(NAME arch_core_baseline_lock
           COMMAND "${HOST_PYTHON_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/arch/test_core_includes.py")
  if(CMAKE_GENERATOR MATCHES "^Ninja" AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME mingw_runtime_stage_graph
        COMMAND "${HOST_PYTHON_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/arch/test_runtime_staging.py"
                "${CMAKE_COMMAND}" "${CMAKE_CURRENT_SOURCE_DIR}/arch/StageTestRuntime.cmake" "${CMAKE_GENERATOR}")
  endif()
  add_test(NAME gamepad_combat_skill_coverage
           COMMAND "${HOST_PYTHON_EXECUTABLE}"
                   "${CMAKE_CURRENT_SOURCE_DIR}/../tools/check_combat_haptics.py")
endif()

# src/ owns its client/tool runtime copies. Tests stage their own outputs using
# a single producer per destination, including standalone (non-doctest) binaries.
if(MINGW)
    set(MINGW_MAIN_WINPTHREAD_DLL "") # do not enable the old per-HD-test POST_BUILD copies
    if(NOT DEFINED MINGW_WINPTHREAD_DLL)
        execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-file-name=libwinpthread-1.dll
            OUTPUT_VARIABLE MINGW_WINPTHREAD_DLL OUTPUT_STRIP_TRAILING_WHITESPACE)
    endif()
endif()

add_subdirectory(text)
add_subdirectory(camera)

add_subdirectory(effects)
add_subdirectory(terrain)

add_subdirectory(editor)
add_subdirectory(audio)
add_subdirectory(core)
add_subdirectory(network)
add_subdirectory(ui)
add_subdirectory(gamelogic)
add_subdirectory(render)
add_subdirectory(boids_step)
add_subdirectory(cloth_step)
add_subdirectory(ground_item)

if(MINGW AND EXISTS "${MINGW_WINPTHREAD_DLL}")
    include(arch/StageTestRuntime.cmake)
    get_property(test_dirs DIRECTORY PROPERTY SUBDIRECTORIES)
    foreach(test_dir IN LISTS test_dirs)
        get_property(targets DIRECTORY "${test_dir}" PROPERTY BUILDSYSTEM_TARGETS)
        foreach(target IN LISTS targets)
            get_target_property(type ${target} TYPE)
            if(type STREQUAL "EXECUTABLE")
                mu_stage_test_runtime(${target} "${MINGW_WINPTHREAD_DLL}")
            endif()
        endforeach()
    endforeach()
endif()
