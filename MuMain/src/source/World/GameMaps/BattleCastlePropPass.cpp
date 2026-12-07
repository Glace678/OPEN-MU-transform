// Purpose: Siege map prop simulation and draw submission.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Siege map runtime state, models and the active world.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "UI/Legacy/UIManager.h"
#include "Audio/DSPlaySound.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Character/CSParts.h"

#include "World/MapInfra/MapManager.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Render/Models/BoneManager.h"

#include "Guild/GuildCache.h"
#include "Engine/Object/ZzzInterface.h"
#include "Camera/CameraProjection.h"

extern int   WaterTextureNumber;
extern char* NUM_MUSIC;
#include "World/GameMaps/BattleCastleRuntime.h"

namespace battleCastle
{
using namespace detail;

bool MoveBattleCastleVisual(OBJECT* o)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    float  Luminosity;
    vec3_t Light;

    switch (o->Type)
    {
        case 4:
            o->HiddenMesh         = -1;
            o->BlendMeshTexCoordU = WorldTime * 0.0001f;
            break;

        case 19:
            break;

        case 42:
        case 52:
        case 54:
            o->HiddenMesh = -2;
            break;

        case 0:
            if (IsBattleCastleStart() == false)
            {
                Luminosity = (float)(rand() % 4 + 3) * 0.1f;
                Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
                AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
            }
            o->HiddenMesh = -2;
            break;

        case 53:
            if (IsBattleCastleStart())
            {
                Luminosity = (float)(rand() % 4 + 3) * 0.1f;
                Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
                AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
            }
            o->HiddenMesh = -2;
            break;

        case 66:
            o->HiddenMesh = -2;
            if (IsBattleCastleStart())
            {
                if (runtime.crownActive == false)
                {
                    o->HiddenMesh = -1;
                }
                o->BlendMeshTexCoordV = WorldTime * 0.001f;
            }
            break;

        case BATTLE_CASTLE_WALL1:
        case BATTLE_CASTLE_WALL2:
        case BATTLE_CASTLE_WALL3:
        case BATTLE_CASTLE_WALL4:
            break;

        case MODEL_BATTLE_GUARD2:
            if (IsBattleCastleStart())
            {
                o->HiddenMesh = -2;
            }
            else
            {
                o->HiddenMesh = -1;
            }
            break;
    }
    return true;
}

bool RenderBattleCastleVisual(OBJECT* o, BMD* b)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    vec3_t Light;

    switch (o->Type)
    {
        case 0:
            if (IsBattleCastleStart() == false && rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_TRUE_FIRE, o->Position, o->Angle, Light, 0, o->Scale);
            }
            break;

        case 41:
            o->BlendMeshLight = sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
            break;

        case 42:
            if (IsBattleCastleStart() && rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 21, o->Scale);
            }
            break;
        case 52:
            if (IsBattleCastleStart() == false)
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticleFpsChecked(BITMAP_WATERFALL_5, o->Position, o->Angle, Light, 6, o->Scale);
            }
            break;
        case 53:
            if (IsBattleCastleStart() && rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_TRUE_FIRE, o->Position, o->Angle, Light, 0, o->Scale);
            }
            break;
        case 54:
            if (IsBattleCastleStart() == false)
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticleFpsChecked(BITMAP_WATERFALL_3 + (rand() % 2), o->Position, o->Angle, Light, 0);
            }
            break;
    }

    return true;
}

