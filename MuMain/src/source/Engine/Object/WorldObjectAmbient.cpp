// Purpose: Map ambient events and visual attachments.
// Entry points: RenderObjectVisual.
// Collaborators: world simulation, mesh poses and effect emitters.
// Invariant: effect owners use stable object addresses.

#include "stdafx.h"
#include "Engine/Object/WorldObjectCostumeClock.h"
#include "Render/Effects/EffectStep.h"
#include "Engine/Object/PartMaterialPasses.h"
#include "Engine/Object/WorldObjectVisibility.h"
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


namespace
{
void RenderVisualLorencia(OBJECT* o, BMD* b, vec3_t p, vec3_t Position,
    vec3_t Light, float& Luminosity, float& Scale)
{
    switch (o->Type)
    {
        case MODEL_WATERSPOUT:
            o->BlendMeshLight     = 1.f;
            o->BlendMeshTexCoordV = -(int)WorldTime % 1000 * 0.001f;
            if (rand_fps_check(2))
            {
                Vector((float)(rand() % 32 - 16), -20.f, (float)(rand() % 32 - 16), p);
                b->TransformPosition(BoneTransform[1], p, Position);
                CreateParticle(BITMAP_SMOKE, Position, o->Angle, o->Light);
                Vector((float)(rand() % 32 - 16), -80.f, (float)(rand() % 32 - 16), p);
                b->TransformPosition(BoneTransform[4], p, Position);
                CreateParticle(BITMAP_SMOKE, Position, o->Angle, o->Light);
            }
            break;
        case MODEL_MERCHANT_ANIMAL01:
            Scale = Luminosity * 5.f;
            Vector(Luminosity * 0.6f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
            b->TransformPosition(BoneTransform[48], Position, p);
            CreateSprite(BITMAP_LIGHT, p, Scale, Light, o);
            b->TransformPosition(BoneTransform[57], Position, p);
            CreateSprite(BITMAP_LIGHT, p, Scale, Light, o);
            /*b->TransformPosition(BoneTransform[51],Position,p);
    CreateSprite(BITMAP_LIGHT,p,Scale,Light,o);
    b->TransformPosition(BoneTransform[54],Position,p);
    CreateSprite(BITMAP_LIGHT,p,Scale,Light,o);*/
            break;
    }
}

void RenderVisualDevias(OBJECT* o, BMD* b, vec3_t p, vec3_t Position,
    vec3_t Light, float& Luminosity, float& Rotation)
{
    switch (o->Type)
    {
        case 100:
            Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, Light);
            Rotation = (float)((int)(WorldTime * 0.1f) % 360);
            Vector(0.f, 0.f, 150.f, p);
            b->TransformPosition(BoneTransform[0], p, Position);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, 2.5f, Light, o, Rotation);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, 2.5f, Light, o, -Rotation);
            break;
        case 103:  //. Sleddog
            if (b->Actions && o->CurrentAction < b->NumActions
                && b->CurrentAnimationFrame == b->Actions[o->CurrentAction].NumAnimationKeys - 1)
            {
                if (rand_fps_check(32))
                    SetAction(o, 1);
                else
                    SetAction(o, 0);
            }
            break;
    }
}

