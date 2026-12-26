mu_add_test(
    NAME gamelogic_loader_validation_tests
    SOURCES LoaderValidationTests.cpp
)

mu_add_test(
    NAME gamelogic_item_skill_loader_tests
    SOURCES
        ItemSkillLoaderTests.cpp
        data_loader_stubs/data_loader_stubs.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Data/DataHandler/ItemData/ItemDataLoader.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Data/DataHandler/SkillData/SkillDataLoader.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Data/DataHandler/ItemData/ItemDataHandler.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Data/DataHandler/SkillData/SkillDataHandler.cpp
)
target_include_directories(gamelogic_item_skill_loader_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/data_loader_stubs")

mu_add_test(
    NAME gamelogic_packet_bounds_tests
    SOURCES PacketBoundsTests.cpp
)
mu_add_test(
    NAME gamelogic_quest_request_reward_packet_tests
    SOURCES QuestRequestRewardPacketTests.cpp
)
mu_add_test(
    NAME gamelogic_dispatch_lookup_contract_tests
    SOURCES DispatchLookupContractTests.cpp
)

# 86-69 (P0 #17) / 86-72: compile the REAL NewUIItemMng.cpp against a headless
# stub include tree so ParseItemData and CreateItemByParameters can be driven
# with truncated / over-sized server packets.
mu_add_test(
    NAME item_parse_bounds_tests
    SOURCES
        ItemParseBoundsTests.cpp
        item_parse_stubs/item_parse_stubs.cpp
        ${CMAKE_SOURCE_DIR}/src/source/UI/NewUI/Inventory/NewUIItemMng.cpp
)
target_include_directories(item_parse_bounds_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/item_parse_stubs")
# TextList[50] unified safe-append layer (86-01 / 86-54 / 87-38).
mu_add_test(
    NAME textlist_safe_append_tests
    SOURCES TextListSafeTests.cpp
)
target_include_directories(textlist_safe_append_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/textlist_stubs")

# scope85 L5 client index guards (castle NPC / siege map / guild dialogs /
# shop buy confirm / chat-command parameter page): pin real capacities and
# sweep the exact guard predicates against boundary/malicious indices.
mu_add_test(
    NAME gamelogic_scope85_index_guard_tests
    SOURCES Scope85IndexGuardTests.cpp
)

mu_add_test(
    NAME gamelogic_zzzinterface_target_guards_tests
    SOURCES ZzzInterfaceTargetGuardsTests.cpp
)


# Production material families; only the BMD / platform endpoints are substituted.
set(MU_OBJECT_SOURCE "${CMAKE_SOURCE_DIR}/src/source/Engine/Object")
mu_add_test(
    NAME part_material_determinism_tests
    SOURCES PartMaterialDeterminismTests.cpp
        ${MU_OBJECT_SOURCE}/ObjectPartMaterials.cpp
        ${MU_OBJECT_SOURCE}/PartMaterialArtifacts.cpp
        ${MU_OBJECT_SOURCE}/PartMaterialClassic.cpp
        ${MU_OBJECT_SOURCE}/PartMaterialConsumables.cpp
        ${MU_OBJECT_SOURCE}/PartMaterialHeroes.cpp
        ${MU_OBJECT_SOURCE}/PartMaterialSiege.cpp
)
target_include_directories(part_material_determinism_tests BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/material_stubs")

# Link production traversal and non-rendering frame orchestration into both fixtures.
set(MU_WORLD_FIXTURE
    WorldPassFixture.cpp
    ${MU_OBJECT_SOURCE}/WorldObjectExpansionProps.cpp
    ${MU_OBJECT_SOURCE}/WorldObjectFrame.cpp
    ${MU_OBJECT_SOURCE}/WorldObjectPasses.cpp
)
mu_add_test(NAME world_object_render_purity_tests SOURCES WorldObjectRenderPurityTests.cpp ${MU_WORLD_FIXTURE})
mu_add_test(NAME world_object_block_visibility_tests SOURCES WorldObjectBlockVisibilityTests.cpp ${MU_WORLD_FIXTURE})
mu_add_test(NAME world_object_lifecycle_tests SOURCES WorldObjectLifecycleTests.cpp ${MU_WORLD_FIXTURE})
foreach(test_name world_object_render_purity_tests world_object_block_visibility_tests world_object_lifecycle_tests)
    target_include_directories(${test_name} BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/world_pass_stubs")
endforeach()

mu_add_test(
    NAME world_object_placement_tests
    SOURCES
        WorldObjectPlacementTests.cpp
        ${MU_OBJECT_SOURCE}/WorldObjectPlacement.cpp
)
target_include_directories(world_object_placement_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/world_placement_stubs")


# Complement the recording tests with real, lazy-client BMD bounding-box evaluation on Linux.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_executable(world_object_native_bounds_tests WorldObjectNativeBounds.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(world_object_native_bounds_tests PRIVATE MuClient::MuClient)
    set_target_properties(world_object_native_bounds_tests PROPERTIES BUILD_RPATH "$<TARGET_FILE_DIR:Main>")
    add_test(NAME world_object_native_bounds_contract COMMAND world_object_native_bounds_tests)
    set_tests_properties(world_object_native_bounds_contract PROPERTIES
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>"
        ENVIRONMENT_MODIFICATION "LD_LIBRARY_PATH=path_list_prepend:$<TARGET_FILE_DIR:Main>")
endif()

mu_add_test(
    NAME gamelogic_fixed_step_entity_and_item_tests
    SOURCES FixedStepEntityAndItemTests.cpp
)

mu_add_test(
    NAME gamelogic_pet_entity_adapter_tests
    SOURCES
        PetEntityAdapterTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/GameLogic/Pets/PetEntityRefs.cpp
)
target_include_directories(gamelogic_pet_entity_adapter_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/entity_lease_stubs")

# Compile the real pathfinder with its client headers and editor configuration,
# without linking the full client or substituting any of the search code.
mu_add_test(
    NAME gamelogic_path_boundary_tests
    SOURCES PathBoundaryTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Engine/Pathing/ZzzPath.cpp
)
target_include_directories(gamelogic_path_boundary_tests PRIVATE "$<TARGET_PROPERTY:MuClient,INCLUDE_DIRECTORIES>")
target_compile_definitions(gamelogic_path_boundary_tests PRIVATE "$<TARGET_PROPERTY:MuClient,COMPILE_DEFINITIONS>")

mu_add_test(
    NAME gamelogic_character_roster_index_tests
    SOURCES CharacterRosterIndexTests.cpp
)

mu_add_test(
    NAME gamelogic_zzz_ai_tests
    SOURCES ZzzAITests.cpp
)

mu_add_test(
    NAME gamelogic_character_manager_safety_tests
    SOURCES
        CharacterManagerSafetyTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Character/CharacterManager.cpp
)
target_include_directories(gamelogic_character_manager_safety_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/character_manager_stubs")

mu_add_test(
    NAME gamelogic_csparts_lifecycle_tests
    SOURCES
        CSPartsLifecycleTests.cpp
        csparts_stubs/csparts_stubs.cpp
        ${CMAKE_SOURCE_DIR}/src/source/Character/CSParts.cpp
)
target_include_directories(gamelogic_csparts_lifecycle_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/csparts_stubs")

mu_add_test(
    NAME gamelogic_character_teardown_contract_tests
    SOURCES
        CharacterTeardownContractTests.cpp
        ${CMAKE_SOURCE_DIR}/src/source/GameLogic/Pets/PetEntityRefs.cpp
)
target_include_directories(gamelogic_character_teardown_contract_tests BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/entity_lease_stubs")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_executable(character_pipeline_native_contract_tests CharacterPipelineNativeContractTests.cpp
        "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
    target_link_libraries(character_pipeline_native_contract_tests PRIVATE MuClient::MuClient)
    set_target_properties(character_pipeline_native_contract_tests PROPERTIES BUILD_RPATH "$<TARGET_FILE_DIR:Main>")
    add_test(NAME character_pipeline_native_contract COMMAND character_pipeline_native_contract_tests)
    set_tests_properties(character_pipeline_native_contract PROPERTIES
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:Main>"
        ENVIRONMENT_MODIFICATION "LD_LIBRARY_PATH=path_list_prepend:$<TARGET_FILE_DIR:Main>")
endif()
