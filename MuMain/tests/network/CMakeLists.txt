mu_add_test(
    NAME core_packet_inbox_tests
    SOURCES PacketInboxTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Network/IncomingPacketQueue.cpp
)
