mu_add_test(
    NAME test_particle_draw_order
    SOURCES
        test_particle_draw_order.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Render/Effects/ParticleDrawOrder.cpp
)


add_executable(test_effects_lease_algorithms test_effects_owner_lease_lifetime.cpp)
target_include_directories(test_effects_lease_algorithms PRIVATE "${CMAKE_SOURCE_DIR}/src/source")
target_compile_features(test_effects_lease_algorithms PRIVATE cxx_std_20)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_effects_lease_algorithms PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_effects_lease_algorithms PRIVATE -fsanitize=address,undefined)
endif()
add_test(NAME test_effects_lease_algorithms COMMAND test_effects_lease_algorithms)

add_executable(test_object_info_lifecycle
    test_object_info_lifecycle.cpp
    "${CMAKE_SOURCE_DIR}/src/source/Engine/Object/w_ObjectInfo.cpp")
target_include_directories(test_object_info_lifecycle BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/object_info_stub")
target_include_directories(test_object_info_lifecycle PRIVATE "${CMAKE_SOURCE_DIR}/src/source")
target_compile_features(test_object_info_lifecycle PRIVATE cxx_std_20)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_object_info_lifecycle PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_object_info_lifecycle PRIVATE -fsanitize=address,undefined)
endif()
add_test(NAME test_object_info_lifecycle COMMAND test_object_info_lifecycle)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_executable(test_ground_effect_simulation GroundEffectSimulationTests.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(test_ground_effect_simulation PRIVATE MuClient::MuClient)
    target_link_options(test_ground_effect_simulation PRIVATE
        "LINKER:--wrap=_Z16EnableAlphaBlendv"
        "LINKER:--wrap=_Z24RenderTerrainAlphaBitmapiffffPffff"
        "LINKER:--wrap=_ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv")
    add_test(NAME test_ground_effect_simulation COMMAND test_ground_effect_simulation)

    add_executable(test_effects_render_purity
        EffectRenderContract.cpp EffectTimeline.cpp EffectSyntheticModel.cpp EffectHeadlessFrame.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(test_effects_render_purity PRIVATE MuClient::MuClient)
    target_link_options(test_effects_render_purity PRIVATE
        "LINKER:--wrap=_Z10PlayBuffer6ESoundP6OBJECTi"
        "LINKER:--wrap=_ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME test_effects_refresh_lockstep
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/compare_effect_timelines.py"
                "$<TARGET_FILE:test_effects_render_purity>")
    add_test(NAME test_effects_render_purity COMMAND test_effects_render_purity purity)
    add_test(NAME test_effects_offscreen_frame COMMAND test_effects_render_purity pixels)
    set_tests_properties(test_effects_render_purity test_effects_offscreen_frame PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;EGL_PLATFORM=surfaceless"
        RUN_SERIAL TRUE)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_executable(test_effects_owner_lease_lifetime EffectLifetimeNative.cpp
        "${CMAKE_SOURCE_DIR}/src/source/Render/Effects/OwnerLease.cpp"
        "${CMAKE_SOURCE_DIR}/src/source/Render/Effects/HandAttachment.cpp"
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(test_effects_owner_lease_lifetime PRIVATE MuClient)
    target_compile_options(test_effects_owner_lease_lifetime PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_effects_owner_lease_lifetime PRIVATE -fsanitize=address,undefined
        "LINKER:--wrap=_ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv")
    add_test(NAME test_effects_owner_lease_lifetime COMMAND test_effects_owner_lease_lifetime)
    set_tests_properties(test_effects_owner_lease_lifetime test_effects_render_purity test_effects_offscreen_frame
        test_effects_refresh_lockstep test_ground_effect_simulation PROPERTIES ENVIRONMENT_MODIFICATION
        "LD_LIBRARY_PATH=path_list_prepend:${CMAKE_BINARY_DIR}/src/$<CONFIG>")
endif()

# A clean ASan executable distinguishes an unavailable LSan tracer from a real leak.
# Preserve ASan/UBSan on these tests and leave normal leak reporting on capable hosts.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    try_run(mu_lsan_exit mu_lsan_built
        SOURCE_FROM_CONTENT "lsan_probe.cpp" "int main() { return 0; }"
        COMPILE_DEFINITIONS -fsanitize=address LINK_OPTIONS -fsanitize=address NO_CACHE
        RUN_OUTPUT_VARIABLE mu_lsan_output)
    if(mu_lsan_built AND NOT "${mu_lsan_exit}" STREQUAL "0"
       AND mu_lsan_output MATCHES "LeakSanitizer has encountered a fatal error"
       AND mu_lsan_output MATCHES "LeakSanitizer does not work under ptrace")
        message(STATUS "Effects tests: LSan tracer unavailable; address and UB instrumentation remain enabled")
        set_property(TEST test_effects_lease_algorithms test_object_info_lifecycle test_effects_owner_lease_lifetime
            APPEND PROPERTY ENVIRONMENT_MODIFICATION "ASAN_OPTIONS=string_append::detect_leaks=0")
    endif()
endif()
