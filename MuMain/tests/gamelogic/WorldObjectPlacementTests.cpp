// Purpose: test real CreateObject, DeleteObject, and DeleteObjectTile under ASan/UBSan.
// Entry points: doctest cases verifying reference cleanup and spawn-time after-pass flags.
// Collaborators: WorldObjectPlacement.cpp and world_placement_stubs/stdafx.h.
// Invariant: Every created object is deleted so ASan/LSan sees zero leaks and zero dangling pointers.

#include "doctest.h"
#include "stdafx.h"
#include "Data/World/ObjectPlacementData.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"

namespace WorldObject
{
bool RequiresAfterPass(int type)
{
    return gMapManager.WorldActive == WD_38KANTURU_2ND && type == 8;
}
} // namespace WorldObject

namespace Data::WorldObjects
{
std::optional<ObjectPlacementData> ObjectPlacementData::Parse(std::span<const std::uint8_t>, bool, int)
{
    return std::nullopt;
}
std::optional<std::vector<std::uint8_t>> ObjectPlacementData::Serialize(int) const
{
    return std::nullopt;
}
} // namespace Data::WorldObjects

namespace
{
void ResetPlacementState()
{
    for (auto& block : ObjectBlock)
    {
        while (block.Head != nullptr)
            DeleteObject(block.Head, &block);
        block.Visible = false;
    }
    for (auto& op : Operates)
    {
        op.Live = false;
        op.Owner = nullptr;
    }
    SelectedOperate = -1;
    PickObject = nullptr;
    SceneFlag = MAIN_SCENE;
    gMapManager.WorldActive = WD_0LORENCIA;
}
} // namespace

TEST_CASE("world placement - DeleteObject clears matching Operates, SelectedOperate, and PickObject")
{
    ResetPlacementState();
    vec3_t posA = {500.f, 600.f, 0.f};
    vec3_t posB = {700.f, 800.f, 0.f};
    vec3_t angle = {0.f, 0.f, 0.f};

    OBJECT* objectA = CreateObject(MODEL_POSE_BOX, posA, angle, 1.f);
    OBJECT* objectB = CreateObject(MODEL_POSE_BOX, posB, angle, 1.f);
    REQUIRE(objectA != nullptr);
    REQUIRE(objectB != nullptr);
    REQUIRE(Operates[0].Live);
    REQUIRE(Operates[0].Owner == objectA);
    REQUIRE(Operates[1].Live);
    REQUIRE(Operates[1].Owner == objectB);

    // Also register a duplicate operate entry for objectA to verify full scan cleanup.
    CreateOperate(objectA);
    REQUIRE(Operates[2].Live);
    REQUIRE(Operates[2].Owner == objectA);

    SelectedOperate = 2;
    PickObject = objectA;

    DeleteObject(objectA, &ObjectBlock[objectA->Block]);

    CHECK_FALSE(Operates[0].Live);
    CHECK(Operates[0].Owner == nullptr);
    CHECK_FALSE(Operates[2].Live);
    CHECK(Operates[2].Owner == nullptr);
    CHECK(SelectedOperate == -1);
    CHECK(PickObject == nullptr);

    // Unrelated operate remains intact.
    CHECK(Operates[1].Live);
    CHECK(Operates[1].Owner == objectB);

    DeleteObject(objectB, &ObjectBlock[objectB->Block]);
    CHECK_FALSE(Operates[1].Live);
    CHECK(Operates[1].Owner == nullptr);
}

TEST_CASE("world placement - DeleteObjectTile clears references before freeing matching tile objects")
{
    ResetPlacementState();
    vec3_t pos = {1250.f, 1450.f, 0.f};
    vec3_t angle = {0.f, 0.f, 0.f};

    OBJECT* object = CreateObject(MODEL_POSE_BOX, pos, angle, 1.f);
    REQUIRE(object != nullptr);
    const BYTE blockIndex = object->Block;
    REQUIRE(Operates[0].Live);
    REQUIRE(Operates[0].Owner == object);
    SelectedOperate = 0;
    PickObject = object;

    DeleteObjectTile(12, 14);

    CHECK(ObjectBlock[blockIndex].Head == nullptr);
    CHECK_FALSE(Operates[0].Live);
    CHECK(Operates[0].Owner == nullptr);
    CHECK(SelectedOperate == -1);
    CHECK(PickObject == nullptr);
}

TEST_CASE("world placement - CreateObject sets m_bRenderAfterCharacter once from RequiresAfterPass")
{
    ResetPlacementState();
    gMapManager.WorldActive = WD_38KANTURU_2ND;
    vec3_t pos = {500.f, 600.f, 0.f};
    vec3_t angle = {0.f, 0.f, 0.f};

    OBJECT* afterPassObj = CreateObject(8, pos, angle, 1.f);
    OBJECT* regularObj = CreateObject(99, pos, angle, 1.f);
    REQUIRE(afterPassObj != nullptr);
    REQUIRE(regularObj != nullptr);

    CHECK(afterPassObj->m_bRenderAfterCharacter);
    CHECK_FALSE(regularObj->m_bRenderAfterCharacter);

    ResetPlacementState();
}
