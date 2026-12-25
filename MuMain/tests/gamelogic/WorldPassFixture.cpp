// Purpose: supply deterministic map endpoints for production frame orchestration.
// Entry points: MoveObject, ActionObject and RunWorldAmbient.
// Collaborators: WorldObjectFrame and the synthetic object grid.
// Invariant: Only simulation endpoints consume RNG or advance object fields.

#include "WorldPassFixture.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"
#include "Engine/Object/WorldObjectVisibility.h"

int g_iActionTime = 20;
void ClearActionObject()
{
    ++clearActionObjectCalls;
    g_iActionTime = -1;
    WorldObject::actionTicks.Reset();
}
void DrawWorldAmbientMesh(OBJECT*) {}
void MoveObjectSetting(int& count) { count = 0; }
void MoveObjectOnEffect(OBJECT*, int& count, int& visible) { ++count; ++visible; }
void MoveObject(OBJECT* o)
{
    if (o->Type == 37)
        WorldObject::AdvanceSmokeTimer(o->Timer, 2, std::rand() % 2 == 0);
}
void ActionObject(OBJECT* o)
{
    if (WorldTest::actionHook != nullptr)
    {
        WorldTest::actionHook(o);
        return;
    }
    if (o->Type == 5)
        o->Position[2] += 0.25f;
}
void RunWorldAmbient()
{
    for (auto& block : ObjectBlock)
        WorldObject::VisitLive(block, [](OBJECT& o) {
            if (o.Visible)
                TickExpansionProp(&o, &Models[o.Type]);
        });
}
