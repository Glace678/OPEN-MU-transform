// Purpose: Internal world-model pass boundaries.
// Entry points: model dispatch and scene simulation.
// Collaborators: world visibility, material and model modules.
// Invariant: draw order is the original short-circuit order.

#pragma once

class BMD;
class OBJECT;

namespace WorldModel
{
void DrawSiegeGhost(OBJECT* object, BMD* model);
void PrepareSpecialObjectLight(OBJECT* o, BMD* b, int ExtraMon);
void PrepareObjectAilmentLight(OBJECT* o, BMD* b);
void AdvanceFred(OBJECT* object, BMD* model);
bool DrawPrimaryObjectModel(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon);
bool DrawMapAndNpcObjectModel(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon);
bool DrawAlternateObjectModel(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon);
void DrawObjectAilmentAndModelOverlays(OBJECT* o, BMD* b);
}
