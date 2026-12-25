# 职责：注册无商业资源的 Linux 生产群落验收。
# 不变量：夹具只替换选项窗口，不替换群落运动或时钟。
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_CROSSCOMPILING)
    return()
endif()

add_executable(boid_fixed_step_native
    BoidFixedStep.cpp
    BoidNeighborBenchmark.cpp
    BoidSlotReuse.cpp
    BoidAllocations.cpp
    "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
target_link_libraries(boid_fixed_step_native PRIVATE MuClient::MuClient)
target_link_options(boid_fixed_step_native PRIVATE
    "-Wl,--wrap=_ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv"
    "-Wl,--wrap=_Znwm,--wrap=_Znam,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc")
add_test(NAME boid_fixed_step_native COMMAND boid_fixed_step_native)

add_executable(mount_effects_native
    MountEffectsTests.cpp
    BoidAllocations.cpp
    "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
target_link_libraries(mount_effects_native PRIVATE MuClient::MuClient)
target_link_options(mount_effects_native PRIVATE
    "-Wl,--wrap=_ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv"
    "-Wl,--wrap=_Znwm,--wrap=_Znam,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc")
add_test(NAME mount_effects_native COMMAND mount_effects_native)
