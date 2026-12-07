// Purpose: Kalima prop update, map ambience and mesh passes.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kalima map hooks, creature models and water state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Core/Time/FrameScaling.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Terrain/CSWaterTerrain.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Camera/CameraProjection.h"
#include "I18N/All.h"
#include "World/GameMaps/HellasRuntime.h"

extern int WaterTextureNumber;

using hellas::detail::runtime;

namespace
{
constexpr int kundunZone = 7;
constexpr float AmbientSoundInterval = 4000.0f;
constexpr float KundunSoundInterval = 2000.0f;
}

bool MoveHellasObjectSetting(int& objCount, int object)
{
    if (gMapManager.InHellas() == false)
        return false;

    MoveWaterTerrain();
    PlayBuffer(SOUND_KALIMA_AMBIENT);

    if (runtime.lastAmbientSound < WorldTime - AmbientSoundInterval)
    {
        runtime.lastAmbientSound = WorldTime;
        PlayBuffer(static_cast<ESound>(SOUND_KALIMA_AMBIENT2 + rand() % 2));
    }

    if (GetHellasLevel(Hero->Class, CharacterAttribute->Level) == kundunZone)
    {
        int CurrX = (Hero->PositionX);
        int CurrY = (Hero->PositionY);

        if ((CurrX >= 25 && CurrY >= 44) && (CurrX <= 51 && CurrY <= 119) &&
            (runtime.lastKundunSound < WorldTime - KundunSoundInterval))
        {
            runtime.lastKundunSound = WorldTime;
            PlayBuffer(static_cast<ESound>(SOUND_KUNDUN_AMBIENT1 + rand() % 2));
        }
    }

    if (rand_fps_check(10) && object)
    {
        objCount = rand() % object;
        return true;
    }

    if (rand_fps_check(5))
    {
        vec3_t Position, Light;

        Vector(0.3f, 0.8f, 1.f, Light);

        Position[0] = Hero->Object.Position[0] + rand() % 800 - 400.f;
        Position[1] = Hero->Object.Position[1] + rand() % 800 - 400.f;
        Position[2] = Hero->Object.Position[2] + 50.f;

        CreateParticle(BITMAP_LIGHT, Position, Hero->Object.Angle, Light, 7, 1.f, &Hero->Object);

        if (rand_fps_check(15))
        {
            vec3_t Angle = {0.f, 0.f, 0.f};
            Position[2]  = Hero->Object.Position[2] + 800.f;
            CreateEffect(9, Position, Angle, Light);

            PlayBuffer(SOUND_KALIMA_FALLING_STONE);
        }
    }

    return true;
}

bool MoveHellasObject(OBJECT* o, int& object, int& visibleObject)
{
    if (gMapManager.InHellas() == true)
    {
        return true;
    }

    return false;
}

bool MoveHellasAllObject(OBJECT* o)
{
    if (gMapManager.InHellas() == false)
        return false;

    return true;
}

bool CreateHellasObject(OBJECT* o)
{
    return false;
}

void CheckGrass(OBJECT* o);

bool MoveHellasVisual(OBJECT* o)
{
    if (gMapManager.InHellas() == false)
        return false;

    if (o->Type == 15 || o->Type == 29 || o->Type == 32)
    {
        CheckGrass(o);
        if (o->Type != 32)
            o->Position[2] = GetWaterTerrain(o->Position[0], o->Position[1]) + 180.f;
    }

    switch (o->Type)
    {
        case 37:
        case 38:
        case 39:
        case 40:
            o->HiddenMesh = -2;
            break;
    }
    return true;
}

