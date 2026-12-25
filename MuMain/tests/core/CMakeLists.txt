include("${CMAKE_SOURCE_DIR}/cmake/GameFontPackage.cmake")
mu_add_test(
    NAME core_ui_font_tests
    SOURCES UIFontSelectionTests.cpp OutlineTextTests.cpp
            "${CMAKE_SOURCE_DIR}/src/source/Core/Text/TextLineWrap.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/UI/Items/TooltipRows.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Text/GamePixelFont.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Text/OutlineText.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/OutlinePackage.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/GameTextDC.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/GdiText.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/BundledFonts.cpp"
            ${MU_FONT_EMBED}
)
target_include_directories(core_ui_font_tests PRIVATE "${MU_FONT_GEN}" "${CMAKE_SOURCE_DIR}/src/ThirdParty/stb")
if(WIN32)
    # This isolated test includes windows.h without the main client precompiled header.
    target_compile_definitions(core_ui_font_tests PRIVATE NOMINMAX)
    target_link_libraries(core_ui_font_tests PRIVATE gdi32)
endif()
mu_add_test(
    NAME core_ui_outline_fallback_tests
    SOURCES OutlineFallbackTests.cpp
            "${CMAKE_SOURCE_DIR}/src/source/Core/Text/GamePixelFont.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Text/OutlineText.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/BundledFonts.cpp"
            ${MU_FONT_EMBED}
)
target_include_directories(core_ui_outline_fallback_tests PRIVATE "${MU_FONT_GEN}" "${CMAKE_SOURCE_DIR}/src/ThirdParty/stb")
mu_add_test(
    NAME core_glyph_atlas_tests
    SOURCES GlyphAtlasTests.cpp
            "${CMAKE_SOURCE_DIR}/src/source/Render/Textures/GlyphAtlas.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Text/GamePixelFont.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Text/OutlineText.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/OutlinePackage.cpp"
            "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/BundledFonts.cpp"
            ${MU_FONT_EMBED}
)
target_compile_definitions(core_glyph_atlas_tests PRIVATE MU_GLYPH_ATLAS_HEADLESS=1)
target_include_directories(core_glyph_atlas_tests PRIVATE "${MU_FONT_GEN}" "${CMAKE_SOURCE_DIR}/src/ThirdParty/stb")
if(HOST_PYTHON_EXECUTABLE)
    add_test(NAME core_all_locales_pixel_font_coverage
             COMMAND "${HOST_PYTHON_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/fonts/check_coverage.py")
endif()

mu_add_test(
    NAME core_input_timing_tests
    SOURCES
        FrameClockTests.cpp
        FocusNavigatorTests.cpp
        GamepadMapperTests.cpp
        HapticsTests.cpp
        KeyboardStateTests.cpp
        LocalAutoLoginTests.cpp
        MobileGestureMapperTests.cpp
        SdlGamepadBackendTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Time/FrameClock.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/FocusNavigator.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/GamepadMapper.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/GamepadBindings.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/GamepadService.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/KeyState.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/MobileGestureMapper.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/SdlGamepadBackend.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Haptics/Haptics.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/Login/LocalAutoLogin.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/Login/LocalLoginCredentials.cpp
    LINK_LIBS
        SDL3::SDL3
)

if(WIN32)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(RIME_TEST_ARCH "x64")
    else()
        set(RIME_TEST_ARCH "x86")
    endif()
    set(RIME_TEST_DLL
        "${CMAKE_SOURCE_DIR}/src/third_party/librime/runtime/${RIME_TEST_ARCH}/rime.dll")
else()
    set(RIME_TEST_DLL "${MU_RIME_RUNTIME_LIBRARY}")
endif()

if(EXISTS "${RIME_TEST_DLL}")
    add_executable(rime_runtime_smoke RimeRuntimeSmoke.cpp)
    target_compile_features(rime_runtime_smoke PRIVATE cxx_std_20)
    target_include_directories(rime_runtime_smoke PRIVATE
        "${CMAKE_SOURCE_DIR}/src/source"
        "${CMAKE_SOURCE_DIR}/src/third_party/librime/include")
    target_link_libraries(rime_runtime_smoke PRIVATE ${CMAKE_DL_LIBS})
    if(MSVC)
        target_compile_options(rime_runtime_smoke PRIVATE /utf-8 /EHsc)
    endif()
    add_test(
        NAME rime_runtime_smoke
        COMMAND rime_runtime_smoke
            "${RIME_TEST_DLL}"
            "${CMAKE_SOURCE_DIR}/src/third_party/librime/share"
            "${CMAKE_CURRENT_BINARY_DIR}/rime-smoke-user")
endif()
mu_add_test(
    NAME core_account_portal_tests
    SOURCES AccountPortalTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/Login/AccountPortal.cpp
)

mu_add_test(
    NAME core_merchant_price_tests
    SOURCES MerchantPriceQuoteTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/Server/MerchantPriceQuoteCache.cpp
)

# Deterministic player sequences, hardware deadlines and motor proxy.
# This runs the real scheduler/feedback, even on runners without SDL devices.
add_executable(gamepad_playtest
    GamepadPlaytest.cpp
    ${CMAKE_SOURCE_DIR}/src/source/Core/Haptics/Haptics.cpp)
target_compile_features(gamepad_playtest PRIVATE cxx_std_20)
target_include_directories(gamepad_playtest PRIVATE ${CMAKE_SOURCE_DIR}/src/source)
add_test(NAME gamepad_playtest COMMAND gamepad_playtest --verify)
mu_add_test(
    NAME core_travel_quote_tests
    SOURCES TravelQuoteTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/Server/TravelQuoteCache.cpp
)

