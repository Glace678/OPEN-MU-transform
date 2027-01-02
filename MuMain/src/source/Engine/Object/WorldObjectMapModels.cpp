// Purpose: Map-specific mesh and effect-material recipes.
// Entry points: DrawMapAndNpcObjectModel.
// Collaborators: map models and the mesh renderer.
// Invariant: shading layers keep their authored ordering.

#include "stdafx.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"
#include "Engine/Object/GroundItemWorld.h"
#include <SDL3/SDL_log.h>
#include <limits>
#include <memory>
#include "Core/Time/FrameScaling.h"
#include "Camera/CameraMove.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Shaders/ItemSpecularShader.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Effects/ZzzEffect.h"
#include "Scenes/SceneCore.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Audio/DSPlaySound.h"
#include "Camera/ICamera.h"

#include "Render/Models/SideHair.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Engine/AI/GOBoid.h"
#include "Character/CSParts.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Core/RenderConfig.h"
#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "Scenes/MainScene.h"
#include "World/MapInfra/MapManager.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "GameLogic/Items/CComGem.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Character/CharacterManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "GameLogic/Social/MonkSystem.h"
#include "UI/NewUI/NewUISystem.h"
#include "Camera/CameraManager.h"
#include "Camera/CameraProjection.h"
#include "Camera/OrbitalCamera.h"
#include "Engine/Object/CullingConstants.h"

// DevEditor function declarations
#ifdef _EDITOR
extern "C" float DevEditor_GetLoginObjectDist();
#endif

extern vec3_t VertexTransform[MAX_MESH][MAX_VERTICES];
extern vec3_t LightTransform[MAX_MESH][MAX_VERTICES];

#include "Engine/Object/WorldObjectModelPasses.h"

namespace WorldModel
{
void MappedObjectDrawKalimaShop(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.6f;
    b->BeginRender(o->Alpha);
    b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    vec3_t Position, Light, p, Angle;
    Vector(0.4f, 0.2f, 0.4f, Light);
    Vector(30.f, 40.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[3], p, Position);

    VectorAdd(Position, o->Position, Position);
    CreateSprite(BITMAP_LIGHT, Position, Luminosity + 3.5f, Light, o, 50.f);

    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[21], p, Position);
    VectorAdd(Position, o->Position, Position);
    CreateSprite(BITMAP_LIGHT, Position, Luminosity + 3.5f, Light, o, 50.f);

    Vector(0.f, 0.f, 0.f, Angle);
    Vector(1.f, 1.f, 1.f, Light);
    VectorCopy(o->Position, Position);
    Position[0] += 40.f;
    Position[1] += 30.f;
    Position[2] -= 90.f;
    CreateParticleFpsChecked(BITMAP_SMOKE, Position, Angle, Light, 11, 0.4f);

    VectorCopy(o->Position, Position);
    Position[0] -= 40.f;
    Position[1] -= 30.f;
    Position[2] -= 90.f;
    CreateParticleFpsChecked(BITMAP_SMOKE, Position, Angle, Light, 11, 0.4f);
    b->EndRender();
}

