// Purpose: regression tests for off-screen visibility transitions and deferred action reset.
// Entry points: doctest cases driving real UpdateWorldVisibility and MoveObjects.
// Collaborators: WorldObjectPasses.cpp, WorldObjectFrame.cpp and WorldPassFixture.
// Invariant: Off-screen steady state skips walks while preserving visible-to-hidden cleanup and action order.

#include "doctest.h"
#include "WorldPassFixture.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"

namespace WorldObject
{
extern bool actionCompleted;
}

namespace
{
struct MultiBlockActionState
{
    int activeType = 36;
    std::vector<int> visitedIds;
    std::vector<int> completedIds;
};

MultiBlockActionState g_actionState;

void MultiBlockActionCallback(OBJECT* object)
{
    if (g_iActionTime < 0)
        return;
    g_actionState.visitedIds.push_back(object->id);
    if (object->Type == 9 || object->Type == 10)
    {
        if (g_iActionTime == 0)
        {
            object->HiddenMesh = -1;
            object->PKKey = 4;
        }
        return;
    }
    if (object->Type != g_actionState.activeType)
        return;
    if (g_iActionTime == 0)
    {
        object->HiddenMesh = -2;
        object->Angle[0] = 90.f;
        WorldObject::actionCompleted = true;
        g_actionState.completedIds.push_back(object->id);
    }
}
} // namespace

TEST_CASE("world objects - off-screen transitions clear visibility once and skip steady-state walks")
{
    WorldTest::ResetGrid(0, 800, false);
    g_iActionTime = -1;

    UpdateWorldVisibility();
    REQUIRE(ObjectBlock[0].Visible);
    REQUIRE_FALSE(ObjectBlock[255].Visible);
    OBJECT& nearObject = WorldTest::props[1];
    OBJECT& farObject = WorldTest::props[255 * WorldTest::PerBlock + 1];
    REQUIRE(nearObject.Live);
    REQUIRE(farObject.Live);
    CHECK(nearObject.Visible);
    CHECK_FALSE(farObject.Visible);

    // Move camera away so block 0 transitions from visible to hidden.
    g_Camera = {{24800.f, 24800.f, 30.f}, false};
    UpdateWorldVisibility();
    CHECK_FALSE(ObjectBlock[0].Visible);
    CHECK_FALSE(nearObject.Visible);
    CHECK(ObjectBlock[255].Visible);
    CHECK(farObject.Visible);

    // Steady-state off-screen block 0 must not be walked again on subsequent frames.
    nearObject.Visible = true;
    UpdateWorldVisibility();
    CHECK_FALSE(ObjectBlock[0].Visible);
    CHECK(nearObject.Visible);

    // MoveBlockObjects must also skip steady-state off-screen blocks when no action tick is active.
    MoveObjects();
    CHECK(nearObject.Visible);

    // Moving camera back onto block 0 recomputes visibility normally.
    g_Camera = {{800.f, 800.f, 30.f}, false};
    UpdateWorldVisibility();
    CHECK(ObjectBlock[0].Visible);
    CHECK(nearObject.Visible);
}

TEST_CASE("world objects - login scene still advances fade for off-screen blocks")
{
    WorldTest::ResetGrid(WD_73NEW_LOGIN_SCENE, 800, false);
    OBJECT& farObject = WorldTest::props[255 * WorldTest::PerBlock + 1];
    farObject.AlphaTarget = 0.75f;
    farObject.Alpha = 0.75f;
    farObject.BlendMeshLight = 0.75f;

    UpdateWorldVisibility();
    CHECK_FALSE(ObjectBlock[255].Visible);
    CHECK_FALSE(farObject.Visible);
    CHECK(farObject.AlphaTarget == 0.0f);
    CHECK(farObject.Alpha == 0.0f);
    CHECK(farObject.BlendMeshLight == 0.0f);
}

TEST_CASE("world objects - multi-block action objects all complete final tick before post-loop reset")
{
    WorldTest::ResetGrid(0, 800, false);
    g_actionState = MultiBlockActionState{};
    WorldTest::actionHook = &MultiBlockActionCallback;

    // Place matching gate objects in low (visible) and high (off-screen) blocks plus a high-block bridge prop.
    OBJECT& lowGate = WorldTest::props[1];
    OBJECT& highGate = WorldTest::props[240 * WorldTest::PerBlock + 1];
    OBJECT& highBridge = WorldTest::props[250 * WorldTest::PerBlock + 1];
    lowGate.Type = 36;
    lowGate.HiddenMesh = -1;
    lowGate.Angle[0] = 45.f;
    highGate.Type = 36;
    highGate.HiddenMesh = -1;
    highGate.Angle[0] = 45.f;
    highBridge.Type = 9;
    highBridge.HiddenMesh = -2;
    highBridge.PKKey = 0;

    // Tick 1: g_iActionTime == 1 decrements to 0 without clearing action state.
    g_iActionTime = 1;
    MoveObjects();
    CHECK(g_iActionTime == 0);
    CHECK(clearActionObjectCalls == 0);
    CHECK(terrainAttributeCalls.empty());
    CHECK(lowGate.HiddenMesh == -1);
    CHECK(highGate.HiddenMesh == -1);

    // Tick 2: g_iActionTime == 0 completes both low and high blocks, then applies terrain attribute and clears once.
    g_actionState.completedIds.clear();
    MoveObjects();
    CHECK(lowGate.HiddenMesh == -2);
    CHECK(lowGate.Angle[0] == 90.f);
    CHECK(highGate.HiddenMesh == -2);
    CHECK(highGate.Angle[0] == 90.f);
    CHECK(highBridge.HiddenMesh == -1);
    CHECK(highBridge.PKKey == 4);
    CHECK(g_actionState.completedIds == std::vector<int>{lowGate.id, highGate.id});
    CHECK(g_iActionTime == -1);
    CHECK(clearActionObjectCalls == 1);
    REQUIRE(terrainAttributeCalls.size() == 1);
    CHECK(terrainAttributeCalls[0] == TerrainAttributeCall{13, 70, 3, 6, TW_NOGROUND, false});
}

TEST_CASE("world objects - final action tick without completion clears state without terrain update")
{
    WorldTest::ResetGrid(0, 800, false);
    g_actionState = MultiBlockActionState{999, {}, {}};
    WorldTest::actionHook = &MultiBlockActionCallback;
    g_iActionTime = 0;

    MoveObjects();
    CHECK(g_iActionTime == -1);
    CHECK(clearActionObjectCalls == 1);
    CHECK(terrainAttributeCalls.empty());
}
