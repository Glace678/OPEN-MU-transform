// Purpose: Map motion, action objects and ambient simulation.
// Entry points: MoveObjects and MoveObject.
// Collaborators: frame scaling, camera and map events.
// Invariant: simulation state advances only on updates.

#include "stdafx.h"
#include "Engine/Object/WorldObjectFrameState.h"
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


static int                                  g_iThunderTime          = 0;
int                                         g_iActionObjectType     = -1;
int                                         g_iActionWorld          = -1;
int                                         g_iActionTime           = -1;
float                                       g_fActionObjectVelocity = -1;


void ClearActionObject()
{
    g_iActionObjectType     = -1;
    g_iActionWorld          = -1;
    g_iActionTime           = -1;
    g_fActionObjectVelocity = -1;
    WorldObject::actionTicks.Reset();
}

void SetActionObject(int iWorld, int iType, int iLifeTime, int iVel)
{
    g_iActionWorld          = iWorld;
    g_iActionObjectType     = iType;
    g_iActionTime           = iLifeTime;
    g_fActionObjectVelocity = (float)iVel;
    WorldObject::actionTicks.Reset();
}

namespace
{
void EmitGateImpactSmoke(OBJECT& object)
{
    vec3_t position;
    VectorCopy(object.Position, position);
    constexpr int particleCount = 10;
    for (int i = 0; i < particleCount; ++i)
    {
        position[0] = object.Position[0] + (rand() % 300 - 150.f);
        position[1] = object.Position[1] - (rand() % 20 + 600.f);
        CreateParticleFpsChecked(BITMAP_SMOKE + 1, position, object.Angle, object.Light);
    }
}
}

void ActionObject(OBJECT* object)
{
    if (g_iActionWorld < 0 || g_iActionObjectType < 0 || g_iActionTime < 0 ||
        gMapManager.WorldActive != g_iActionWorld || MoveChaosCastleAllObject(object))
        return;

    if (object->Type == 9 || object->Type == 10)
    {
        if (g_iActionTime == 0)
        {
            object->HiddenMesh = -1;
            object->PKKey = 4;
        }
        return;
    }
    if (object->Type != g_iActionObjectType)
        return;

    if (g_iActionTime == 20)
    {
        object->Angle[0] = 35.f;
        object->HiddenMesh = -1;
        PlayBuffer(SOUND_DOWN_GATE);
    }
    if (g_iActionTime < 0)
        return;

    object->Angle[0] += g_fActionObjectVelocity;
    g_fActionObjectVelocity += 1.5f;
    if (object->Angle[0] >= 90.f)
    {
        object->Angle[0] -= g_iActionTime;
        g_fActionObjectVelocity = 2.f;
        if (object->Angle[0] == 80.f)
            EmitGateImpactSmoke(*object);
    }
    if (g_iActionTime == 0)
    {
        object->HiddenMesh = -2;
        object->Angle[0] = 90.f;
        ClearActionObject();
        AddTerrainAttributeRange(13, 70, 3, 6, TW_NOGROUND, false);
    }
}

int GetLoginCameraCount();
int GetLoginCameraWalkCut();

