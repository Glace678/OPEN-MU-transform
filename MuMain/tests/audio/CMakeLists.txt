find_package(Threads REQUIRED)

mu_add_test(
    NAME audio_sdl_sfx_tests
    SOURCES
        SdlSfxPlayerTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Audio/SdlSfxPlayer.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/WinNls.cpp
    LINK_LIBS
        SDL3::SDL3
        SDL3_mixer::SDL3_mixer
        Threads::Threads
)

target_include_directories(audio_sdl_sfx_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
)