void MappedObjectDrawCrust(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (ExtraMon == 0)
    {
        float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        Vector(Luminosity + 0.5f, 0.3f - Luminosity * 0.5f, -Luminosity * 0.5f + 0.5f, b->BodyLight);
        //Vector(1.f,1.f,1.f,b->BodyLight);
        //if ( c->Dead == 0)
        {
            b->StreamMesh = 0;
            Vector(.4f, .3f, .5f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_JANUSEXT);
            Vector(.5f, .5f, .5f, b->BodyLight);
            b->StreamMesh = -1;
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    else if (ExtraMon == 301)
    {
        //					b->BodyScale     = o->Scale + (o->Scale/1.0f);
        //					Vector(0.7f,0.5f,0.8f,b->BodyLight);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->BeginRender(o->Alpha);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
        b->EndRender();
    }
    else
    {
        Vector(0.1f, 1.0f, .8f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        //Vector( 0.1f, sinf(WorldTime*0.002f)*0.5f+0.5f, sinf(WorldTime*0.00173f)*0.5f+0.5f,b->BodyLight);
    }
}

void MappedObjectDrawSummonerSummonNeil(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Alpha < 0.7f)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->Alpha, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 2, o->Alpha, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
    }
    else
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
    }
    Vector(1.0f, 0.0f, 0.0f, b->BodyLight);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, o->Alpha, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  -1);

    vec3_t vPos, vRelative, vLight;
    Vector(0.0f, 0.0f, 0.0f, vRelative);
    Vector(1.0f, 0.0f, 0.0f, vLight);
    for (int i = 51; i <= 59; ++i)
    {
        b->TransformPosition(BoneTransform[i], vRelative, vPos, false);
        CreateSprite(BITMAP_LIGHT, vPos, 1.0f, vLight, o);
    }

    float Start_Frame = 0.f;
    float End_Frame   = 10.0f;
    if (o->AnimationFrame >= Start_Frame && o->AnimationFrame <= End_Frame && o->CurrentAction == 0)
    {
        vec3_t Light;
        Vector(1.0f, 0.0f, 0.0f, Light);

        vec3_t StartPos, StartRelative;
        vec3_t EndPos, EndRelative;

        float fActionSpeed    = o->Velocity * static_cast<float>(FPS_ANIMATION_FACTOR);
        float fSpeedPerFrame  = fActionSpeed / 10.f;
        float fAnimationFrame = o->AnimationFrame - fActionSpeed;
        for (int i = 0; i < 10; i++)
        {
            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                         o->HeadAngle);

            Vector(0.f, 0.f, 0.f, StartRelative);
            Vector(0.f, 0.f, 0.f, EndRelative);

            b->TransformPosition(BoneTransform[51], StartRelative, StartPos, false);
            b->TransformPosition(BoneTransform[59], EndRelative, EndPos, false);
            CreateObjectBlur(o, StartPos, EndPos, Light, 2);

            fAnimationFrame += fSpeedPerFrame;
        }
    }
}

bool TryMappedObjectSpecialmaterial(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (DrawExpansionProp(o, b))
        return true;
    if (RenderHellasObjectMesh(o, b))
    {
        return true;
    }

    if (battleCastle::RenderBattleCastleObjectMesh(o, b))
    {
        return true;
    }

    if (M31HuntingGround::RenderHuntingGroundObjectMesh(o, b, ExtraMon))
    {
        return true;
    }

    if (M34CryingWolf2nd::RenderCryingWolf2ndObjectMesh(o, b))
    {
        return true;
    }

    if (M33Aida::RenderAidaObjectMesh(o, b, ExtraMon))
    {
        return true;
    }

    if (M34CryWolf1st::RenderCryWolf1stObjectMesh(o, b, ExtraMon))
    {
        return true;
    }

    if (M37Kanturu1st::RenderKanturu1stObjectMesh(o, b))
    {
        return true;
    }

    if (M38Kanturu2nd::Render_Kanturu2nd_ObjectMesh(o, b))
    {
        return true;
    }

    if (M39Kanturu3rd::RenderKanturu3rdObjectMesh(o, b, ExtraMon))
    {
        return true;
    }

    if (SEASON3A::CGM3rdChangeUp::Instance().RenderObjectMesh(o, b))
    {
        return true;
    }

    if (g_CursedTemple->RenderObjectMesh(o, b, ExtraMon))
    {
        return true;
    }

    if (SEASON3B::GMNewTown::RenderObject(o, b, ExtraMon))
    {
        return true;
    }

    if (SEASON3C::GMSwampOfQuiet::RenderObject(o, b, ExtraMon))
    {
        return true;
    }

    if (TheMapProcess().RenderObjectMesh(o, b))
    {
        return true;
    }
    return false;
}

bool TryMappedObjectKalimaShop(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_KALIMA_SHOP)
    {
        MappedObjectDrawKalimaShop(o, b, Translate, Select, ExtraMon);
        return true;
    }

    if (o->Type == MODEL_NPC_QUARREL)
    {
        Vector(0.5f, 0.5f, 0.8f, b->BodyLight);
        b->BeginRender(o->Alpha);
        for (int i = 0; i < Models[o->Type].NumMeshs; i++)
        {
            b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(i, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
        }
        b->EndRender();
        return true;
    }

    if (o->Type == MODEL_SEED_MASTER)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float fLumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.2f + 0.0f;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, fLumi, 1, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_MUTANT)
    {
        if (ExtraMon)
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->BeginRender(o->Alpha);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            b->EndRender();
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }
    return false;
}

