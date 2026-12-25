set(AUDIO_TEST_SOURCES
    AudioPlayerLifecycleTests.cpp
    ${CMAKE_SOURCE_DIR}/src/source/Audio/AudioPlayer.cpp
)
if(NOT WIN32)
    list(APPEND AUDIO_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/source/Core/Platform/PathResolve.cpp
    )
endif()

mu_add_test(
    NAME audio_player_lifecycle_tests
    SOURCES ${AUDIO_TEST_SOURCES}
    LINK_LIBS
        SDL3::SDL3
        SDL3_mixer::SDL3_mixer
    PROPERTIES
        ENVIRONMENT "SDL_AUDIO_DRIVER=dummy"
)
target_include_directories(audio_player_lifecycle_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/stubs")