void RenderVisualNoria(OBJECT* o, BMD* b, vec3_t p, vec3_t Position,
    vec3_t Light, float& Luminosity, float& Rotation)
{
    switch (o->Type)
    {
        case 9:
            Vector(Luminosity * 0.4f, Luminosity * 0.7f, Luminosity * 1.f, Light);
            b->TransformPosition(BoneTransform[1], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
            break;
        case 35:
            Vector(Luminosity * 0.4f, Luminosity * 0.7f, Luminosity * 1.f, Light);
            b->TransformPosition(BoneTransform[3], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
            break;
        case 1:
            Vector(Luminosity * 0.4f, Luminosity * 0.7f, Luminosity * 1.f, Light);
            b->TransformPosition(BoneTransform[2], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.5f, Light, o);
            b->TransformPosition(BoneTransform[4], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.5f, Light, o);
            b->TransformPosition(BoneTransform[6], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.5f, Light, o);
            break;
        case 17:
            Vector(Luminosity * 0.4f, Luminosity * 0.7f, Luminosity * 1.f, Light);
            b->TransformPosition(BoneTransform[4], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
            b->TransformPosition(BoneTransform[7], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
            b->TransformPosition(BoneTransform[10], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
            b->TransformPosition(BoneTransform[13], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
            break;
        case 39:
            Vector(Luminosity * 0.4f, Luminosity * 0.8f, Luminosity * 1.f, Light);
            Rotation = (float)((int)(WorldTime * 0.1f) % 360);
            b->TransformPosition(BoneTransform[57], p, Position);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, 1.f, Light, o, Rotation);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, 1.f, Light, o, -Rotation);

            Vector(1.f, 1.f, 1.f, Light);

            for (int i = 61; i <= 65; i++)
            {
                b->TransformPosition(BoneTransform[i], p, Position);
                CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
                if (rand_fps_check(32))
                {
                    CreateParticle(BITMAP_SHINY, Position, o->Angle, Light);
                    CreateParticle(BITMAP_SHINY, Position, o->Angle, Light, 1);
                }
            }
            b->TransformPosition(BoneTransform[58], p, Position);
            if (rand_fps_check(8))
            {
                vec3_t Angle;

                for (int i = 0; i < 8; i++)
                {
                    Vector((float)(rand() % 60 + 60), 90.f + 50.f, (float)(rand() % 30), Angle);
                    CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
                    CreateParticle(BITMAP_SPARK, Position, Angle, Light);
                }
            }
            break;
    }
}

void RenderVisualLostTower(OBJECT* o, BMD* b, vec3_t p, vec3_t Position,
    vec3_t Light, float& Luminosity, int& Bitmap, float& Rotation)
{
    switch (o->Type)
    {
        case 19:
        case 20:
            if (o->Type == 19)
            {
                Bitmap = BITMAP_MAGIC + 1;
                Vector(Luminosity * 1.f, Luminosity * 0.2f, Luminosity * 0.f, Light);
            }
            else
            {
                Bitmap = BITMAP_LIGHTNING + 1;
                Vector(Luminosity * 0.4f, Luminosity * 0.8f, Luminosity * 1.f, Light);
            }
            Rotation = (float)((int)(WorldTime * 0.1f) % 360);
            b->TransformPosition(BoneTransform[15], p, Position);
            CreateSprite(Bitmap, Position, 0.3f, Light, o, Rotation);
            CreateSprite(Bitmap, Position, 0.3f, Light, o, -Rotation);
            b->TransformPosition(BoneTransform[19], p, Position);
            CreateSprite(Bitmap, Position, 0.3f, Light, o, Rotation);
            CreateSprite(Bitmap, Position, 0.3f, Light, o, -Rotation);
            b->TransformPosition(BoneTransform[21], p, Position);
            CreateSprite(Bitmap, Position, 1.5f, Light, o, Rotation);
            CreateSprite(Bitmap, Position, 1.5f, Light, o, -Rotation);
            break;
        case 40:
            Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, Light);
            Rotation = (float)((int)(WorldTime * 0.1f) % 360);
            VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, 260.f, p);
            VectorAdd(Position, p, Position);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, 2.5f, Light, o, Rotation);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, 2.5f, Light, o, -Rotation);
            /*{
        //Vector(1.f,1.f,1.f,Light);
        Vector(0.f,0.f,1.f,Light);
        for ( int j = 0; j < 2; ++j)
        {
            for ( int i = 0; i < 3; ++i)
            {
                VectorCopy( o->Position, Position);
                Position[0] += ( float)( 2 * i - 2) / 2.f * 100.f + ( float)( rand() % 31 - 15);
                Position[1] += ( float)( 2 * j - 1) / 1.f * 70.f-80.f + ( float)( rand() % 31 - 15);
                VectorCopy( Position, p);
                p[2] += 300.f;
                CreateJoint(BITMAP_JOINT_LASER+1,Position,p,o->Angle,0,o,50.f);
            }
        }
    }*/
            break;
    }
}

