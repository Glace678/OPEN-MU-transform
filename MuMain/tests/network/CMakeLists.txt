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
