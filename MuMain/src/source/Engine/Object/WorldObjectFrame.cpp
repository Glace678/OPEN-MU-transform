// Purpose: advance world object frame state before any draw pass.
// Entry points: MoveObjects.
// Collaborators: Map hooks, ambient tick and spatial visibility.
// Invariant: Exactly one simulation owner advances action counters and scene time.

#include <algorithm>
#include "Engine/Object/WorldObjectPassClient.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"
#include "Engine/Object/WorldObjectFrameState.h"
#include "Engine/Object/WorldObjectVisibility.h"

namespace WorldObject
{
Core::Time::ReferenceTickAccumulator actionTicks;
int visibleObjects = 0;
}

namespace
{
void StepActionObject(OBJECT* object, int actionTickCount)
{
    for (int tick = 0; tick < actionTickCount; ++tick)
        ActionObject(object);
}

void MoveBlockObjects(OBJECT_BLOCK& block, int& objectCount, int actionTickCount)
{
    if (block.Visible)
    {
        for (auto* object = block.Head; object; object = object->Next)
        {
            if (!object->Live || !object->Visible)
                continue;
            MoveObject(object);
            MoveObjectOnEffect(object, objectCount, WorldObject::visibleObjects);
            StepActionObject(object, actionTickCount);
        }
        return;
    }

    for (auto* object = block.Head; object; object = object->Next)
    {
        if (object->Live)
            StepActionObject(object, actionTickCount);
        object->Visible = false;
    }
}
}

void MoveObjects()
{
    Time_Effect = WorldObject::EffectPhase(WorldTime);
    UpdateWorldVisibility();
    int objectCount = 0;
    const int pendingActionTicks =
        g_iActionTime >= 0 ? WorldObject::actionTicks.Advance(FPS_ANIMATION_FACTOR) : 0;
    const int actionTickCount =
        pendingActionTicks > 0 ? std::min(pendingActionTicks - 1, g_iActionTime) + 1 : 0;
    MoveObjectSetting(objectCount);

    WorldObject::visibleObjects = 0;
    for (auto& block : ObjectBlock)
        MoveBlockObjects(block, objectCount, actionTickCount);
    if (actionTickCount > 0 && g_iActionTime >= 0)
        g_iActionTime = std::max(-1, g_iActionTime - actionTickCount);
    RunWorldAmbient();
}
