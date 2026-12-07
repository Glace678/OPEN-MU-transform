mu_add_test(
    NAME test_terrain_light_rows
    SOURCES
        test_terrain_light_rows.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Render/Terrain/TerrainLightRows.cpp
)

mu_add_test(
    NAME test_object_placement_data
    SOURCES
        test_object_placement_data.cpp
        test_pet_data_layout.cpp
        test_terrain_data.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Data/World/ObjectPlacementData.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Data/World/TerrainData.cpp
)

mu_add_test(
    NAME test_map_world_index
    SOURCES test_map_world_index.cpp
)

mu_add_test(
    NAME test_water_surface_mesh
    SOURCES
        test_water_surface_mesh.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Render/Terrain/WaterSurfaceMesh.cpp
)

mu_add_test(
    NAME test_map_visual_ticks
    SOURCES test_map_visual_ticks.cpp
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    mu_add_test(
        NAME test_map_native_contract
        SOURCES
            test_map_native_contract.cpp
            ${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp
        LINK_LIBS MuClient::MuClient
    )
    set_target_properties(test_map_native_contract PROPERTIES BUILD_RPATH "$<TARGET_FILE_DIR:Main>")
endif()
