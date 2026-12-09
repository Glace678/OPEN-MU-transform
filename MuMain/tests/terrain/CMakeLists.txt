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

if((CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING) OR (WIN32 AND CMAKE_HOST_WIN32))
    add_executable(
        test_map_native_contract
        test_map_native_contract.cpp
        test_height_recalculation_and_uv.cpp
        ${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp
    )
    target_link_libraries(test_map_native_contract PRIVATE mu_test_main MuClient::MuClient)
    target_include_directories(test_map_native_contract PRIVATE
        ${CMAKE_SOURCE_DIR}/src/source
        ${CMAKE_SOURCE_DIR}/tests/third_party/doctest
    )
    if(MSVC)
        target_compile_options(test_map_native_contract PRIVATE /utf-8)
    endif()
    add_dependencies(test_map_native_contract Main)
    add_test(NAME test_map_native_contract COMMAND test_map_native_contract)
    if(WIN32)
        set_tests_properties(test_map_native_contract PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>"
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Main>")
    else()
        set_target_properties(test_map_native_contract PROPERTIES BUILD_RPATH "$<TARGET_FILE_DIR:Main>")
        set_tests_properties(test_map_native_contract PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>"
            ENVIRONMENT_MODIFICATION "LD_LIBRARY_PATH=path_list_prepend:$<TARGET_FILE_DIR:Main>")
    endif()
endif()
