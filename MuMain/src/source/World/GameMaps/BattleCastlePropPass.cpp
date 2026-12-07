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

bool RenderBattleCastleObjectMesh(OBJECT* o, BMD* b)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    if (o->Type == 12)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_INTERFACE_MAP);
        return true;
    }
    else if (o->Type == 17)
    {
        b->StreamMesh = 0;
        Vector(0.45f, 0.45f, 0.45f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      (int)WorldTime % 10000 * 0.0002f, o->HiddenMesh);
        b->StreamMesh = -1;
        return true;
    }
    else if (o->Type == 51)
    {
        b->StreamMesh = 0;
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      -(int)WorldTime % 10000 * 0.0002f, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->StreamMesh = -1;
        return true;
    }
    else if (o->Type == 66)
    {
        Vector(0.1f, 0.4f, 0.6f, b->BodyLight);
        b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, sinf(WorldTime * 0.001f) * 0.2f + 0.3f,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    else if (o->Type == 50 || o->Type == 83 || o->Type == 84 || o->Type == 85)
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
    else if (o->Type == 19)
    {
        if (IsBattleCastleStart())
        {
            b->BeginRender(o->Alpha);
            glColor3fv(b->BodyLight);
            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(0.3f, 0.3f, 0.3f, b->BodyLight);
            b->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            Vector(0.2f, 0.2f, 0.5f, b->BodyLight);
            b->RenderMesh(3, RENDER_BRIGHT | RENDER_METAL, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->EndRender();
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(0.3f, 0.3f, 0.3f, b->BodyLight);
            b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0.5f, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
            Vector(0.2f, 0.2f, 0.5f, b->BodyLight);
            b->RenderBody(RENDER_BRIGHT | RENDER_METAL, o->Alpha, 0.5f, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
        }
        return true;
    }
    else if (o->Type >= BATTLE_CASTLE_WALL1 && o->Type <= BATTLE_CASTLE_WALL4)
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
    else
    {
        return RenderBattleCastleMonsterObjectMesh(o, b);
    }

    return false;
}

void MoveFlyBigStone(OBJECT* o) {}
}
