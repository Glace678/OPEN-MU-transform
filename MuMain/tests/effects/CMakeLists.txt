mu_add_test(
    NAME test_particle_draw_order
    SOURCES
        test_particle_draw_order.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Render/Effects/ParticleDrawOrder.cpp
)


add_executable(test_effects_lease_algorithms test_effects_owner_lease_lifetime.cpp)
target_include_directories(test_effects_lease_algorithms PRIVATE "${CMAKE_SOURCE_DIR}/src/source")
target_compile_features(test_effects_lease_algorithms PRIVATE cxx_std_20)
add_test(NAME test_effects_lease_algorithms COMMAND test_effects_lease_algorithms)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_effects_lease_algorithms PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_effects_lease_algorithms PRIVATE -fsanitize=address,undefined)
    set_tests_properties(test_effects_lease_algorithms PROPERTIES
        ENVIRONMENT_MODIFICATION "ASAN_OPTIONS=set:detect_leaks=0")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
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
        test_effects_refresh_lockstep PROPERTIES ENVIRONMENT_MODIFICATION
        "LD_LIBRARY_PATH=path_list_prepend:${CMAKE_BINARY_DIR}/src/$<CONFIG>;ASAN_OPTIONS=set:detect_leaks=0")
endif()
