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

mu_add_test(
    NAME callback_packet_queue_tests
    SOURCES QueuedPacketCallbackTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/QueuedPacketCallbacks.cpp
)

mu_add_test(NAME hit_packet_layout_tests SOURCES HitPacketViewTests.cpp)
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