void RenderVisualStadium(OBJECT* o, BMD* b, vec3_t p, vec3_t Position,
    vec3_t Light, float& Luminosity, float& Scale)
{
    switch (o->Type)
    {
        case 9:
            Scale = Luminosity * 5.f;
            Vector(Luminosity * 0.6f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
            b->TransformPosition(BoneTransform[1], Position, p);
            CreateSprite(BITMAP_LIGHT, p, Scale, Light, o);
            break;
    }
}

void RenderVisualTarkan(OBJECT* o, BMD* b, vec3_t p, vec3_t Position,
    vec3_t Light, float& Luminosity, float& Scale)
{
    switch (o->Type)
    {
        case 60:
            if (o->HiddenMesh != -2)
            {
                for (int i = 0; i < 20; ++i)
                {
                    CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 6, o->Scale);
                }
            }
            o->HiddenMesh = -2;
            break;

        case 63:
            Luminosity = (float)sinf((WorldTime + (o->Angle[2] * 5)) * 0.002f) * 0.3f + 0.7f;

            Scale = Luminosity * 1.5f;
            Vector(Luminosity / 1.7f, Luminosity, Luminosity, Light);
            b->TransformPosition(BoneTransform[2], p, Position);
            CreateSprite(BITMAP_IMPACT, Position, Scale, Light, o);
            break;

        case 64:
            Luminosity = (float)sinf((WorldTime + (o->Angle[2] * 5)) * 0.002f) * 0.3f + 0.7f;

            Scale = Luminosity * 1.5f;
            Vector(Luminosity, Luminosity * 0.32f, Luminosity * 0.32f, Light);
            b->TransformPosition(BoneTransform[2], p, Position);
            CreateSprite(BITMAP_IMPACT, Position, Scale, Light, o);
            break;

        case 70:
            o->HiddenMesh = -2;
            if (rand_fps_check(5))
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 7, o->Scale);
            break;

        case 76:
            o->HiddenMesh = -2;
            {
                bool Smoke = false;

                if (((int)WorldTime % 5000) > 4500)
                    Smoke = true;
                if (Smoke)
                    CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 4, o->Scale);
            }
            break;
        case 83:
            o->HiddenMesh = -2;
            {
                bool Smoke  = false;
                int  inter  = (int)o->Angle[2] * 10;
                int  timing = (int)WorldTime % 10000;

                if (timing > 3500 + inter && timing < 4000 + inter)
                    Smoke = true;
                if (Smoke)
                {
                    Vector(1.f, 1.f, 1.f, Light);

                    CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 8, o->Scale);
                    if (rand_fps_check(3))
                    {
                        Position[0] = o->Position[0] + (rand() % 128 - 64);
                        Position[1] = o->Position[1] + (rand() % 128 - 64);
                        Position[2] = o->Position[2];
                        CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, o->Light, 4,
                                                 o->Scale * 0.5f);
                        CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light);
                    }
                }
            }
            break;
    }
}

void RenderVisualDevilSquare(OBJECT* o, BMD* b, vec3_t p, vec3_t Position, vec3_t Light)
{
    switch (o->Type)
    {
        case 2:
            Vector(1.f, 1.f, 1.f, Light);
            Vector(-15.f, 0.f, 0.f, p);
            if (rand_fps_check(4))
            {
                b->TransformPosition(BoneTransform[23], p, Position);
                CreateParticle(BITMAP_RAIN_CIRCLE + 1, Position, o->Angle, Light);
            }
            if (rand_fps_check(4))
            {
                b->TransformPosition(BoneTransform[31], p, Position);
                CreateParticle(BITMAP_RAIN_CIRCLE + 1, Position, o->Angle, Light);
            }
            Vector(-15.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[23], p, Position);
            CreateParticleFpsChecked(BITMAP_RAIN_CIRCLE + 1, Position, o->Angle, Light);
            break;
    }
}

void RenderVisualIcarus(OBJECT* o, BMD* b, vec3_t p, vec3_t Position, vec3_t Light)
{
    if (o->Type >= 0 && o->Type <= 5)
    {
        constexpr int fullCloudCount = 20;
        constexpr int halfCloudCount = 10;
        if (o->HiddenMesh != -2)
        {
            vec3_t darkCloudLight = {0.1f, 0.1f, 0.1f};
            const int count = o->Type <= 2 ? fullCloudCount : halfCloudCount;
            for (int i = 0; i < count; ++i)
                CreateParticleFpsChecked(BITMAP_CLOUD, o->Position, o->Angle, darkCloudLight, o->Type, o->Scale, o);
        }
        o->HiddenMesh = -2;
        return;
    }
    switch (o->Type)
    {
        case 10: {
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[3], p, Position);

            Vector(1.f, 1.f, 1.f, Light);
            CreateParticleFpsChecked(BITMAP_LIGHT, Position, o->Angle, Light, 0, 1.f);
        }
        case 6:
        case 7:
        case 8:
        case 9:
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
            //            o->BlendMeshLight = sinf(WorldTime*0.002f)*1.f;
            //            o->BlendMesh = -2;
            //            o->HiddenMesh= -99;
            break;
    }
}

