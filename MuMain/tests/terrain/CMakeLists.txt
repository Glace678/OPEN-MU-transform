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

mu_add_test(
    NAME test_map_teardown_epoch_contract
    SOURCES test_map_teardown_epoch_contract.cpp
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

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    target_sources(test_map_native_contract PRIVATE test_raklion_ambient_lifecycle.cpp)
    target_link_options(test_map_native_contract PRIVATE "-Wl,--wrap=_Z14rand_fps_checki")
endif()

# Real bitmap reference/decoder and occupation code, with synthetic image and headless GPU boundaries.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    find_package(OpenGL REQUIRED)
    add_executable(test_world_weather_lifecycle
        test_world_weather_lifecycle.cpp
        WorldLifecycleTestBackend.cpp
        ${CMAKE_SOURCE_DIR}/src/source/World/MapInfra/WorldTileAssets.cpp
        ${CMAKE_SOURCE_DIR}/src/source/World/MapInfra/MapManager.cpp
        ${CMAKE_SOURCE_DIR}/src/source/World/MapInfra/WorldMetadata.cpp
        ${CMAKE_SOURCE_DIR}/src/source/World/GameMaps/GMCrywolf1st.cpp
        ${CMAKE_SOURCE_DIR}/src/source/World/GameMaps/GMDoppelGanger2.cpp
        ${CMAKE_SOURCE_DIR}/src/source/World/GameMaps/GMKarutan1.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Render/Sprites/GlobalBitmap.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Core/Time/Timer.cpp)
    target_link_libraries(test_world_weather_lifecycle PRIVATE
        mu_test_main MuHDCore ${TURBOJPEG_LIBRARY} OpenGL::GL)
    target_include_directories(test_world_weather_lifecycle PRIVATE
        $<TARGET_PROPERTY:MuClient,INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:SDL3::SDL3,INTERFACE_INCLUDE_DIRECTORIES>
        ${CMAKE_SOURCE_DIR}/src/ThirdParty/SDL_mixer/include
        ${CMAKE_SOURCE_DIR}/tests/third_party/doctest)
    target_compile_definitions(test_world_weather_lifecycle PRIVATE $<TARGET_PROPERTY:MuClient,COMPILE_DEFINITIONS>)
    # Uncalled object/monster type owners are deliberately absent from the isolated link.
    target_compile_options(test_world_weather_lifecycle PRIVATE
        -ffunction-sections -fdata-sections -fno-sanitize=vptr)
    # BITMAP_t is a legacy packed ABI containing std::vector; do not change that ABI in this contract.
    set_source_files_properties(${CMAKE_SOURCE_DIR}/src/source/Render/Sprites/GlobalBitmap.cpp
        PROPERTIES COMPILE_OPTIONS "-fno-sanitize=alignment")
    target_link_options(test_world_weather_lifecycle PRIVATE "-Wl,--gc-sections")
    add_dependencies(test_world_weather_lifecycle GenWireSizes)
    if(TARGET ResxGen)
        add_dependencies(test_world_weather_lifecycle ResxGen)
    endif()
    add_test(NAME test_world_weather_lifecycle COMMAND test_world_weather_lifecycle)
endif()