namespace
{
bool TryRenderCastleScrolledPropMesh(OBJECT* object, BMD* model)
{
    if (object->Type == 12)
    {
        Vector(1.f, 1.f, 1.f, model->BodyLight);
        model->RenderMesh(0, RENDER_TEXTURE, object->Alpha, object->BlendMesh, object->BlendMeshLight,
                          object->BlendMeshTexCoordU, object->BlendMeshTexCoordV);
        model->RenderMesh(1, RENDER_TEXTURE, object->Alpha, object->BlendMesh, object->BlendMeshLight,
                          object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, BITMAP_INTERFACE_MAP);
        return true;
    }
    if (object->Type == 17)
    {
        model->StreamMesh = 0;
        Vector(0.45f, 0.45f, 0.45f, model->BodyLight);
        model->RenderBody(RENDER_TEXTURE, object->Alpha, object->BlendMesh, object->BlendMeshLight,
                          object->BlendMeshTexCoordU, (int)WorldTime % 10000 * 0.0002f, object->HiddenMesh);
        model->StreamMesh = -1;
        return true;
    }
    if (object->Type == 51)
    {
        model->StreamMesh = 0;
        model->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, object->Alpha, object->BlendMesh, object->BlendMeshLight,
                          -(int)WorldTime % 10000 * 0.0002f, object->BlendMeshTexCoordV, object->HiddenMesh);
        model->StreamMesh = -1;
        return true;
    }
    if (object->Type == 66)
    {
        Vector(0.1f, 0.4f, 0.6f, model->BodyLight);
        model->RenderBody(RENDER_CHROME | RENDER_BRIGHT, object->Alpha, object->BlendMesh,
                          sinf(WorldTime * 0.001f) * 0.2f + 0.3f, object->BlendMeshTexCoordU,
                          object->BlendMeshTexCoordV, object->HiddenMesh);
        return true;
    }
    return false;
}

void RenderCastleThronePropMesh(OBJECT* object, BMD* model)
{
    if (IsBattleCastleStart())
    {
        model->BeginRender(object->Alpha);
        glColor3fv(model->BodyLight);
        model->RenderMesh(3, RENDER_TEXTURE, object->Alpha, object->BlendMesh, object->BlendMeshLight,
                          object->BlendMeshTexCoordU, object->BlendMeshTexCoordV);
        Vector(0.3f, 0.3f, 0.3f, model->BodyLight);
        model->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME, object->Alpha, object->BlendMesh,
                          object->BlendMeshLight, object->BlendMeshTexCoordU, object->BlendMeshTexCoordV,
                          BITMAP_CHROME);
        Vector(0.2f, 0.2f, 0.5f, model->BodyLight);
        model->RenderMesh(3, RENDER_BRIGHT | RENDER_METAL, object->Alpha, object->BlendMesh,
                          object->BlendMeshLight, object->BlendMeshTexCoordU, object->BlendMeshTexCoordV,
                          BITMAP_CHROME);
        Vector(1.f, 1.f, 1.f, model->BodyLight);
        model->EndRender();
        return;
    }

    model->RenderBody(RENDER_TEXTURE, object->Alpha, object->BlendMesh, object->BlendMeshLight,
                      object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, object->HiddenMesh);
    Vector(0.3f, 0.3f, 0.3f, model->BodyLight);
    model->RenderBody(RENDER_BRIGHT | RENDER_CHROME, object->Alpha, 0.5f, object->BlendMeshLight,
                      object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, object->HiddenMesh, BITMAP_CHROME);
    Vector(0.2f, 0.2f, 0.5f, model->BodyLight);
    model->RenderBody(RENDER_BRIGHT | RENDER_METAL, object->Alpha, 0.5f, object->BlendMeshLight,
                      object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, object->HiddenMesh, BITMAP_CHROME);
    Vector(1.f, 1.f, 1.f, model->BodyLight);
}
}

bool RenderBattleCastleObjectMesh(OBJECT* o, BMD* b)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    if (TryRenderCastleScrolledPropMesh(o, b))
    {
        return true;
    }
    if (o->Type == 50 || o->Type == 83 || o->Type == 84 || o->Type == 85)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        if (IsBattleCastleStart() == false)
        {
            DisableAlphaBlend();
            glColor3f(0.f, 0.f, 0.f);
            b->RenderBodyShadow(o->BlendMesh, o->HiddenMesh);
        }
        return true;
    }
    if (o->Type == 19)
    {
        RenderCastleThronePropMesh(o, b);
        return true;
    }
    if (o->Type >= BATTLE_CASTLE_WALL1 && o->Type <= BATTLE_CASTLE_WALL4)
    {
        if (o->SubType == 0)
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        else
        {
            b->RenderMeshEffect(0, MODEL_WALL_PART1);
        }
        return true;
    }

    return RenderBattleCastleMonsterObjectMesh(o, b);
}

void MoveFlyBigStone(OBJECT* o) {}
}