namespace
{
void MoveVisualLorencia(OBJECT* o, vec3_t p, vec3_t Light, float& Luminosity)
{
    switch (o->Type)
    {
        case MODEL_HOUSE01 + 3:
        case MODEL_HOUSE01 + 4:
            o->BlendMeshTexCoordV = -(int)WorldTime % 1000 * 0.001f;
            break;
        case MODEL_HOUSE01 + 2:
        case MODEL_HOUSE_WALL01 + 1:
            o->BlendMeshLight = (float)(rand() % 4 + 4) * 0.1f;
            break;
        case MODEL_LIGHT01:
            CreateFire(0, o, 0.f, 0.f, 0.f);
            o->HiddenMesh = -2;
            break;
        case MODEL_LIGHT01 + 1:
            CreateFire(1, o, 0.f, 0.f, 0.f);
            o->HiddenMesh = -2;
            break;
        case MODEL_LIGHT01 + 2:
            CreateFire(2, o, 0.f, 0.f, 0.f);
            o->HiddenMesh = -2;
            break;
        case MODEL_BRIDGE:
            CreateFire(0, o, 90.f, -200.f, 30.f);
            CreateFire(0, o, 90.f, 200.f, 30.f);
            break;
        case MODEL_DUNGEON_GATE:
            CreateFire(0, o, -150.f, -150.f, 140.f);
            CreateFire(0, o, 150.f, -150.f, 140.f);
            break;
        case MODEL_FIRE_LIGHT01:
            CreateFire(0, o, 0.f, 0.f, 200.f);
            break;
        case MODEL_FIRE_LIGHT01 + 1:
            CreateFire(0, o, 0.f, -30.f, 60.f);
            break;
        case MODEL_STREET_LIGHT:
            Luminosity = (float)(rand() % 2 + 6) * 0.1f;
            Vector(Luminosity, Luminosity * 0.8f, Luminosity * 0.6f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
            break;
        case MODEL_BONFIRE:
            CreateFire(0, o, 0.f, 0.f, 60.f);
            o->BlendMeshLight = (float)(rand() % 6 + 4) * 0.1f;
            //CreateBonfire(o->Position,o->Angle);
            break;

        case MODEL_CANDLE:
            Luminosity = (float)(rand() % 4 + 3) * 0.1f;
            Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
            break;

        case MODEL_SIGN01 + 1:
            Vector(50.f, -10.f, 120.f, p);

            break;

    }
}

void MoveVisualDungeon(OBJECT* o)
{
    switch (o->Type)
    {
        case 52:
            if (rand_fps_check(3))
                CreateEffect(MODEL_DUNGEON_STONE01, o->Position, o->Angle, o->Light);
            //CreateEffect(MODEL_STONE1,o->Position,o->Angle,o->Light);
            o->HiddenMesh = -2;
            break;
        case 22:
        case 23:
        case 24:
            Models[o->Type].StreamMesh = 1;
            o->BlendMeshTexCoordV      = -(float)((int)WorldTime % 1000) * 0.001f;
            break;
        case 41:
            CreateFire(0, o, 0.f, -30.f, 240.f);
            break;
        case 42:
            CreateFire(0, o, 0.f, 0.f, 190.f);
            break;
        case 39:
        case 40:
        case 51:
            o->HiddenMesh = -2;
            break;
    }
}

void MoveDeviasDoor(OBJECT* o)
{
    if (EditFlag != EDIT_NONE)
        return;
    float dx       = Hero->Object.Position[0] - o->HeadTargetAngle[0];
    float dy       = Hero->Object.Position[1] - o->HeadTargetAngle[1];
    float Distance = sqrtf(dx * dx + dy * dy);
    if (!(Distance < 200.f))
    {
        o->Angle[2] = TurnAngle2(o->Angle[2], o->HeadAngle[2], 10.f);
        o->Position[0] += (o->HeadTargetAngle[0] - o->Position[0]) * 0.2f;
        o->Position[1] += (o->HeadTargetAngle[1] - o->Position[1]) * 0.2f;
        return;
    }
    if (o->Type == 86)
    {
        if (o->Angle[2] == 90.f)
            o->Position[1] = o->HeadTargetAngle[1] + (200.f - Distance) * 2.f;
        if (o->Angle[2] == 270.f)
            o->Position[1] = o->HeadTargetAngle[1] - (200.f - Distance) * 2.f;
        if (o->Angle[2] == 0.f)
            o->Position[0] = o->HeadTargetAngle[0] + (200.f - Distance) * 2.f;
        if (o->Angle[2] == 180.f)
            o->Position[0] = o->HeadTargetAngle[0] - (200.f - Distance) * 2.f;
        PlayBuffer(SOUND_DOOR02);
    }
    else
    {
        if (o->HeadAngle[2] == 90.f)
            o->Angle[2] = 30.f - (200.f - Distance) * 0.5f;
        if (o->HeadAngle[2] == 270.f)
            o->Angle[2] = 330.f + (200.f - Distance) * 0.5f;
        if (o->HeadAngle[2] == 0.f)
            o->Angle[2] = 300.f - (200.f - Distance) * 0.5f;
        if (o->HeadAngle[2] == 180.f)
            o->Angle[2] = 240.f + (200.f - Distance) * 0.5f;
        PlayBuffer(SOUND_DOOR01);
    }
}

void MoveVisualDevias(OBJECT* o)
{
    switch (o->Type)
    {
        case 78:
            o->BlendMeshLight = (float)(rand() % 4 + 4) * 0.1f;
            break;
        case 30: {
            vec3_t Position;
            Position[0] = o->Position[0];
            Position[1] = o->Position[1];
            Position[2] = o->Position[2] + 160.f;
            CreateParticleFpsChecked(BITMAP_TRUE_FIRE, Position, o->Angle, o->Light, 0, o->Scale);
            CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, o->Light, 21,
                                     0.5f + ((rand() % 9) * 0.1f));
        }
        break;
        case 66:
            CreateFire(0, o, 0.f, 0.f, 50.f);
            break;
        case 86:
        case 20:
        case 65:
        case 88:
            MoveDeviasDoor(o);
            break;
    }
}

void MoveVisualNoria(OBJECT* o, vec3_t Light)
{
    switch (o->Type)
    {
        case MODEL_WARP:
            vec3_t Position;
            Vector(o->Position[0], o->Position[1] - 50.f, o->Position[2] + 350.f, Position);
            Vector(0.5f, 0.5f, 0.5f, Light);
            CreateParticleFpsChecked(BITMAP_SPARK + 1, Position, o->Angle, Light, 9, 1.4f);
            break;
        case 18:
            o->BlendMeshTexCoordV = (int)WorldTime % 1000 * 0.001f;
            break;
        case 39:
            o->BlendMesh = 1;
            break;
        case 41:
            o->BlendMesh          = 0;
            o->BlendMeshTexCoordV = (int)WorldTime % 2000 * 0.0005f;
            break;
        case 42:
            Models[o->Type].StreamMesh = 0;
            o->BlendMeshTexCoordU      = -(float)((int)WorldTime % 500) * 0.002f;
            break;
        case 43:
            Models[o->Type].StreamMesh = 0;
            o->BlendMeshTexCoordU      = (float)((int)WorldTime % 500) * 0.002f;
            break;
    }
}

void MoveVisualLostTower(OBJECT* o, BMD* b, vec3_t p, vec3_t Light)
{
    switch (o->Type)
    {
        case 38:
        case 39:
            CheckSkull(o);
            break;
        case 3:
        case 4:
            o->BlendMeshTexCoordU = -(int)WorldTime % 1000 * 0.001f;
            break;
        case 19:
        case 20:
            o->BlendMesh          = 4;
            o->BlendMeshTexCoordU = -(int)WorldTime % 1000 * 0.001f;
            break;
        case 18:
            o->BlendMesh = 1;
            break;
        case 23:
            o->BlendMesh = 1;
            //b->TransformPosition(BoneTransform[1],p,Position);
            //CreateSprite(BITMAP_LIGHT,Position,2.f,Light,o);
            break;
        case 24:
            o->HiddenMesh = -2;
            if (rand_fps_check(64))
                CreateEffect(BITMAP_FLAME, o->Position, o->Angle, o->Light);
            //o->BlendMeshTexCoordV = (int)WorldTime%1000 * 0.001f;
            break;
        case 25:
            o->HiddenMesh = -2;
            break;
    }
}

void MoveVisualExile(OBJECT* o)
{
    switch (o->Type)
    {
        case 2:
            o->BlendMesh = 0;
            break;
        case 3:
            o->BlendMesh      = 0;
            o->BlendMeshLight = (float)(rand() % 4 + 6) * 0.1f;
            break;
    }
}

void MoveVisualStadium(OBJECT* o)
{
    switch (o->Type)
    {
        case 21:
            o->BlendMesh          = 3;
            o->BlendMeshTexCoordV = -(int)WorldTime % 1000 * 0.001f;
            break;
        case 38:
            o->HiddenMesh = -2;
            break;
    }
}

void MoveVisualAtlans(OBJECT* o)
{
    switch (o->Type)
    {
        case 22:
            o->HiddenMesh = -2;
            o->Timer += 0.1f * FPS_ANIMATION_FACTOR;
            if (o->Timer > 10.f)
                o->Timer = 0.f;
            if (o->Timer > 5.f)
                CreateParticleFpsChecked(BITMAP_BUBBLE, o->Position, o->Angle, o->Light);
            break;
        case 23:
            o->BlendMesh = 0;
            //o->BlendMeshLight = o->Light[1]+1.f;
            o->BlendMeshLight = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
            break;
        case 32:
        case 34:
            o->BlendMesh      = 1;
            o->BlendMeshLight = sinf(WorldTime * 0.004f) * 0.5f + 0.5f;
            break;
        case 38:
            o->BlendMesh = 0;
            //o->BlendMeshLight = sinf(WorldTime*0.004f)*0.3f+0.7f;
            break;
        case 40:
            o->BlendMesh      = 0;
            o->BlendMeshLight = sinf(WorldTime * 0.004f) * 0.3f + 0.5f;
            o->Velocity       = 0.05f;
            break;
    }
}

void MoveVisualTarkan(OBJECT* o, vec3_t Light, float& Luminosity)
{
    switch (o->Type)
    {
        case 2:
            o->BlendMesh          = 0;
            o->BlendMeshTexCoordU = -(int)WorldTime % 1000 * 0.001f;
            break;

        case 4: {
            float sine            = (float)sinf(WorldTime * 0.002f) * 0.35f + 0.65f;
            o->BlendMesh          = 0;
            o->BlendMeshLight     = sine;
            o->BlendMeshTexCoordV = -(int)WorldTime % 10000 * 0.0001f;

            Luminosity = sine;
            Vector(Luminosity, Luminosity, Luminosity, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
        }
        break;

        case 7: {
            float sine = (float)sinf((WorldTime + (o->Angle[2] * 100)) * 0.002f) * 0.35f + 0.65f;

            o->BlendMesh      = 0;
            o->BlendMeshLight = sine;

            Luminosity = sine;
            Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
        }
        break;


        case 11:
        case 13:
        case 73:
        case 75:
        case 79:
            o->BlendMeshTexCoordV = -(int)WorldTime % 10000 * 0.0002f;
            break;

        case 12:
            o->BlendMeshTexCoordU = -(int)WorldTime % 50000 * 0.00005f;
            o->BlendMeshTexCoordV = -(int)WorldTime % 50000 * 0.00005f;
            break;


        case 61:
        case 65:
        case 66:
            o->BlendMesh          = 1;
            o->BlendMeshTexCoordV = -(int)WorldTime % 1000 * 0.001f;

            Luminosity = (float)sinf(WorldTime * 0.002f) * 0.35f + 0.65f;
            Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
            break;

        case 63:
        case 64:
            o->HiddenMesh = -2;
            break;

        case 72:
            o->BlendMesh          = 0;
            o->BlendMeshTexCoordV = -(int)WorldTime % 10000 * 0.0002f;
            break;




        case 82:
            o->BlendMesh = 0;
            Vector(1.0f, 1.0f, 1.0f, o->Light);
            break;
    }
}

void MoveVisualBloodCastle(OBJECT* o)
{
    switch (o->Type)
    {
        case 9:
        case 10:
            if (o->PKKey != 4)
                o->HiddenMesh = -2;
            break;
    }
}

void MoveVisualLoginScene(OBJECT* o)
{
    switch (o->Type)
    {
        case 84:
        case 85:
        case 87:
        case 89:
            o->HiddenMesh = -2;
            break;
        case 90:
        case 86:
            if (o->Type == 90)
            {
                o->Alpha = 1.0f;
                Vector(1.0f, 1.0f, 1.0f, o->Light);
                o->Angle[2] -= 0.23f * FPS_ANIMATION_FACTOR;
            }
            else
            {
                o->Alpha = 0.2f;
                o->Angle[2] -= 0.6f * FPS_ANIMATION_FACTOR;
                Vector(1.0f, 0.0f, 0.0f, o->Light);
            }

            float fTemp1 = sinf(WorldTime * 0.001f) * 0.2 + 0.6f;
            o->BlendMesh = -2;
            break;
    }
}

void MoveVisualExpansionMaps(OBJECT* o)
{
    if (MoveHellasVisual(o) == true)
        return;
    if (battleCastle::MoveBattleCastleVisual(o) == true)
        return;
    if (M31HuntingGround::MoveHuntingGroundObject(o))
        return;
    if (M34CryingWolf2nd::MoveCryingWolf2ndObject(o))
        return;
    if (M33Aida::MoveAidaObject(o))
        return;
    if (M34CryWolf1st::MoveCryWolf1stObject(o))
        return;
    if (M37Kanturu1st::MoveKanturu1stObject(o))
        return;
    if (M38Kanturu2nd::Move_Kanturu2nd_Object(o))
        return;
    if (M39Kanturu3rd::MoveKanturu3rdObject(o))
        return;
    if (SEASON3A::CGM3rdChangeUp::Instance().MoveObject(o))
        return;
    if (g_CursedTemple->MoveObject(o))
        return;
    if (SEASON3B::GMNewTown::MoveObject(o))
        return;
    if (SEASON3C::GMSwampOfQuiet::MoveObject(o))
        return;
    if (TheMapProcess().MoveObject(o))
        return;
}
} // namespace

namespace
{
void UpdateMapAmbientAndFades(OBJECT* o)
{
    if (gMapManager.WorldActive == 9)
    {
        if ((int)WorldTime % 4000 < 1000)
            if (rand_fps_check(100))
            {
                float  Luminosity = (float)(rand() % 12 + 4) * 0.1f;
                vec3_t Light;
                Vector(Luminosity * 0.2f, Luminosity * 0.3f, Luminosity * 0.5f, Light);
                AddTerrainLight(Hero->Object.Position[0] + rand() % 1200 - 600,
                                Hero->Object.Position[1] + rand() % 1200 - 600, Light, 12, PrimaryTerrainLight);
                //PlayBuffer(SOUND_THUNDER01);
            }
        PlayBuffer(SOUND_RAIN01, NULL, true);
    }
    if (gMapManager.WorldActive == 0)
    {
        if (o->Type == MODEL_HOUSE_WALL01 + 4 || o->Type == MODEL_HOUSE_WALL01 + 5)
        {
            if (HeroTile == 4)
                o->AlphaTarget = 0.f;
            else
                o->AlphaTarget = 1.f;
        }
#ifdef _PVP_MURDERER_HERO_ITEM
        else if (o->Type == MODEL_MURDERER_DOG)
        {
            if (o->PriorAnimationFrame > o->AnimationFrame)
            {
                if (rand_fps_check(10) && o->CurrentAction != MONSTER01_STOP2)
                    o->CurrentAction = MONSTER01_STOP2;
                else
                    o->CurrentAction = MONSTER01_STOP1;
            }
        }
#endif  // _PVP_MURDERER_HERO_ITEM
    }
    if (gMapManager.WorldActive == 2)
    {
        if (o->Type == 81 || o->Type == 82 || o->Type == 96 || o->Type == 98 || o->Type == 99)
        {
            if (HeroTile == 3 || HeroTile >= 10)
                o->AlphaTarget = 0.f;
            else
                o->AlphaTarget = 1.f;
        }
    }
}

void AdvanceWorldObjectAnimation(OBJECT* o, BMD* b)
{
    b->CurrentAction = o->CurrentAction;

    float fSpeed = o->Velocity;
    if (gMapManager.WorldActive == WD_8TARKAN)
    {
        switch (o->Type)
        {
            case 8:
                // Constant 4x rate; PlayAnimation applies the frame factor itself.
                fSpeed *= 4.0f;
                break;
        }
    }
    else if (IsIceCity() && (o->Type == 16 || o->Type == 17 || o->Type == 68))
    {
        if (b->Actions != nullptr && o->CurrentAction >= 0 && o->CurrentAction < b->NumActions)
        {
            fSpeed = b->Actions[o->CurrentAction].PlaySpeed;
        }
    }
#ifdef ASG_ADD_MAP_KARUTAN
    else if (IsKarutanMap() && (o->Type == 66 || o->Type == 107))
    {
        if (b->Actions != nullptr && o->CurrentAction >= 0 && o->CurrentAction < b->NumActions)
        {
            fSpeed = b->Actions[o->CurrentAction].PlaySpeed;
        }
    }
#endif  // ASG_ADD_MAP_KARUTAN

    b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, fSpeed, o->Position, o->Angle);

}

void UpdateLoginObjectMotion(OBJECT* o, float& Luminosity)
{
    if (SceneFlag == LOG_IN_SCENE || SceneFlag == CHARACTER_SCENE)
    {
        switch (o->Type)
        {
            case MODEL_LOGO:
                o->BlendMeshTexCoordV = -((int)WorldTime % 4000 * 0.00025f);
                break;
            case MODEL_WAVEBYSHIP:
                o->BlendMeshTexCoordV = -((int)WorldTime % 4000 * 0.00025f);
                break;
            case MODEL_MUGAME:
                if (GetLoginCameraWalkCut() == 0)
                    Luminosity = GetLoginCameraCount() * 0.02f;
                else
                {
                    Luminosity = 1.5f;

                }
                Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, o->Light);
                o->BlendMeshLight = Luminosity;
                break;
        }
    }

}
}