void RenderVisualBloodCastle(OBJECT* o, BMD* b, vec3_t p, vec3_t Position, vec3_t Light, float& Luminosity)
{
    switch (o->Type)
    {
        case 11: {
            wchar_t indexLight[7] = {1, 2, 4, 6, 9, 10, 11};

            Luminosity = sinf((o->Angle[2] * 20 + WorldTime) * 0.001f) * 0.5f + 0.5f;
            Vector(Luminosity * 1.f, Luminosity * 0.5f, 0.f, Light);

            for (int i = 0; i < 7; ++i)
            {
                Vector(0.f, 0.f, 2.f, p);
                b->TransformPosition(BoneTransform[indexLight[i]], p, Position);
                CreateSprite(BITMAP_LIGHT, Position, 0.5f, Light, o);
            }
        }
        break;
        case 13:
            Luminosity = sinf(WorldTime * 0.001f) * 0.3f + 0.7f;
            Vector(Luminosity, Luminosity, Luminosity, Light);
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[3], p, Position);
            CreateSprite(BITMAP_FLARE, Position, Luminosity + 0.5f, Light, o);
            break;
        case 37:
            Vector(1.f, 1.f, 1.f, Light);
            if (WorldObject::AdvanceSmokeTimer(o->Timer, 2, rand_fps_check(2)))
                {
                    CreateParticle(BITMAP_ADV_SMOKE + 1, o->Position, o->Angle, Light);
                    CreateParticle(BITMAP_ADV_SMOKE, o->Position, o->Angle, Light, 0);
                }
            if (WorldObject::AdvanceSmokeTimer(o->Timer, 0, rand_fps_check(2)))
                {
                    CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 6);
                    CreateParticle(BITMAP_ADV_SMOKE, o->Position, o->Angle, Light, 1);

                    Vector(1.f, 0.8f, 0.8f, Light);
                    CreateParticle(BITMAP_FLARE, o->Position, o->Angle, Light, 4, 0.19f, NULL);
                }
            break;
    }
}

void RenderVisualLoginScene(OBJECT* o, vec3_t Position, vec3_t Light)
{
    switch (o->Type)
    {
        case 84:
            if (rand_fps_check(5))
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 10, o->Scale, o);
            break;
        case 90:
        case 86:
            break;
        case 89: {
            int iTimeCheck = (int)WorldTime % 8000;

            if (iTimeCheck >= 7950)
            {
                Vector(o->Position[0] + (rand() % 2048 - 1024) * FPS_ANIMATION_FACTOR,
                       o->Position[1] + (rand() % 2048 - 1024) * FPS_ANIMATION_FACTOR,
                       o->Position[2] + (3000 + rand() % 600) * FPS_ANIMATION_FACTOR, Position);
                CreateEffectFpsChecked(MODEL_FIRE, Position, o->Angle, o->Light, 9);
            }
        }
        break;
    }
}

void RenderVisualExpansionMaps(OBJECT* o, BMD* b)
{
    if (RenderChaosCastleVisual(o, b))
        return;
    if (RenderHellasVisual(o, b))
        return;
    if (battleCastle::RenderBattleCastleVisual(o, b))
        return;
    if (M31HuntingGround::RenderHuntingGroundObjectVisual(o, b))
        return;
    if (M34CryingWolf2nd::RenderCryingWolf2ndObjectVisual(o, b))
        return;
    if (M33Aida::RenderAidaObjectVisual(o, b))
        return;
    if (M34CryWolf1st::RenderCryWolf1stObjectVisual(o, b))
        return;
    if (M37Kanturu1st::RenderKanturu1stObjectVisual(o, b))
        return;
    if (M38Kanturu2nd::Render_Kanturu2nd_ObjectVisual(o, b))
        return;
    if (M39Kanturu3rd::RenderKanturu3rdObjectVisual(o, b))
        return;
    if (SEASON3A::CGM3rdChangeUp::Instance().RenderObjectVisual(o, b))
        return;
    if (g_CursedTemple->RenderObjectVisual(o, b))
        return;
    if (SEASON3B::GMNewTown::RenderObjectVisual(o, b))
        return;
    if (SEASON3C::GMSwampOfQuiet::RenderObjectVisual(o, b))
        return;
    if (TheMapProcess().RenderObjectVisual(o, b) == true)
        return;
}
} // namespace

