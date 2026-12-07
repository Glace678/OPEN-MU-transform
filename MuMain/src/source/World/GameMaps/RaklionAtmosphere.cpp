// Purpose: Raklion local weather and ambient visuals.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Raklion map handler, monster models and the map clock.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Models/BoneManager.h"
#include "Render/Terrain/ZzzLodTerrain.h"

#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"

using namespace SEASON4A;

extern int g_iLimitAttackTime;
extern float IntensityTransform[MAX_MESH][MAX_VERTICES];

bool CGM_Raklion::RenderObjectVisual(OBJECT* o, BMD*)
{
    return o->Type == 70 || o->Type == 80;
}

bool CGM_Raklion::CreateSnow(PARTICLE* o)
{
    if (IsIceCity() == false)
        return false;

    o->Type  = BITMAP_LEAF1;
    o->Scale = (float)(rand() % 10 + 3);
    // One-shot per-spawn trait: constant 10% large-flake chance at every refresh
    // rate (rand_fps_check would make big flakes vanish as fps rises).
    if (rand() % 10 == 0)
    {
        o->Scale = (float)(rand() % 3 + 10);
    }

    Vector(Hero->Object.Position[0] + (float)(rand() % 1600 - 800),
           Hero->Object.Position[1] + (float)(rand() % 1400 - 500),
           Hero->Object.Position[2] + (float)(rand() % 200 + 200), o->Position);
    Vector(-(float)(rand() % 30 + 50), 0.f, 0.f, o->Angle);
    vec3_t Velocity;
    Vector(0.f, 0.f, -(float)(rand() % 20 + 30), Velocity);
    float Matrix[3][4];
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(Velocity, Matrix, o->Velocity);

    return true;
}

void CGM_Raklion::RenderBaseSmoke()
{
    EnableAlphaBlend();
    glColor3f(0.4f, 0.4f, 0.45f);
    float WindX2 = (float)((int)WorldTime % 100000) * 0.0006f;
    float WindY2 = -(float)((int)WorldTime % 100000) * 0.0006f;
    RenderBitmapUV(BITMAP_CHROME + 3, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f, WindX2, WindY2,
                   3.0f, 2.0f);
    float WindX = (float)((int)WorldTime % 100000) * 0.0001f;
    RenderBitmapUV(BITMAP_CHROME + 2, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f, WindX, 0.f,
                   0.3f, 0.3f);
}

bool IsIceCity()
{
    if (gMapManager.WorldActive >= WD_57ICECITY && gMapManager.WorldActive <= WD_58ICECITY_BOSS)
    {
        return true;
    }
    else if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
    {
        return true;
    }

    return false;
}