void MoveObject(OBJECT* o)
{
    UpdateMapAmbientAndFades(o);
    Alpha(o);
    if (gMapManager.InChaosCastle() && Hero && Hero->Object.m_bActionStart)
        o->Alpha = std::max(0.f, o->Alpha - Core::Time::ScaleLinearStep(0.15f, FPS_ANIMATION_FACTOR));
    if (o->Alpha < 0.01f || !Models || o->Type < 0 || o->Type >= MAX_MODELS)
        return;
    BMD* b           = &Models[o->Type];
    AdvanceWorldObjectAnimation(o, b);

    vec3_t p{};
    vec3_t Light;
    float Luminosity;
    UpdateLoginObjectMotion(o, Luminosity);

    switch (gMapManager.WorldActive)
    {
        case WD_0LORENCIA:
            MoveVisualLorencia(o, p, Light, Luminosity);
            return;
        case WD_1DUNGEON:
            MoveVisualDungeon(o);
            return;
        case WD_2DEVIAS:
            MoveVisualDevias(o);
            return;
        case WD_3NORIA:
            MoveVisualNoria(o, Light);
            return;
        case WD_4LOSTTOWER:
            MoveVisualLostTower(o, b, p, Light);
            return;
        case WD_5UNKNOWN:
            MoveVisualExile(o);
            return;
        case WD_6STADIUM:
            MoveVisualStadium(o);
            return;
        case WD_7ATLANSE:
            MoveVisualAtlans(o);
            return;
        case WD_8TARKAN:
            MoveVisualTarkan(o, Light, Luminosity);
            return;
        case WD_10HEAVEN:
            return;
        case WD_11BLOODCASTLE1:
        case WD_11BLOODCASTLE1 + 1:
        case WD_11BLOODCASTLE1 + 2:
        case WD_11BLOODCASTLE1 + 3:
        case WD_11BLOODCASTLE1 + 4:
        case WD_11BLOODCASTLE1 + 5:
        case WD_11BLOODCASTLE1 + 6:
        case WD_52BLOODCASTLE_MASTER_LEVEL:
            MoveVisualBloodCastle(o);
            return;
        case WD_55LOGINSCENE:
            MoveVisualLoginScene(o);
            return;
        default:
            MoveVisualExpansionMaps(o);
            return;
    }
}



