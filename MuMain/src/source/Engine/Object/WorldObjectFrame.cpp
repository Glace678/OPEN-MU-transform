// Purpose: advance world object frame state before any draw pass.
// Entry points: MoveObjects.
// Collaborators: Map hooks, ambient tick and spatial visibility.
// Invariant: Exactly one simulation owner advances action counters and scene time.

#include "Engine/Object/WorldObjectPassClient.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"
#include "Engine/Object/WorldObjectFrameState.h"
#include "Engine/Object/WorldObjectVisibility.h"

namespace WorldObject
{
Core::Time::ReferenceTickAccumulator actionTicks;
int visibleObjects = 0;
bool actionCompleted = false;
}

namespace
{
void MoveBlockObjects(OBJECT_BLOCK& block, int& objectCount, bool updateActionObjects)
{
    if (!block.Visible)
    {
        if (!updateActionObjects)
            return;
        for (auto* object = block.Head; object; object = object->Next)
        {
            if (object->Live)
                ActionObject(object);
        }
        return;
    }

    for (auto* object = block.Head; object; object = object->Next)
    {
        if (!object->Live || !object->Visible)
            continue;
        MoveObject(object);
        MoveObjectOnEffect(object, objectCount, WorldObject::visibleObjects);
        if (updateActionObjects)
            ActionObject(object);
    }
}
}

void MoveObjects()
{
    Time_Effect = WorldObject::EffectPhase(WorldTime);
    UpdateWorldVisibility();
    int objectCount = 0;
    const bool updateActionObjects = g_iActionTime >= 0 && WorldObject::actionTicks.Advance(FPS_ANIMATION_FACTOR) > 0;
    MoveObjectSetting(objectCount);

    WorldObject::actionCompleted = false;
    WorldObject::visibleObjects = 0;
    for (auto& block : ObjectBlock)
        MoveBlockObjects(block, objectCount, updateActionObjects);
    if (updateActionObjects && g_iActionTime == 0)
    {
        if (WorldObject::actionCompleted)
            AddTerrainAttributeRange(13, 70, 3, 6, TW_NOGROUND, false);
        ClearActionObject();
    }
    else if (updateActionObjects && g_iActionTime > 0)
    {
        --g_iActionTime;
    }
    RunWorldAmbient();
}
