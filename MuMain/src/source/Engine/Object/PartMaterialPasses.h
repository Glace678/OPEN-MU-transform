// Purpose: Internal material family API.
// Entry points: ordered family dispatch.
// Collaborators: per-item recipes and the model renderer.
// Invariant: a handled item never reaches later recipes.

#pragma once

class BMD;
class OBJECT;

namespace PartMaterial
{
void AdvanceCostume(BMD* model, OBJECT* object, int priorFrame);
void PrepareAlliedCloth(OBJECT* o);
void PrepareIllusionCloth(OBJECT* o);
void PrepareHalloweenCloth(OBJECT* o);
void StepActorCostumeCloth(OBJECT* object);
void StepFredObjectCloth(OBJECT* object);
void StepEquipmentPartCloth(void* part, OBJECT* object, BMD* model, int type);
bool DrawArtifactsFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
bool DrawClassicFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
bool DrawConsumablesFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
bool DrawHeroesFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
bool DrawSiegeFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawCursedtempleAlliedPlayer(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawCursedtempleIllusionPlayer(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawFaithArmor(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawGmCharacter(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawHalloween(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawHelper130(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawItem(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawSeedSphereFire1(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
void DrawXmasEventChangeGirl(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType);
}