static void EmitWorldAmbient(OBJECT* o)
{
    BMD*   b = &Models[o->Type];
    vec3_t p{}, Position{}, Light{1.f, 1.f, 1.f};
    float  Luminosity = (float)(rand() % 30 + 70) * 0.01f;
    int    Bitmap;
    float  Scale;
    float  Rotation;
    Vector(0.f, 0.f, 0.f, p);

    switch (gMapManager.WorldActive)
    {
        case WD_0LORENCIA:
            RenderVisualLorencia(o, b, p, Position, Light, Luminosity, Scale);
            return;
        case WD_2DEVIAS:
            RenderVisualDevias(o, b, p, Position, Light, Luminosity, Rotation);
            return;
        case WD_3NORIA:
            RenderVisualNoria(o, b, p, Position, Light, Luminosity, Rotation);
            return;
        case WD_4LOSTTOWER:
            RenderVisualLostTower(o, b, p, Position, Light, Luminosity, Bitmap, Rotation);
            return;
        case WD_6STADIUM:
            RenderVisualStadium(o, b, p, Position, Light, Luminosity, Scale);
            return;
        case WD_8TARKAN:
            RenderVisualTarkan(o, b, p, Position, Light, Luminosity, Scale);
            return;
        case WD_9DEVILSQUARE:
            RenderVisualDevilSquare(o, b, p, Position, Light);
            return;
        case WD_10HEAVEN:
            RenderVisualIcarus(o, b, p, Position, Light);
            return;
        case WD_11BLOODCASTLE1:
        case WD_11BLOODCASTLE1 + 1:
        case WD_11BLOODCASTLE1 + 2:
        case WD_11BLOODCASTLE1 + 3:
        case WD_11BLOODCASTLE1 + 4:
        case WD_11BLOODCASTLE1 + 5:
        case WD_11BLOODCASTLE1 + 6:
        case WD_52BLOODCASTLE_MASTER_LEVEL:
            RenderVisualBloodCastle(o, b, p, Position, Light, Luminosity);
            return;
        case WD_55LOGINSCENE:
            RenderVisualLoginScene(o, Position, Light);
            return;
        default:
            RenderVisualExpansionMaps(o, b);
            return;
    }
}



