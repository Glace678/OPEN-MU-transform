mu_add_test(
    NAME uniform_ring_recovery_tests
    SOURCES UniformRingRecoveryTests.cpp
)

# Standalone transformers deliberately do not load GL or start the game.
add_executable(texture_hd_remaster_tests TextureHDRemasterTests.cpp)
add_executable(bmd_hd_remaster_tests BMDHDRemasterContract.cpp)
add_executable(mu_hd_cache_contract HDCacheContract.cpp)
foreach(hd_test IN ITEMS texture_hd_remaster_tests bmd_hd_remaster_tests mu_hd_cache_contract)
    target_link_libraries(${hd_test} PRIVATE MuHDCore)
    if(MINGW)
        target_link_options(${hd_test} PRIVATE -static-libgcc -static-libstdc++)
        if(EXISTS "${MINGW_MAIN_WINPTHREAD_DLL}")
            add_custom_command(TARGET ${hd_test} POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${MINGW_MAIN_WINPTHREAD_DLL}" "$<TARGET_FILE_DIR:${hd_test}>")
        endif()
    endif()
endforeach()
add_test(NAME texture_hd_remaster_contract COMMAND texture_hd_remaster_tests)
add_test(NAME bmd_hd_remaster_contract COMMAND bmd_hd_remaster_tests)
add_test(NAME hd_remaster_cache_contract COMMAND mu_hd_cache_contract)

if(TARGET MuHDRemaster AND NOT CMAKE_CROSSCOMPILING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME hd_remaster_native_cli
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/HdRemaster/cli_test.py"
                "$<TARGET_FILE:MuHDRemaster>")
endif()

if(TARGET mu_hd_asset_probe)
    add_executable(mu_rebuilt_native_frame RebuiltNativeFrame.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(mu_rebuilt_native_frame PRIVATE MuClient::MuClient)
    set_target_properties(mu_rebuilt_native_frame PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME hd_true_remodel_overlay
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/../tools/hd-remaster/tests/rebuilt_native_contract.py"
                "$<TARGET_FILE:mu_hd_asset_probe>")
    set_tests_properties(hd_true_remodel_overlay PROPERTIES TIMEOUT 90
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;PYTHONDONTWRITEBYTECODE=1")
    add_test(NAME hd_remaster_native_runtime
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/HdAssetProbe/contract_test.py"
                "$<TARGET_FILE:mu_hd_asset_probe>")
    set_tests_properties(hd_remaster_native_runtime PROPERTIES TIMEOUT 180
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1")
endif()

# Optical/animated A+B metrology uses the same two CMake-built executables
# plus Blender CPU. Opt in on a full workstation; the Linux OFF CI job requires it.
option(MU_HD_VERIFY_AB "Run authored HD A/B native+Blender integration in CTest" OFF)
if(MU_HD_VERIFY_AB)
    if(NOT TARGET mu_hd_asset_probe OR NOT TARGET MuHDRemaster)
        message(FATAL_ERROR "A/B acceptance requires MU_BUILD_HD_ASSET_PROBE=ON and MuHDRemaster")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(MU_HD_VERIFY_PYTHON "${Python3_EXECUTABLE}" CACHE FILEPATH "Python with NumPy/Pillow")
    find_program(MU_HD_VERIFY_BLENDER NAMES blender REQUIRED)
    add_test(NAME hd_true_remodel_blender_geometry
        COMMAND "${MU_HD_VERIFY_BLENDER}" --background --factory-startup --threads 1 --python-exit-code 1
                --python "${CMAKE_SOURCE_DIR}/../tools/hd-remaster/tests/rebuilt_sculpt_blender.py")
    set_tests_properties(hd_true_remodel_blender_geometry PROPERTIES TIMEOUT 90 ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1")
    option(MU_HD_VERIFY_FULL_HD "Render 1920x1080 A/B measurement pairs (default quick check is 960x540)" OFF)
    set(MU_HD_VERIFY_EVIDENCE_DIR "" CACHE PATH "Save A/B evidence to this new directory instead of a disposable directory")
    set(_ab_capture_args "")
    if(MU_HD_VERIFY_FULL_HD)
        list(APPEND _ab_capture_args --full-hd)
    endif()
    if(MU_HD_VERIFY_EVIDENCE_DIR)
        list(APPEND _ab_capture_args --keep "${MU_HD_VERIFY_EVIDENCE_DIR}")
    endif()
    add_test(NAME hd_native_ab_articulated_visual_contract
        COMMAND "${MU_HD_VERIFY_PYTHON}" "${CMAKE_SOURCE_DIR}/../tools/hd-remaster/tests/native_samples.py"
                --probe "$<TARGET_FILE:mu_hd_asset_probe>" --cli "$<TARGET_FILE:MuHDRemaster>"
                --blender "${MU_HD_VERIFY_BLENDER}" ${_ab_capture_args})
    set_tests_properties(hd_native_ab_articulated_visual_contract PROPERTIES
        TIMEOUT 900 ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;PYTHONDONTWRITEBYTECODE=1")
endif()