bool TryMappedObjectTantallos(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_TANTALLOS && o->SubType == 1)
    {
        b->BeginRender(o->Alpha);
        float Light = sinf(WorldTime * 0.002f) * 0.01f + 1.f;
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, Light, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_MONSTER_SKIN + 1);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, Light, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_MONSTER_SKIN);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, Light, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, Light, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->EndRender();
        return true;
    }

    if (o->Type == MODEL_MAGIC_SKELETON)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, 2, 1.0f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_MOLT)
    {
        b->BeginRender(o->Alpha);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->EndRender();
        // DXP-20 inc4: CSideHair reads VertexTransform[1] directly (mesh 1, the hair
        // silhouette -- see CSideHair::Create()'s `for (int i = 1; i < 2; ++i)`), but mesh 1
        // is never passed to RenderMesh()/RenderBody() for this object, so nothing else
        // here would trigger its materialization under the lazy gate.
        b->EnsureCpuVertices(1);
        thread_local CSideHair sideHair;
        sideHair.Create(VertexTransform, b, o);
        sideHair.Render(VertexTransform, LightTransform);
        sideHair.Destroy();
        return true;
    }

    if (o->Type == MODEL_DRAKAN)
    {
        if (ExtraMon)
        {
            Vector(.1f, 0.1f, 0.1f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, 1);
            Vector(1.0f, 0.1f, 0.1f, b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }
    return false;
}

bool TryMappedObjectOrcArcher(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_ORC_ARCHER)
    {
        if (ExtraMon)
        {
            Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_DEST_ORC_WAR0);
            //					b->RenderMesh(1,RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight,o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,BITMAP_DEST_ORC_WAR1);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_DEST_ORC_WAR2);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (o->Type == MODEL_ORC)
    {
        if (ExtraMon)
        {
            Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_DEST_ORC_WAR1);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_DEST_ORC_WAR0);
            //b->RenderMesh(2,RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight,o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,BITMAP_DEST_ORC_WAR2);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (o->Type == MODEL_CURSED_KING)
    {
        if (ExtraMon)
        {
            Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, 1, BITMAP_WHITE_WIZARD);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (o->Type == MODEL_CRUST)
    {
        MappedObjectDrawCrust(o, b, Translate, Select, ExtraMon);
        return true;
    }
    return false;
}

bool TryMappedObjectPhantomKnight(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_PHANTOM_KNIGHT)
    {
        float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        Vector(Luminosity + 0.5f, 0.3f - Luminosity * 0.5f, -Luminosity * 0.5f + 0.5f, b->BodyLight);
        //Vector(1.f,1.f,1.f,b->BodyLight);
        Vector(.9f, .8f, 1.0f, b->BodyLight);
        b->RenderBody(RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        //Vector(.7f,.2f,.2f,b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_QUEEN_RAINER)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1, -1);
        //b->RenderMesh(1,RENDER_TEXTURE|RENDER_PONG|RENDER_WAVE,1.0f,o->BlendMesh,o->BlendMeshLight,o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_WAVE, 0.5f, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_WAVE, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_LUNAR_RABBIT)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_MOONHARVEST_MOON)
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_MOONHARVEST_GAM)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_MOONHARVEST_SONGPUEN1)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_MOONHARVEST_SONGPUEN2)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TryMappedObjectNpcCherryblossom(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_NPC_CHERRYBLOSSOM)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, 2.f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_CHROME7, 0.25f, o->BlendMesh, 1.f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderBody(RENDER_TEXTURE, 0.8f, o->BlendMesh, 2.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 0);
        return true;
    }

    if (o->Type == MODEL_NPC_CHERRYBLOSSOMTREE)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_DARK_PHEONIX)
    {
        b->StreamMesh = 0;
        Vector(1.f, 1.0f, 1.0f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        b->StreamMesh = -1;
        Vector(.6f, .6f, .6f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_STATUE_OF_SAINT)
    {
        if (o->CurrentAction == MONSTER01_DIE || (WorldTime - o->InitialSceneTime) < 1000)
        {
            if (o->CurrentAction == MONSTER01_DIE)
            {
                o->Live = false;
            }

            PlayBuffer(SOUND_HIT_GATE2);
            b->RenderMeshEffect(0, MODEL_STONE_COFFIN);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
            Vector(0.3f, 0.3f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_BRIGHT | RENDER_METAL, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        }
        return true;
    }

    if (o->Type == MODEL_CASTLE_GATE && o->CurrentAction == MONSTER01_DIE)
    {
        o->Live = false;

        PlayBuffer(SOUND_HIT_GATE2);
        b->RenderMeshEffect(0, MODEL_GATE);
        return true;
    }
    return false;
}

bool TryMappedObjectStoneCoffin(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_STONE_COFFIN || o->Type == MODEL_STONE_COFFIN + 1)
    {
        if (o->SubType == 2 || o->SubType == 3)
        {
            if (o->SubType == 2)
            {
                Vector(0.1f, 0.3f, 0.6f, b->BodyLight);
            }
            else
            {
                Vector(0.1f, 0.6f, 0.3f, b->BodyLight);
            }
            b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
            Vector(0.3f, 0.3f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_BRIGHT | RENDER_METAL, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        }
        return true;
    }

    if (o->Type == MODEL_FLY_BIG_STONE1)
    {
        if (o->HiddenMesh == 99 && o->Visible)
        {
            o->HiddenMesh = -2;
            b->RenderMeshEffect(0, MODEL_BIG_STONE_PART1);
        }
        else
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            if (o->SubType <= 1)
            {
                Vector(1.0f, 0.2f, 0.1f, b->BodyLight);
                b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, 1.f, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
        }
        return true;
    }

    if (o->Type == MODEL_FLY_BIG_STONE2)
    {
        if (o->HiddenMesh == 99 && o->Visible)
        {
            o->HiddenMesh = -2;
            b->RenderMeshEffect(0, MODEL_BIG_STONE_PART2);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }
    return false;
}

bool TryMappedObjectBigStonePart1(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_BIG_STONE_PART1 || o->Type == MODEL_BIG_STONE_PART2)
    {
        if (o->SubType == 1)
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.0f, 0.2f, 0.1f, b->BodyLight);
            b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, 1.f, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
        }
        else if (o->SubType == 2 || o->SubType == 3)
        {
            Vector(0.5f, 1.0f, 0.3f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (o->Type == MODEL_WALL_PART1 || o->Type == MODEL_WALL_PART2)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_CHAOS_CASTLE_KNIGHT || o->Type == MODEL_CHAOS_CASTLE_ELF)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_COMBO && o->SubType == 1)
    {
        b->RenderBody(RENDER_TEXTURE | o->RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_CIRCLE_LIGHT && (o->SubType == 3 || o->SubType == 4))
    {
        Vector(0.1f, 0.1f, 10.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | o->RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }

    if (o->Type == MODEL_CIRCLE && (o->SubType == 2 || o->SubType == 3))
    {
        Vector(0.5f, 0.5f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_MAGIC_EMBLEM);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }
    return false;
}

bool TryMappedObjectMultiShot1(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_MULTI_SHOT1 || o->Type == MODEL_MULTI_SHOT2 || o->Type == MODEL_MULTI_SHOT3)
    {
        VectorCopy(o->Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_DESAIR)
    {
        Vector(1.f, 1.f, 1.f, o->Light);
        VectorCopy(o->Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_DARK_SCREAM)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_DARK_SCREAM_FIRE)
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, 1.f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_ARROW_SPARK)
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_CHROME5 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, 1.f,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_SKULL)
    {
        Vector(1.f, 0.6f, 0.3f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        vec3_t Light, p;

        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[2], p, o->EyeLeft, false);
        b->TransformPosition(BoneTransform[3], p, o->EyeRight, false);

        Vector(1.f, 0.f, 0.f, Light);
        CreateSprite(BITMAP_LIGHT, o->EyeLeft, 1.f, Light, o);
        CreateSprite(BITMAP_LIGHT, o->EyeRight, 1.f, Light, o);
        Vector(0.5f, 0.5f, 0.5f, Light);
        CreateSprite(BITMAP_SHINY + 1, o->EyeLeft, 0.5f, Light, o, (float)(rand() % 360));
        CreateSprite(BITMAP_SHINY + 1, o->EyeRight, 0.5f, Light, o, (float)(rand() % 360));
        return true;
    }
    return false;
}

bool TryMappedObjectWaves(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_WAVES)
    {
        if (o->SubType == 3)
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, -1, BITMAP_PINK_WAVE);
        else if (o->SubType == 4 || o->SubType == 5)
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, -1, BITMAP_PINK_WAVE);
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_PROTECTGUILD)
    {
        Vector(0.4f, 0.6f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_WEBZEN_MARK)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(1.f, 0.5f, 0.f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_MANA_RUNE && o->SubType == 0)
    {
        Vector(0.3f, 0.6f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_SKILL_JAVELIN)
    {
        Vector(1.f, 0.6f, 0.3f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 1);
        return true;
    }

    if (o->Type == MODEL_MAGIC_CAPSULE2 && o->SubType == 1)
    {
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME4, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 1);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TryMappedObjectArrowAutoload(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_ARROW_AUTOLOAD)
    {
        vec3_t Light, p1, p2;
        VectorCopy(o->Light, b->BodyLight);
        Vector(0.f, 0.f, 0.f, p1);
        Vector(1.0f, 0.8f, 0.3f, Light);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

        if (o->LifeTime > 15)
        {
            b->TransformPosition(BoneTransform[1], p1, p2);
            CreateParticleFpsChecked(BITMAP_LIGHT + 1, p2, o->Angle, Light, 5, 0.6f);
            b->TransformPosition(BoneTransform[3], p1, p2);
            CreateParticleFpsChecked(BITMAP_LIGHT + 1, p2, o->Angle, Light, 5, 0.8f);
        }
        return true;
    }

    if (o->Type == MODEL_INFINITY_ARROW)
    {
        vec3_t p1, p2;
        Vector(0.f, 0.f, 0.f, p1);

        for (int idx = 1; idx <= 9; ++idx)
        {
            if (idx == 5)
                continue;
            b->TransformPosition(BoneTransform[idx], p1, p2);
            CreateJointFpsChecked(BITMAP_FLARE + 1, p2, o->Position, o->Angle, 16, o, 20.f);
        }
        return true;
    }

    if (o->Type >= MODEL_INFINITY_ARROW && o->Type <= MODEL_INFINITY_ARROW4)
    {
        VectorCopy(o->Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_SHIELD_CRASH || o->Type == MODEL_SHIELD_CRASH2)
    {
        VectorCopy(o->Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_IRON_RIDER_ARROW)
    {
        VectorCopy(o->Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_BLADE_SKILL)
    {
        VectorCopy(o->Light, b->BodyLight);
        for (int abc = 0; abc < 3; abc++)
            b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TryMappedObjectKentaurosArrow(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_KENTAUROS_ARROW)
    {
        VectorCopy(o->Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_XMAS_EVENT_EARRING)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      -WorldTime * 0.0002f, o->BlendMeshTexCoordV, BITMAP_CHROME);
        vec3_t vPos, vRelativePos, vLight;
        Vector(1.f, 1.f, 1.f, vLight);
        Vector(18.f, 0.f, 6.f, vRelativePos);
        b->TransformPosition(BoneTransform[0], vRelativePos, vPos, true);
        float fLumi = (sinf(WorldTime * 0.004f) + 1.0f) * 0.05f;
        Vector(0.8f + fLumi, 0.8f + fLumi, 0.3f + fLumi, o->Light);
        CreateSprite(BITMAP_LIGHT, vPos, 0.4f, o->Light, o, 0.5f);
        if (rand_fps_check(15))
        {
            CreateParticle(BITMAP_SHINY, vPos, o->Angle, vLight, 5, 0.5f);
        }
        Vector(-18.f, 0.f, 6.f, vRelativePos);
        b->TransformPosition(BoneTransform[0], vRelativePos, vPos, true);
        CreateSprite(BITMAP_LIGHT, vPos, 0.4f, o->Light, o, 0.5f);
        if (rand_fps_check(15))
        {
            CreateParticle(BITMAP_SHINY, vPos, o->Angle, vLight, 5, 0.5f);
        }
        return true;
    }

    if (o->Type == MODEL_XMAS_EVENT_ICEHEART)
    {
        b->StreamMesh = 0;
        Vector(1.f, 0.4f, 0.4f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      -(int)WorldTime % 2000 * 0.0005f, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->StreamMesh = -1;
        return true;
    }

    if (o->Type == MODEL_ARROW_BEST_CROSSBOW)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_NEWYEARSDAY_EVENT_PIG)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(1.0f, 0.4f, 0.2f, b->BodyLight);
        b->RenderBody(RENDER_CHROME3 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(1.0f, 1.f, 1.f, b->BodyLight);
        return true;
    }
    return false;
}

bool TryMappedObjectFenrirThunder(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_FENRIR_THUNDER)
    {
        if (o->SubType == 1)
        {
            VectorCopy(o->Light, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (o->Type == MODEL_MAP_TORNADO)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        return true;
    }

    if (o->Type >= MODEL_SUMMONER_CASTING_EFFECT1 && o->Type <= MODEL_SUMMONER_CASTING_EFFECT4)
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, -1);
        return true;
    }

    if (o->Type == MODEL_SUMMONER_SUMMON_SAHAMUTT)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME7, o->Alpha, o->BlendMesh, o->Alpha, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        return true;
    }

    if (o->Type == MODEL_SUMMONER_SUMMON_NEIL)
    {
        MappedObjectDrawSummonerSummonNeil(o, b, Translate, Select, ExtraMon);
        return true;
    }

    if (o->Type >= MODEL_SUMMONER_SUMMON_NEIL_NIFE1 && o->Type <= MODEL_SUMMONER_SUMMON_NEIL_NIFE3)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        Vector(1.0f, 0.0f, 0.0f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->Alpha, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        return true;
    }

    if (o->Type >= MODEL_SUMMONER_SUMMON_NEIL_GROUND1 && o->Type <= MODEL_SUMMONER_SUMMON_NEIL_GROUND3)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->Alpha, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->Alpha, -WorldTime * 0.001f,
                      o->BlendMeshTexCoordV, -1);
        return true;
    }
    return false;
}

