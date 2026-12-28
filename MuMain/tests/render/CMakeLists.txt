mu_add_test(
    NAME uniform_ring_recovery_tests
    SOURCES UniformRingRecoveryTests.cpp
)

mu_add_test(
    NAME afterimage_and_label_cache_tests
    SOURCES AfterImageAndLabelCacheTests.cpp
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    # Real loader/asset lifetime and Sprite, without the complete engine archive.
    # The fixture records only GPU endpoints and reuses the embedded font package.
    find_package(OpenGL REQUIRED)
    enable_language(ASM)
    set(sprite_src "${CMAKE_SOURCE_DIR}/src/source")
    add_executable(sprite_texture_lifecycle_tests SpriteTextureLifecycleTests.cpp
        "${sprite_src}/Render/Sprites/Sprite.cpp"
        "${sprite_src}/Render/Sprites/GlobalBitmap.cpp"
        "${sprite_src}/Render/HD/HDClientAsset.cpp"
        "${sprite_src}/Render/Core/RenderConfig.cpp"
        "${sprite_src}/Core/Input/Input.cpp"
        "${sprite_src}/Core/Platform/BundledFonts.cpp"
        "${sprite_src}/Core/Platform/PathResolve.cpp"
        "${sprite_src}/Core/Platform/WinNls.cpp"
        "${sprite_src}/Core/Text/GamePixelFont.cpp"
        "${sprite_src}/Core/Time/Timer.cpp"
        "${sprite_src}/Core/Utilities/Log/ErrorReport.cpp"
        "${CMAKE_BINARY_DIR}/src/game-font-package/mu-pixel-font.S"
    )
    target_include_directories(sprite_texture_lifecycle_tests PRIVATE "$<TARGET_PROPERTY:MuClient,INCLUDE_DIRECTORIES>")
    target_compile_definitions(sprite_texture_lifecycle_tests PRIVATE "$<TARGET_PROPERTY:MuClient,COMPILE_DEFINITIONS>")
    target_compile_options(sprite_texture_lifecycle_tests PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(sprite_texture_lifecycle_tests PRIVATE "LINKER:--gc-sections")
    target_link_libraries(sprite_texture_lifecycle_tests PRIVATE mu_test_main MuHDCore OpenGL::GL)

    # Separate processes make the late-static-destruction case independent of other fixtures.
    foreach(case IN ITEMS unload_reload forced_retirement replace_occupied_slot bulk_release static_shutdown)
        add_test(NAME sprite_texture_${case}
            COMMAND sprite_texture_lifecycle_tests "--test-case=sprite_texture_${case}")
    endforeach()

    add_executable(graphics_diagnostics_tests GraphicsDiagnosticsTests.cpp
        "${sprite_src}/Render/RHI/GraphicsDiagnostics.cpp"
        "${sprite_src}/Core/Platform/PathResolve.cpp"
        "${sprite_src}/Core/Platform/WinNls.cpp"
        "${sprite_src}/Core/Time/Timer.cpp"
        "${sprite_src}/Core/Utilities/Log/ErrorReport.cpp"
    )
    target_include_directories(graphics_diagnostics_tests PRIVATE "$<TARGET_PROPERTY:MuClient,INCLUDE_DIRECTORIES>")
    target_compile_definitions(graphics_diagnostics_tests PRIVATE "$<TARGET_PROPERTY:MuClient,COMPILE_DEFINITIONS>")
    target_compile_options(graphics_diagnostics_tests PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(graphics_diagnostics_tests PRIVATE "LINKER:--gc-sections")
    target_link_libraries(graphics_diagnostics_tests PRIVATE mu_test_main OpenGL::GL)
    doctest_discover_tests(graphics_diagnostics_tests)
endif()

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

find_package(Threads REQUIRED)
add_executable(bmd_pose_contract BMDPoseContract.cpp)
target_include_directories(bmd_pose_contract PRIVATE "${CMAKE_SOURCE_DIR}/src/source")
target_link_libraries(bmd_pose_contract PRIVATE Threads::Threads)
if(MINGW)
    target_link_options(bmd_pose_contract PRIVATE -static)
endif()
add_test(NAME bmd_pose_contract COMMAND bmd_pose_contract)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    # Winmain.cpp owns game globals; it defines WinMain, not the Linux process entry point.
    foreach(probe IN ITEMS BMDInstanceContract BMDFrameProbe BMDSharedPoseUploadContract)
        add_executable(${probe} ${probe}.cpp "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
        target_link_libraries(${probe} PRIVATE MuClient::MuClient)
    endforeach()
    add_test(NAME bmd_instance_readback COMMAND BMDInstanceContract)
    set_tests_properties(bmd_instance_readback PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>")
    add_test(NAME bmd_shared_pose_upload_contract COMMAND BMDSharedPoseUploadContract)
    set_tests_properties(bmd_shared_pose_upload_contract PROPERTIES
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>"
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1"
        TIMEOUT 90)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME bmd_shader_transform_feedback COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/bmd_shader_transform_feedback.py")
    set_tests_properties(bmd_shader_transform_feedback PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME bmd_native_framebuffer_contract COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/bmd_frame_contract.py" "$<TARGET_FILE:BMDFrameProbe>")
    set_tests_properties(bmd_native_framebuffer_contract PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1" TIMEOUT 90)
endif()
add_executable(bmd_indexed_geometry_contract BMDIndexedGeometryContract.cpp)
target_include_directories(bmd_indexed_geometry_contract PRIVATE "${CMAKE_SOURCE_DIR}/src/source")
if(MINGW)
    target_link_options(bmd_indexed_geometry_contract PRIVATE -static)
endif()
add_test(NAME bmd_indexed_geometry_contract COMMAND bmd_indexed_geometry_contract)

# Manual artist acceptance: no external game Data is needed to build it.
option(MU_BUILD_HD_OVERHAUL_FRAME "Build the Linux MuMain HD art framebuffer capture tool" ${MU_HD_VERIFY_AB})
if(MU_BUILD_HD_OVERHAUL_FRAME)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_CROSSCOMPILING)
        message(FATAL_ERROR "HD overhaul framebuffer capture requires native Linux and SDL offscreen")
    endif()
    add_executable(mu_hd_overhaul_frame HDOverhaulNativeFrame.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(mu_hd_overhaul_frame PRIVATE MuClient::MuClient)
    set_target_properties(mu_hd_overhaul_frame PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_hd_frame_python "${Python3_EXECUTABLE}")
    if(MU_HD_VERIFY_PYTHON)
        set(_hd_frame_python "${MU_HD_VERIFY_PYTHON}")
    endif()
    add_test(NAME hd_overhaul_native_texture_contract
        COMMAND "${_hd_frame_python}"
                "${CMAKE_SOURCE_DIR}/../tools/hd-remaster/overhaul_native_frames.py"
                --probe "$<TARGET_FILE:mu_hd_overhaul_frame>" --fixture)
    set_tests_properties(hd_overhaul_native_texture_contract PROPERTIES
        TIMEOUT 120 ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;PYTHONDONTWRITEBYTECODE=1")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_executable(character_frame_roster_contract CharacterFrameRosterContract.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(character_frame_roster_contract PRIVATE MuClient::MuClient)
    add_test(NAME character_frame_roster_contract COMMAND character_frame_roster_contract)
    add_executable(ir_indexed_batch_contract IRIndexedBatchContract.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(ir_indexed_batch_contract PRIVATE MuClient::MuClient)
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/IRStreamMeter.symbols" ir_meter_symbols)
    foreach(ir_symbol IN LISTS ir_meter_symbols)
        target_link_options(ir_indexed_batch_contract PRIVATE "LINKER:--wrap=${ir_symbol}")
    endforeach()
    add_test(NAME ir_indexed_batch_contract COMMAND ir_indexed_batch_contract)
    foreach(roster_probe IN ITEMS character_frame_roster_contract ir_indexed_batch_contract)
        set_target_properties(${roster_probe} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/src")
        add_dependencies(${roster_probe} Main)
    endforeach()
    set_tests_properties(character_frame_roster_contract PROPERTIES
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>" PASS_REGULAR_EXPRESSION "ordered membership")
    set_tests_properties(ir_indexed_batch_contract PROPERTIES TIMEOUT 90
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>" PASS_REGULAR_EXPRESSION "IR_FRAME_OK"
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;MESA_GL_VERSION_OVERRIDE=3.3")

    add_executable(texture_batch_probe TextureBatchProbe.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(texture_batch_probe PRIVATE MuClient::MuClient)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME texture_batch_residency_and_order
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/TextureBatchContract.py"
                "$<TARGET_FILE:texture_batch_probe>")
    set_tests_properties(texture_batch_residency_and_order PROPERTIES TIMEOUT 90
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;PYTHONDONTWRITEBYTECODE=1")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_executable(bmd_triangle_lifetime_contract BMDTriangleLifetimeContract.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(bmd_triangle_lifetime_contract PRIVATE MuClient::MuClient)
    add_test(NAME bmd_triangle_lifetime_contract COMMAND bmd_triangle_lifetime_contract)

    add_executable(bmd_shader_failure_contract BMDShaderFailureContract.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(bmd_shader_failure_contract PRIVATE MuClient::MuClient)
    target_link_options(bmd_shader_failure_contract PRIVATE "LINKER:--wrap=SDL_GL_GetProcAddress")
    add_test(NAME bmd_shader_vertex_failure COMMAND bmd_shader_failure_contract 1)
    add_test(NAME bmd_shader_fragment_failure COMMAND bmd_shader_failure_contract 2)
    add_test(NAME bmd_shader_link_failure COMMAND bmd_shader_failure_contract 3)

    add_executable(glyph_atlas_render_contract GlyphAtlasRenderContract.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(glyph_atlas_render_contract PRIVATE MuClient::MuClient)
    set_target_properties(glyph_atlas_render_contract PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/src")
    add_dependencies(glyph_atlas_render_contract Main)
    add_test(NAME glyph_atlas_render_contract COMMAND glyph_atlas_render_contract)
    set_tests_properties(glyph_atlas_render_contract PROPERTIES TIMEOUT 90
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>" PASS_REGULAR_EXPRESSION "GLYPH_ATLAS_RENDER_OK"
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1;MESA_GL_VERSION_OVERRIDE=3.3")
endif()
