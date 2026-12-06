# 职责：注册真实引擎入口的锁步验收；可选同进程链接可重取的归档基准。
# 不变量：正常配置不访问网络；两套求解器只共享输入和未更改的引擎服务。
add_executable(cloth_clock_contract ClothClock.cpp)
target_include_directories(cloth_clock_contract PRIVATE "${CMAKE_SOURCE_DIR}/src/source")
if(MINGW)
    target_link_options(cloth_clock_contract PRIVATE -static)
endif()
add_test(NAME cloth_clock_contract COMMAND cloth_clock_contract)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_CROSSCOMPILING)
    return()
endif()
set(MU_CLOTH_REFERENCE_DIR "" CACHE PATH "Optional archived production sources from PrepareArchive.py")
add_executable(cloth_fixed_step_native ClothFixedStep.cpp ClothBaseline.cpp ClothMeshProbe.cpp
    "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
target_link_libraries(cloth_fixed_step_native PRIVATE MuClient::MuClient)
add_test(NAME cloth_fixed_step_native COMMAND cloth_fixed_step_native)
if(MU_CLOTH_REFERENCE_DIR)
    add_library(cloth_reference OBJECT
        "${MU_CLOTH_REFERENCE_DIR}/PhysicsManager.cpp" "${MU_CLOTH_REFERENCE_DIR}/ArchivedBoid.cpp" LegacyAdapter.cpp)
    target_include_directories(cloth_reference BEFORE PRIVATE "${MU_CLOTH_REFERENCE_DIR}")
    target_link_libraries(cloth_reference PRIVATE MuClient)
    foreach(type IN ITEMS CPhysicsVertex CPhysicsCollision CPhysicsColSphere CPhysicsCloth CPhysicsClothMesh
                          CPhysicsManager St_PhysicsLink)
        target_compile_definitions(cloth_reference PRIVATE "${type}=Archived${type}")
    endforeach()
    target_compile_definitions(cloth_fixed_step_native PRIVATE MU_CLOTH_HAS_ARCHIVE)
    target_sources(cloth_fixed_step_native PRIVATE $<TARGET_OBJECTS:cloth_reference>
        ../boids_step/BoidNeighborBenchmark.cpp ../boids_step/BoidAllocations.cpp)
    target_link_options(cloth_fixed_step_native PRIVATE
        "-Wl,--wrap=_Znwm,--wrap=_Znam,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc")
    add_test(NAME cloth_archived_25hz COMMAND cloth_fixed_step_native --regress)
endif()