void CheckGrass(OBJECT* o)
{
    vec3_t Position;
    VectorCopy(Hero->Object.Position, Position);
    if (Hero->Object.CurrentAction >= PLAYER_WALK_MALE && Hero->Object.CurrentAction <= PLAYER_RUN_RIDE_WEAPON ||
        Hero->Object.CurrentAction >= PLAYER_FENRIR_RUN &&
            Hero->Object.CurrentAction <= PLAYER_FENRIR_RUN_ONE_LEFT_ELF ||
        Hero->Object.CurrentAction >= PLAYER_FENRIR_WALK && Hero->Object.CurrentAction <= PLAYER_FENRIR_WALK_ONE_LEFT ||
        Hero->Object.CurrentAction >= PLAYER_RAGE_FENRIR_RUN &&
            Hero->Object.CurrentAction <= PLAYER_RAGE_FENRIR_RUN_ONE_LEFT ||
        Hero->Object.CurrentAction >= PLAYER_RAGE_FENRIR_WALK &&
            Hero->Object.CurrentAction <= PLAYER_RAGE_FENRIR_WALK_TWO_SWORD ||
        Hero->Object.CurrentAction >= PLAYER_RAGE_UNI_RUN &&
            Hero->Object.CurrentAction >= PLAYER_RAGE_UNI_RUN_ONE_RIGHT)
    {
        if (o->Direction[0] < 0.1f)
        {
            float dx       = Position[0] - o->Position[0];
            float dy       = Position[1] - o->Position[1];
            float Distance = sqrtf(dx * dx + dy * dy);
            if (Distance < 50.f)
            {
                Vector(-dx * 0.6f, -dy * 0.6f, 0.f, o->Direction);
            }
        }

        VectorScale(o->Direction, 0.6f, o->Direction);
        VectorScale(o->HeadAngle, 0.6f, o->HeadAngle);
        VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
        VectorAdd(o->Angle, o->HeadAngle, o->Angle);
    }
}

bool RenderHellasVisual(OBJECT* o, BMD* b)
{
    if (gMapManager.InHellas() == false)
        return false;

    vec3_t p, Position;
    vec3_t Light;
    float  Luminosity = 0.f;

    switch (o->Type)
    {
        case 12:
            Luminosity = sinf(WorldTime * 0.001f) * 0.3f + 0.7f;

            Vector(0.6f, 0.6f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[5], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, Luminosity + 0.2f, Light, o);
            break;
        case 32:
            Luminosity = sinf(WorldTime * 0.001f) * 0.3f + 0.7f;

            Vector(0.6f, 0.6f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[5], p, Position);
            CreateSprite(BITMAP_LIGHT, Position, Luminosity + 0.2f, Light, o);
            o->Position[2] = GetWaterTerrain(o->Position[0], o->Position[1]) + 180;
            break;
        case 35:
            Vector(0.3f, 0.6f, 1.f, Light);
            CreateParticleFpsChecked(BITMAP_LIGHT, o->Position, o->Angle, Light, 6, 1.f, o);
            o->HiddenMesh = -2;
            break;
        case 36:
            Vector(1.f, 1.f, 1.f, Light);
            CreateParticleFpsChecked(BITMAP_TRUE_BLUE, o->Position, o->Angle, Light, 0);

            o->Scale      = 0.5f;
            o->HiddenMesh = -2;
            break;

        case 37:
            Vector(1.f, 1.f, 1.f, Light);
            CreateParticleFpsChecked(BITMAP_WATERFALL_5, o->Position, o->Angle, Light, 0);
            o->Scale = 0.5f;
            PlayBuffer(SOUND_KALIMA_WATER_FALL);
            break;
        case 38:
            Vector(1.f, 1.f, 1.f, Light);
            if (rand_fps_check(2))
            {
                CreateParticle(BITMAP_WATERFALL_1, o->Position, o->Angle, Light, 0);
            }
            PlayBuffer(SOUND_KALIMA_WATER_FALL);
            o->Scale = 0.5f;
            break;
        case 39:
            Vector(1.f, 1.f, 1.f, Light);
            CreateParticleFpsChecked(BITMAP_WATERFALL_3 + (rand() % 2), o->Position, o->Angle, Light, 0);
            o->Scale = 0.5f;
            break;
        case 40:
            Vector(1.f, 1.f, 1.f, Light);
            if (rand_fps_check(4))
            {
                CreateParticle(BITMAP_WATERFALL_2, o->Position, o->Angle, Light, 0);
            }
            o->Scale = 0.5f;
            break;
    }

    return true;
}