namespace
{
bool IsExpansionMeshRecipe(int type)
{
    if (M33Aida::IsInAida())
        return type == 41 || type == 65 || type == 66 || type == 77 || type == 78;
    if (M37Kanturu1st::IsKanturu1st() || IsDoppelGanger4())
        return type == 85 || type == 96;
    return false;
}

bool HasLegacyEmitter(int world, int type)
{
    if ((world >= WD_11BLOODCASTLE1 && world < WD_11BLOODCASTLE1 + 7) || world == WD_52BLOODCASTLE_MASTER_LEVEL)
        return type == 11 || type == 13 || type == 37;
    switch (world)
    {
        case WD_0LORENCIA: return type == MODEL_WATERSPOUT || type == MODEL_MERCHANT_ANIMAL01;
        case WD_2DEVIAS: return type == 100 || type == 103;
        case WD_3NORIA: return type == 1 || type == 9 || type == 17 || type == 35 || type == 39;
        case WD_4LOSTTOWER: return type == 19 || type == 20 || type == 40;
        case WD_6STADIUM: return type == 9;
        case WD_8TARKAN: return type == 60 || type == 63 || type == 64 || type == 70 || type == 76 || type == 83;
        case WD_9DEVILSQUARE: return type == 2;
        case WD_10HEAVEN: return type >= 0 && type <= 15;
        case WD_55LOGINSCENE: return type == 84 || type == 86 || type == 89 || type == 90;
        default: return true; // Expansion map hooks own their type catalogs.
    }
}

void TickAmbientObject(OBJECT& object)
{
    if (!Models || object.Type < 0 || object.Type >= MAX_MODELS || !WorldObject::AmbientVisible(object))
        return;
    if (object.Alpha < 0.01f || IsExpansionMeshRecipe(object.Type)
        || !HasLegacyEmitter(gMapManager.WorldActive, object.Type))
        return;
    BMD& model = Models[object.Type];
    if (model.NumBones < 0 || model.NumBones > MAX_BONES)
        return;
    model.CurrentAction = object.CurrentAction;
    model.BodyScale = object.Scale;
    VectorCopy(object.Position, model.BodyOrigin);
    if (model.NumBones > 0)
        model.Animation(BoneTransform, object.AnimationFrame, object.PriorAnimationFrame, object.PriorAction,
                        object.Angle, object.HeadAngle, false, true);
    TickExpansionProp(&object, &model);
    EmitWorldAmbient(&object);
}

void TickCostumes()
{
    static std::array<WorldObject::FrameCursor, MAX_CHARACTERS_CLIENT> cursors;
    if (!CharactersClient || !Models)
        return;
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        auto& actor = CharactersClient[i];
        auto& o = actor.Object;
        if (!o.Live || o.Type != MODEL_PLAYER || o.SubType < 0 || o.SubType >= MAX_MODELS)
        {
            cursors[i].Reset();
            continue;
        }
        int prior = static_cast<int>(o.AnimationFrame);
        if (o.SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
            prior = cursors[i].Observe(actor.Key, o.CurrentAction, prior, gMapManager.WorldActive, SceneFlag,
                                       Render::Effects::Step::mapGeneration);
        else
            cursors[i].Reset();
        PartMaterial::AdvanceCostume(&Models[o.SubType], &o, prior);
    }
}

void TickWorldAmbient()
{
    const bool hasSpecial = WorldObject::HasSpecialOpaquePass();
    for (auto& block : ObjectBlock)
        if (block.Head && (block.Visible || hasSpecial))
            WorldObject::VisitLive(block, TickAmbientObject);
    TickCostumes();
}

void StepCharacterCloths(CHARACTER& actor)
{
    OBJECT& o = actor.Object;
    if (o.Live)
    {
        PartMaterial::StepActorCostumeCloth(&o);
        PartMaterial::StepFredObjectCloth(&o);
    }
    for (auto& part : actor.BodyPart)
    {
        if (!o.Live && !part.m_pCloth[0] && !part.m_pCloth[1])
            continue;
        BMD* model = (Models && part.Type >= 0 && part.Type < MAX_MODELS) ? &Models[part.Type] : nullptr;
        PartMaterial::StepEquipmentPartCloth(&part, &o, model, part.Type);
    }
}

void StepAllWorldAndCharacterCloths()
{
    for (auto& block : ObjectBlock)
    {
        if (!block.Head)
            continue;
        WorldObject::VisitLive(block, [](OBJECT& object) {
            if (object.Type == MODEL_FRED)
                PartMaterial::StepFredObjectCloth(&object);
        });
    }
    if (CharactersClient)
    {
        for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
            StepCharacterCloths(CharactersClient[i]);
    }
    StepCharacterCloths(CharacterView);
}
}

void RunWorldAmbient()
{
    static Render::Effects::Step::Pass ambient;
    Render::Effects::Step::Run(ambient, FPS_ANIMATION_FACTOR, WorldTime, gMapManager.WorldActive, SceneFlag,
                               TickWorldAmbient);
    StepAllWorldAndCharacterCloths();
}

void DrawWorldAmbientMesh(OBJECT* o)
{
    BMD* b = &Models[o->Type];
    if (IsExpansionMeshRecipe(o->Type))
    {
        RenderVisualExpansionMaps(o, b);
        return;
    }
    if (gMapManager.WorldActive != WD_2DEVIAS)
        return;
#if defined(DEVIAS_XMAS_EVENT2007) || defined(DEVIAS_XMAS_EVENT)
    switch (o->Type)
    {
#ifdef DEVIAS_XMAS_EVENT2007
        case 110: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.f, 1.0f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
        break;
#endif  // DEVIAS_XMAS_EVENT2007
#ifdef DEVIAS_XMAS_EVENT
        case 105: {
            Vector(1.f, 1.0f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
        break;
        case 106: {
            Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
            b->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME8);
        }
        break;
#endif  //DEVIAS_XMAS_EVENT

        default: break;
    }
#else
    (void)b;
#endif
}
