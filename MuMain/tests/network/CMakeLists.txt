mu_add_test(
    NAME core_packet_inbox_tests
    SOURCES PacketInboxTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/IncomingPacketQueue.cpp
)

add_executable(packet_route_contract PacketRouteContract.cpp)
target_compile_features(packet_route_contract PRIVATE cxx_std_20)
target_include_directories(packet_route_contract PRIVATE "${CMAKE_SOURCE_DIR}/src/source")
if(MINGW)
    target_link_options(packet_route_contract PRIVATE -static)
endif()
add_test(NAME packet_route_contract COMMAND packet_route_contract)

add_executable(packet_subspan_guard_tests PacketSubspanGuardTests.cpp)
target_compile_features(packet_subspan_guard_tests PRIVATE cxx_std_20)
target_include_directories(packet_subspan_guard_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/source")
if(MINGW)
    target_link_options(packet_subspan_guard_tests PRIVATE -static)
elseif(NOT WIN32 AND NOT CMAKE_CROSSCOMPILING AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS "-fsanitize=address,undefined -fno-omit-frame-pointer")
    set(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=address,undefined")
    check_cxx_source_compiles("int main() { return 0; }" MU_HAS_ASAN_UBSAN)
    unset(CMAKE_REQUIRED_FLAGS)
    unset(CMAKE_REQUIRED_LINK_OPTIONS)
    if(MU_HAS_ASAN_UBSAN)
        target_compile_options(packet_subspan_guard_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(packet_subspan_guard_tests PRIVATE -fsanitize=address,undefined)
    endif()
endif()
add_test(NAME packet_subspan_guard_tests COMMAND packet_subspan_guard_tests)

mu_add_test(
    NAME callback_packet_queue_tests
    SOURCES QueuedPacketCallbackTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/QueuedPacketCallbacks.cpp
)

mu_add_test(NAME hit_packet_layout_tests SOURCES HitPacketViewTests.cpp)
mu_add_test(NAME reconnect_transition_tests SOURCES ReconnectTransitionTests.cpp)
mu_add_test(NAME reconnect_retry_transition_tests SOURCES ReconnectRetryTransitionTests.cpp)
if(HOST_PYTHON_EXECUTABLE)
    add_test(NAME packet_minimum_coverage
        COMMAND "${HOST_PYTHON_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/../arch/test_packet_minimum_coverage.py")
endif()

mu_add_test(
    NAME client_library_resolver_tests
    SOURCES ClientLibraryResolverTests.cpp
)

add_executable(packet_wire_adapter_tests PacketWireAdapterTests.cpp)
# This tests header-only readers, not plugin registration or the game bootstrap.
# The raw target supplies production definitions without forcing every game object into this test.
target_link_libraries(packet_wire_adapter_tests PRIVATE MuClient)
add_test(NAME packet_wire_adapter_tests COMMAND packet_wire_adapter_tests)

# Compile the real CSMapServer.cpp against headless stubs so handover lifecycle,
# auth-code consumption, null-socket guards, and main-thread timing are tested directly.
mu_add_test(
    NAME map_server_handover_tests
    SOURCES
        MapServerHandoverTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/Server/CSMapServer.cpp
)
target_include_directories(map_server_handover_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/map_server_stubs")
target_compile_definitions(map_server_handover_tests PRIVATE
    MU_CHARACTER_SCENE_CPP_PATH="${CMAKE_SOURCE_DIR}/src/source/Scenes/CharacterScene.cpp")