bool RenderHellasObjectMesh(OBJECT* o, BMD* b)
{
    if (o->Type == MODEL_BAHAMUT && gMapManager.InHellas())
    {
        Vector(0.0f, 0.0f, 0.0f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }
    else if (o->Type == MODEL_WARCRAFT)
    {
        if (o->SubType == 1)
        {
            Vector(1.0f, 0.1f, 0.1f, b->BodyLight);
        }
        else
        {
            Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    else if (o->Type == MODEL_CUNDUN_DRAGON_HEAD)
    {
        Vector(0.3f, 0.3f, 0.3f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        float  Luminosity = (float)sin(WorldTime * 0.003f) * 0.2f + 0.8f;
        vec3_t p, Light, Position;
        Vector(0, 0, 0, p);
        Vector(Luminosity * 1.0f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
        b->TransformPosition(BoneTransform[3], p, Position, false);
        CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
        Vector(Luminosity * 1.0f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, 0.f);

        Vector(Luminosity * 1.0f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
        b->TransformPosition(BoneTransform[4], p, Position, false);
        CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
        Vector(Luminosity * 1.0f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, 0.f);

        return true;
    }
    else if (o->Type == MODEL_CUNDUN_GHOST)
    {
        Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
        if (o->AnimationFrame > 3 && o->Alpha > 0.2f)
            o->Alpha -= 0.02f * FPS_ANIMATION_FACTOR;
        b->RenderBody(RENDER_TEXTURE | RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(0.0f, 0.0f, 0.0f, b->BodyLight);
        RenderPartObjectEdge(b, o, RENDER_COLOR, true, 0.7f);

        float  Luminosity = (float)sin(WorldTime * 0.003f) * 0.2f + 0.8f;
        vec3_t p, Light, Position;

        Vector(0, 0, 0, p);
        Vector(Luminosity * 1.0f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
        b->TransformPosition(BoneTransform[8], p, Position, false);
        CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
        Vector(Luminosity * 1.0f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, 0.f);

        Vector(Luminosity * 1.0f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
        b->TransformPosition(BoneTransform[9], p, Position, false);
        CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
        Vector(Luminosity * 1.0f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, 0.f);

        {
            Vector(2.f, 10.f, 0.f, p);
            b->TransformPosition(BoneTransform[6], p, Position, false);
            Vector(1.0f, 0.2f, 0.0f, Light);
            CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 17, 3.0f);
        }
        return true;
    }
    else if (gMapManager.InHellas() == true && (o->Type >= MODEL_WORLD_OBJECT && o->Type < MAX_WORLD_OBJECTS))
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        if (o->Type >= 0 && o->Type <= 66)
        {
            if (o->Type != 2 && o->Type != 4 && o->Type != 12 && o->Type != 14 && o->Type != 15 && o->Type != 18 &&
                o->Type != 20 && o->Type != 21 && o->Type != 27 && o->Type != 29 && o->Type != 30 && o->Type != 31 &&
                o->Type != 32 && o->Type != 41 && o->Type != 43 && o->Type != 52 && o->Type != 54 && o->Type != 55)
            {
                float Luminosity = sinf(WorldTime * 0.002f) * 0.1f + 0.3f;
                Vector(Luminosity, Luminosity, Luminosity, b->BodyLight);
                b->RenderBody(RENDER_TEXTURE, 0.3f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_WATER + WaterTextureNumber);
            }

            if (o->Type == 34)
            {
                if (b->NumMeshs > 1)
                {
                    b->BeginRender(o->Alpha);
                    b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
                    b->EndRender();
                }
            }

            if (o->Type == 15 || o->Type == 29 || o->Type == 32)
            {
                DisableAlphaBlend();
                Vector(0.1f, 0.1f, 0.1f, b->BodyLight);
                b->RenderBody(RENDER_TEXTURE | RENDER_SHADOWMAP, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
                Vector(1.f, 1.f, 1.f, b->BodyLight);
            }
        }
        return true;
    }
    else
    {
        return RenderHellasMonsterObjectMesh(o, b);
    }

    return false;
}

const float BigMonInterval     = 4000.0f;  // every 4 seconds.