namespace
{
void EmitHeavenLightning()
{
    float  Matrix1[3][4];
    float  Matrix2[3][4];
    vec3_t pos, position, position2, angle;
    vec3_t vTempPos;

    Vector(0.f, 0.f, -45.f, angle);
    AngleMatrix(angle, Matrix1);

    switch (rand() % 4)
    {
        case 0:
            Vector(-400.f, -1000.f, 0.f, position);
            VectorCopy(position, vTempPos);
            VectorRotate(vTempPos, Matrix1, position);
            VectorAdd(Hero->Object.Position, position, pos);
            Vector(0.f, 0.f, 240.f, angle);
            AngleMatrix(angle, Matrix2);
            Vector(-200.f, -1000.f, 0.f, position);
            break;
        case 1:
            Vector(-300.f, -400.f, 0.f, position);
            VectorCopy(position, vTempPos);
            VectorRotate(vTempPos, Matrix1, position);
            VectorSubtract(Hero->Object.Position, position, pos);
            Vector(0.f, 0.f, 210.f, angle);
            AngleMatrix(angle, Matrix2);
            Vector(-500.f, -1000.f, 0.f, position);
            break;
        case 2:
            Vector(-200.f, -400.f, 0.f, position);
            VectorCopy(position, vTempPos);
            VectorRotate(vTempPos, Matrix1, position);
            VectorAdd(Hero->Object.Position, position, pos);
            Vector(0.f, 0.f, 235.f, angle);
            AngleMatrix(angle, Matrix2);
            Vector(-1000.f, -1500.f, 0.f, position);
            break;
        case 3:
            Vector(-200.f, 400.f, 0.f, position);
            VectorCopy(position, vTempPos);
            VectorRotate(vTempPos, Matrix1, position);
            VectorAdd(Hero->Object.Position, position, pos);
            Vector(0.f, 0.f, 200.f, angle);
            AngleMatrix(angle, Matrix2);
            Vector(-600.f, -1200.f, 0.f, position);
            break;
    }
    VectorCopy(position, vTempPos);
    VectorRotate(vTempPos, Matrix2, position);
    VectorSubtract(pos, position, position2);
    VectorAdd(pos, position, position);
    position[2] -= 300.f;
    position2[2] -= 300.f;
    angle[2] = 0;
    CreateJoint(BITMAP_JOINT_THUNDER + 1, position, position2, angle, 0, NULL, 40.f + rand() % 10);
    CreateJoint(BITMAP_JOINT_THUNDER + 1, position, position2, angle, 0, NULL, 40.f + rand() % 10);
}
}

