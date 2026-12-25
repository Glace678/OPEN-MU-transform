# Purpose: register headless unit tests for GroundItemWorld.cpp.
# Compiles the real GroundItemWorld.cpp against minimal stubs to verify
# ClearItems, active-slot bitset traversal, single terrain query, and gravity clamping.

mu_add_test(
    NAME ground_item_world_tests
    SOURCES
        GroundItemWorldTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Engine/Object/GroundItemWorld.cpp
)
target_include_directories(ground_item_world_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/stubs")