bool TryMappedObjectSummonerSummonLagul(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_SUMMONER_SUMMON_LAGUL)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->Alpha, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->Alpha, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        return true;
    }

    if (o->Type >= MODEL_EFFECT_BROKEN_ICE0 && o->Type <= MODEL_EFFECT_BROKEN_ICE3)
    {
        VectorCopy(o->Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_MOVE_TARGETPOSITION_EFFECT)
    {
        Vector(1.0f, 0.7f, 0.3f, b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        return true;
    }

    if (o->Type == MODEL_ARROW_DARKSTINGER)
    {
        b->BodyLight[0] = 0.7f;
        b->BodyLight[1] = 0.7f;
        b->BodyLight[2] = 0.9f;

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, 0, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        b->BodyLight[0] = 0.3f;
        b->BodyLight[1] = 0.4f;
        b->BodyLight[2] = 0.9f;
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->BodyLight[0] = 1.0f;
        b->BodyLight[1] = 1.0f;
        b->BodyLight[2] = 1.0f;
        return true;
    }

    if (o->Type == MODEL_FEATHER)
    {
        if (o->SubType == 2 || o->SubType == 3)
            b->RenderBody(RENDER_TEXTURE | RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        else
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, 0, o->Alpha, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_ARROW_GAMBLE)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->Alpha, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_DEMON)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        //b->RenderMesh(0, RENDER_TEXTURE|RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_DEMONWING_R);
        return true;
    }
    return false;
}

bool TryMappedObjectSpiritOfGuardian(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_SPIRIT_OF_GUARDIAN)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool DrawMapAndNpcObjectModel(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (TryMappedObjectSpecialmaterial(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectKalimaShop(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectTantallos(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectOrcArcher(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectPhantomKnight(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectNpcCherryblossom(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectStoneCoffin(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectBigStonePart1(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectMultiShot1(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectWaves(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectArrowAutoload(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectKentaurosArrow(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectFenrirThunder(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectSummonerSummonLagul(o, b, Translate, Select, ExtraMon))
        return true;
    if (TryMappedObjectSpiritOfGuardian(o, b, Translate, Select, ExtraMon))
        return true;
    return false;
}


}