int MoveHeavenThunder(void)
{
    int    objectCount = 0;
    float  Luminosity;
    vec3_t Light;

    if (rand_fps_check(50))
    {
        vec3_t position, Angle;

        position[0] = Hero->Object.Position[0] + rand() % 300 - 150.f;
        position[1] = Hero->Object.Position[1];
        position[2] = Hero->Object.Position[2] + rand() % 300 - 150.f;

        Luminosity = (float)(rand() % 4 + 4) * 0.05f;
        Vector(Luminosity * 0.3f, Luminosity * 0.3f, Luminosity * 0.081f, Light);
        AddTerrainLight(position[0], position[1], Light, 2, PrimaryTerrainLight);
        Vector(0.f, 0.f, 0.f, Angle);
        CreateEffect(MODEL_CLOUD, Hero->Object.Position, Angle, Light);

        if (WorldObject::visibleObjects)
        {
            objectCount = rand() % WorldObject::visibleObjects;
        }

        if (rand_fps_check(5))
        {
            EmitHeavenLightning();
        }
    }

    return objectCount;
}

void MoveObjectSetting(int& objCount)
{
    if (MoveChaosCastleObjectSetting(objCount, WorldObject::visibleObjects))
        return;
    if (MoveHellasObjectSetting(objCount, WorldObject::visibleObjects))
        return;
    if (battleCastle::MoveBattleCastleObjectSetting(objCount, WorldObject::visibleObjects))
        return;

    if (gMapManager.WorldActive == WD_10HEAVEN)
    {
        objCount = MoveHeavenThunder();

        // Sky-flash strobe: normalize to ~2.5 flashes/sec at the 25fps reference
        // (raw rand()%10 per rendered frame would strobe faster on high-refresh screens).
        if (rand_fps_check(10))
        {
            vec3_t Position;
            Vector(Hero->Object.Position[0] + (float)(rand() % 5000 - 2500),
                   Hero->Object.Position[1] + (float)(rand() % 5000 - 2500), Hero->Object.Position[2] - 1000.f,
                   Position);
            vec3_t Light = {1.f, 1.f, 1.f};
            vec3_t Angle = {0.f, 0.f, 0.f};
            CreateEffect(BITMAP_LIGHT, Position, Angle, Light);
        }
        return;
    }
    else if (gMapManager.InBloodCastle() == true)
    {
        vec3_t Position, Angle;
        vec3_t Light;

        Vector(0.f, 0.f, 0.f, Angle);
        Vector(1.f, 1.f, 1.f, Light);

        Vector(Hero->Object.Position[0] + (float)(rand() % 900 - 300),
               Hero->Object.Position[1] + (float)(rand() % 900 - 300), Hero->Object.Position[2] + rand() % 50 + 250.f,
               Position);

        if (rand_fps_check(4))
        {
            CreateParticle(BITMAP_FLARE, Position, Angle, Light, 3, 0.19f, NULL);
        }
        return;
    }
}

void MoveObjectOnEffect(OBJECT* o, int& objCount, int& visObject)
{
    vec3_t Light;
    if (gMapManager.WorldActive == WD_10HEAVEN)
    {
        visObject++;
        if (objCount)
        {
            if (rand_fps_check(10) && o->Type >= 0 && o->Type <= 5)
            {
                Vector(rand() % 10 / 50.f, rand() % 10 / 50.f, rand() % 10 / 50.f, Light);
                CreateSprite(BITMAP_CLOUD + 1, o->Position, 0.5f, Light, &Hero->Object);
                CreateJoint(BITMAP_JOINT_THUNDER, o->Position, o->Position, o->Angle, 6, o, rand() % 20 + 10.f);
                CreateJoint(BITMAP_JOINT_THUNDER, o->Position, o->Position, o->Angle, 6, o, rand() % 20 + 10.f);
            }
            else
            {
                visObject--;
            }
        }
    }
    else
    {
        if (MoveChaosCastleObject(o, objCount, visObject))
            return;
        if (battleCastle::MoveBattleCastleObject(o, objCount, visObject))
            return;
    }
}
