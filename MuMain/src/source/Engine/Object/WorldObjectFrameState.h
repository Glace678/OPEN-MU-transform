// Purpose: share the action tick accumulator with the map transition code.
// Entry points: MoveObjects, actionTicks and visibleObjects.
// Collaborators: Map motion, the render pass fixture and frame orchestration.
// Invariant: Action time is not advanced by drawing.

#pragma once

#include "Core/Time/FrameScaling.h"
class OBJECT;
void MoveObject(OBJECT*);
void MoveObjectSetting(int&);
void MoveObjectOnEffect(OBJECT*, int&, int&);
void ActionObject(OBJECT*);
void MoveObjects();
extern int g_iActionTime;
namespace WorldObject
{
extern Core::Time::ReferenceTickAccumulator actionTicks;
extern int visibleObjects;
}