mu_add_test(
    NAME core_input_host_tests
    SOURCES CoreInputHostTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/ImeInput.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Input/Input.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinUser.cpp
    LINK_LIBS SDL3::SDL3)
if(NOT WIN32)
    # Use the game's existing headless focus switch; keep real mouse transitions/time and SDL cursor reads.
    target_compile_definitions(core_input_host_tests PRIVATE MU_ENABLE_VIRTUAL_GAMEPAD_TESTS=1)
endif()
if(WIN32)
    target_compile_definitions(core_input_host_tests PRIVATE UNICODE _UNICODE NOMINMAX)
    target_link_libraries(core_input_host_tests PRIVATE imm32 user32)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_executable(core_client_host_wiring CoreClientHostWiring.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(core_client_host_wiring PRIVATE MuClient::MuClient)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/host-test")
    add_test(NAME core_client_host_wiring COMMAND core_client_host_wiring)
    set_tests_properties(core_client_host_wiring PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/host-test"
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;LIBGL_ALWAYS_SOFTWARE=1")
endif()

find_package(Threads REQUIRED)

if(NOT WIN32)
    mu_add_test(
        NAME core_portable_ini_tests
        SOURCES PortableIniTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinIni.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
    )
    mu_add_test(
        NAME core_winfile_shim_tests
        SOURCES WinFileShimTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
        LINK_LIBS Threads::Threads
    )
    mu_add_test(
        NAME core_winmm_tests
        SOURCES WinMMTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinMM.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
    )
    mu_add_test(
        NAME core_secure_crt_tests
        SOURCES SecureCrtTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
    )
    mu_add_test(
        NAME core_win_file_find_tests
        SOURCES WinFileFindTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
    )
    mu_add_test(
        NAME core_winapi_shims_tests
        SOURCES WinApiShimsTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
    )
    mu_add_test(
        NAME core_win_user_messagebox_tests
        SOURCES WinUserMessageBoxTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinUser.cpp
        LINK_LIBS SDL3::SDL3
    )
    mu_add_test(
        NAME core_gdi_text_shim_tests
        SOURCES GdiTextShimTests.cpp
                "${CMAKE_SOURCE_DIR}/src/source/Core/Text/GamePixelFont.cpp"
                "${CMAKE_SOURCE_DIR}/src/source/Core/Text/OutlineText.cpp"
                "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/OutlinePackage.cpp"
                "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/GameTextDC.cpp"
                "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/GdiText.cpp"
                "${CMAKE_SOURCE_DIR}/src/source/Core/Platform/BundledFonts.cpp"
                ${MU_FONT_EMBED}
    )
    target_include_directories(core_gdi_text_shim_tests PRIVATE
        "${MU_FONT_GEN}" "${CMAKE_SOURCE_DIR}/src/ThirdParty/stb")
endif()

set(CORE_GAME_CONFIG_SOURCES
    GameConfigTests.cpp
    ${CMAKE_SOURCE_DIR}/src/source/Data/GameConfig/GameConfig.cpp
    ${CMAKE_SOURCE_DIR}/src/source/Core/Input/GamepadBindings.cpp
)
if(NOT WIN32)
    list(APPEND CORE_GAME_CONFIG_SOURCES
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinIni.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
    )
endif()
mu_add_test(
    NAME core_game_config_tests
    SOURCES ${CORE_GAME_CONFIG_SOURCES}
    LINK_LIBS SDL3::SDL3
)
target_include_directories(core_game_config_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/gameconfig_stubs")
target_compile_definitions(core_game_config_tests PRIVATE
    MU_GAMECONFIG_TEMPLATE_PATH="${CMAKE_SOURCE_DIR}/src/config/config.ini.template")
if(WIN32)
    target_link_libraries(core_game_config_tests PRIVATE crypt32)
endif()

mu_add_test(
    NAME core_startup_lifecycle_tests
    SOURCES StartupLifecycleTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/CpuUsageRecorder.cpp
    LINK_LIBS Threads::Threads
)

find_package(ZLIB QUIET)
if(ZLIB_FOUND)
    mu_add_test(
        NAME core_zip_data_bootstrap_tests
        SOURCES ZipDataBootstrapTests.cpp
                ${CMAKE_SOURCE_DIR}/src/source/App/Platform/iOS/ZipDataBootstrap.cpp
        LINK_LIBS ZLIB::ZLIB
    )
endif()

set(WAVEIO_TEST_SOURCES
    WaveIOTests.cpp
    ${CMAKE_SOURCE_DIR}/src/source/Audio/DSWaveIO.cpp
)
if(NOT WIN32)
    list(APPEND WAVEIO_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinMM.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
    )
endif()
mu_add_test(
    NAME core_waveio_tests
    SOURCES ${WAVEIO_TEST_SOURCES}
)
target_include_directories(core_waveio_tests BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/waveio_stubs")
if(WIN32)
    target_compile_definitions(core_waveio_tests PRIVATE UNICODE _UNICODE NOMINMAX)
    target_link_libraries(core_waveio_tests PRIVATE winmm)
endif()

mu_add_test(
    NAME core_frame_pacer_tests
    SOURCES FramePacerTests.cpp
            ${CMAKE_SOURCE_DIR}/src/source/Core/Time/FramePacer.cpp
    LINK_LIBS Threads::Threads
)

mu_add_test(
    NAME core_math_tests
    SOURCES
        test_math_lib.cpp
        FaceNormalizeTests.cpp
        MathTransformTests.cpp
        "${CMAKE_SOURCE_DIR}/src/source/Core/Math/ZzzMathLib.cpp"
)
