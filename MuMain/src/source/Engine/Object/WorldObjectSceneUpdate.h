// Purpose: bridge world tick, pose preparation and spatial submission.
// Entry points: UpdateWorldVisibility, RunWorldAmbient and DrawWorldAmbientMesh.
// Collaborators: WorldObjectSimulation, WorldObjectAmbient and WorldObjectPasses.
// Invariant: geometry stays on the render path; visual emissions belong to updates.

#pragma once

class OBJECT;
class BMD;
void UpdateWorldVisibility();
void RunWorldAmbient();
void RunCharacterCostumes();
void DrawWorldAmbientMesh(OBJECT* object);
void TickExpansionProp(OBJECT*, BMD*);
bool DrawExpansionProp(OBJECT*, BMD*);
namespace WorldObject
{
bool RequiresAfterPass(int type);
bool HasSpecialOpaquePass();
bool AmbientVisible(const OBJECT& object);
}
