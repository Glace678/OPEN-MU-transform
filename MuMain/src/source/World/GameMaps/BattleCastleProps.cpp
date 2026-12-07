// Purpose: Siege map props, ambient motion and timed battlefield cues.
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

bool CreateFireSnuff(PARTICLE* o)
{
    if (gMapManager.WorldActive != WD_55LOGINSCENE)
    {
        if (gMapManager.InBattleCastle() == false)
            return false;
        if (IsBattleCastleStart() == false)
            return false;
        if (InBattleCastle3(Hero->Object.Position) == false)
            return false;
    }

    o->Type  = BITMAP_FIRE_SNUFF;
    o->Scale = rand() % 50 / 100.f + 0.5f;
    vec3_t Position;

    if (gMapManager.WorldActive == WD_55LOGINSCENE)
    {
        Vector(Hero->Object.Position[0] + (float)(rand() % 1600 - 800),
               Hero->Object.Position[1] + (float)(rand() % 1400 - 500),
               Hero->Object.Position[2] + (float)(rand() % 1000 + 50), Position);
    }
    else
    {
        Vector(Hero->Object.Position[0] + (float)(rand() % 1600 - 800),
               Hero->Object.Position[1] + (float)(rand() % 1400 - 500),
               Hero->Object.Position[2] + (float)(rand() % 300 + 50), Position);
    }

    VectorCopy(Position, o->Position);
    VectorCopy(Position, o->StartPosition);
    o->Velocity[0] = -(float)(rand() % 64 + 64) * 0.1f;
    if (Position[1] < g_Camera.Position[1] + 400.f)
    {
        o->Velocity[0] = -o->Velocity[0] + 3.2f;
    }
    o->Velocity[1]     = (float)(rand() % 32 - 16) * 0.1f;
    o->Velocity[2]     = (float)(rand() % 32 - 16) * 0.1f;
    o->TurningForce[0] = (float)(rand() % 16 - 8) * 0.1f;
    o->TurningForce[1] = (float)(rand() % 64 - 32) * 0.1f;
    o->TurningForce[2] = (float)(rand() % 16 - 8) * 0.1f;

    Vector(1.f, 0.f, 0.f, o->Light);

    return true;
}

void SetAttackDefenseObjectType(OBJECT* o)
{
    switch (o->Type)
    {
        case 16:
        case 38:
        case 39:
        case 40:
        case 50:
        case 58:
        case 59:
        case 78:
        case 80:
        case 81:
        case 82:
        case 83:
        case 84:
        case 85:
        case 86:
        case 87:
            if (IsBattleCastleStart())
            {
                o->HiddenMesh = -2;
            }
            else
            {
                o->HiddenMesh = -1;
            }
            break;

        case 4:
        case 11:
        case 37:
        case 41:
        case 43:
        case 44:
        case 45:
        case 46:
        case 47:
        case 48:
            //        case 66:
        case 67:
        case 68:
        case 69:
        case 71:
        case 72:
        case 73:
        case 74:
        case 75:
        case 76:
        case 88:
            if (IsBattleCastleStart())
            {
                o->HiddenMesh = -1;
            }
            else
            {
                o->HiddenMesh = -2;
            }
            break;
    }
}

bool MoveBattleCastleObjectSetting(int& objCount, int object)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    runtime.buildTimes.clear();
    const DWORD current = timeGetTime();
    constexpr DWORD musicReplayIntervalMs = 30 * 60 * 1000;
    if (current - runtime.lastMusicTime > musicReplayIntervalMs || runtime.lastMusicTime == 0)
    {
        runtime.lastMusicTime = current;
        if (IsBattleCastleStart())
        {
            StopMp3(MUSIC_CASTLE_PEACE);
            PlayMp3(MUSIC_CASTLE_BATTLE_START);
            //            PlayMp3 ( MUSIC_CASTLE_BATTLE_ING );
        }
        else
        {
            StopMp3(MUSIC_CASTLE_BATTLE_START);
            //            StopMp3 ( MUSIC_CASTLE_BATTLE_ING );
            PlayMp3(MUSIC_CASTLE_PEACE);
        }
    }

    PlayBuffer(SOUND_BC_AMBIENT);
    if (IsBattleCastleStart() && rand_fps_check(10))
    {
        if (rand_fps_check(100))
        {
            PlayBuffer(SOUND_BC_AMBIENT_BATTLE1);
        }
        if (rand_fps_check(100))
        {
            PlayBuffer(SOUND_BC_AMBIENT_BATTLE2);
        }
        if (rand_fps_check(100))
        {
            PlayBuffer(SOUND_BC_AMBIENT_BATTLE3);
        }
        if (rand_fps_check(100))
        {
            PlayBuffer(SOUND_BC_AMBIENT_BATTLE4);
        }
        if (rand_fps_check(100))
        {
            PlayBuffer(SOUND_BC_AMBIENT_BATTLE5);
        }
    }

    if (IsBattleCastleStart())
    {
        if (runtime.lastStoneFlyEffect < WorldTime - StoneFlyEffectInterval)
        {
            runtime.lastStoneFlyEffect = WorldTime;
            int HeroY          = (Hero->PositionY);
            if (rand() % 3)
            {
                if (HeroY > 50 && HeroY < 131)
                {
                    int    dx = rand() % 1000 - 500;
                    vec3_t Position;
                    vec3_t Angle = {0.f, 0.f, 0.f};
                    vec3_t Light = {1.f, 1.f, 1.f};

                    if (dx < 30 && dx > 0)
                        dx = 100 + rand() % 30;
                    else if (dx > -30 && dx < 0)
                        dx -= 100 + rand() % 30;

                    Position[0] = Hero->Object.Position[0] + dx;
                    Position[2] = 500.f;

                    int SiegePositionY;
                    if (HeroY > 55)
                    {
                        SiegePositionY = 45;
                    }
                    else
                    {
                        SiegePositionY = HeroY - (rand() % 10 + 10);
                    }
                    Position[1] = SiegePositionY * TERRAIN_SCALE + (rand() % 40 - 20);
                    CreateEffect(MODEL_FLY_BIG_STONE1, Position, Angle, Light, 0);
                }
            }
            else
            {
                if (HeroY > 70 && HeroY < 177)
                {
                    int    dx = rand() % 1000 - 500;
                    vec3_t Position;
                    vec3_t Angle = {0.f, 0.f, 0.f};
                    vec3_t Light = {1.f, 1.f, 1.f};

                    if (dx < 100 && dx > 0)
                        dx = 100 + rand() % 30;
                    else if (dx > -100 && dx < 0)
                        dx -= 100 + rand() % 30;

                    Position[0] = Hero->Object.Position[0] + dx;
                    Position[2] = 500.f;

                    int SiegePositionY;
                    if (HeroY < 179)
                    {
                        SiegePositionY = 179;
                    }
                    else
                    {
                        SiegePositionY = HeroY - (rand() % 10 + 10);
                    }
                    Position[1] = SiegePositionY * TERRAIN_SCALE - (rand() % 40 - 20);
                    CreateEffect(MODEL_FLY_BIG_STONE2, Position, Angle, Light, 0);
                }
            }
        }

        int HeroY = (Hero->PositionY);
        if ((HeroY > 58 && HeroY < 113) || (HeroY > 117 && HeroY < 159))
        {
            if (runtime.lastBattlefieldArrow < WorldTime - ArrowEffectOnBattlefieldInterval)
            {
                runtime.lastBattlefieldArrow = WorldTime;
                int length                   = (rand() % 4 + 2) / 2;
                int dx                       = (rand() % 1400 - 700) - 60.f * length;

                if (dx < 100 && dx > 0)
                    dx = 100 + rand() % 30;
                else if (dx > -100 && dx < 0)
                    dx -= 100 + rand() % 30;

                vec3_t Position;
                vec3_t Angle = {0.f, 0.f, 0.f};
                vec3_t Light = {1.f, 1.f, 1.f};
                for (int i = -length; i < length; ++i)
                {
                    dx += 60.f;

                    Position[0] = Hero->Object.Position[0] + dx;
                    Position[2] = 350.f;

                    bool attArrow = rand() % 2;
                    if (HeroY < 113)
                    {
                        attArrow = true;
                    }
                    else if (HeroY > 117)
                    {
                        attArrow = false;
                    }

                    if (attArrow)
                    {
                        int SiegePositionY = HeroY - (rand() % 1 + 10);
                        Position[1]        = SiegePositionY * TERRAIN_SCALE /*+(rand()%60-30)*/;

                        Angle[2] = 180.f;
                        CreateEffect(MODEL_ARROW, Position, Angle, Light, 4);
                    }
                    else
                    {
                        int SiegePositionY = HeroY + (rand() % 1 + 10);
                        Position[1]        = SiegePositionY * TERRAIN_SCALE /*-(rand()%60-30)*/;

                        CreateEffect(MODEL_ARROW, Position, Angle, Light, 4);
                    }
                }
            }
        }

        if (runtime.lastStampRoomArrow < WorldTime - ArrowEffectInStampRoomInterval)
        {
            runtime.lastStampRoomArrow = WorldTime;
            if (HeroY > 58 && HeroY < 159)
            {
                vec3_t Position;
                vec3_t Angle = {0.f, 0.f, 0.f};
                vec3_t Light = {1.f, 1.f, 1.f};

                int dx = rand() % 1400 - 700;
                if (dx < 100 && dx > 0)
                    dx = 100 + rand() % 30;
                else if (dx > -100 && dx < 0)
                    dx -= 100 + rand() % 30;

                Position[0] = Hero->Object.Position[0] + dx;
                Position[2] = 350.f;

                BYTE subtype = 3;
                if (HeroY < 82 || HeroY > 112 || rand_fps_check(10))
                {
                    subtype = 4;
                    if (rand_fps_check(10))
                    {
                        subtype = 3;
                    }
                }

                bool attArrow = rand() % 2;
                if (HeroY < 82)
                {
                    attArrow = true;
                }
                else if (HeroY > 112)
                {
                    attArrow = false;
                }

                if (attArrow)
                {
                    int SiegePositionY = HeroY - (rand() % 3 + 10);
                    Position[1]        = SiegePositionY * TERRAIN_SCALE + (rand() % 60 - 30);

                    Angle[2] = 180.f;
                    CreateEffect(MODEL_ARROW, Position, Angle, Light, subtype);
                }
                else
                {
                    int SiegePositionY = HeroY + (rand() % 3 + 10);
                    Position[1]        = SiegePositionY * TERRAIN_SCALE - (rand() % 60 - 30);

                    CreateEffect(MODEL_ARROW, Position, Angle, Light, subtype);
                }
            }
        }
    }
    return true;
}

bool MoveBattleCastleObject(OBJECT* o, int& object, int& visibleObject)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    switch (o->Type)
    {
        case 81:
            o->BlendMesh          = 1;
            o->BlendMeshLight     = 1.f;
            o->BlendMeshTexCoordV = WorldTime * 0.0002f;
            break;

        case 83:
            o->BlendMesh          = 1;
            o->BlendMeshLight     = 1.f;
            o->BlendMeshTexCoordV = -WorldTime * 0.0004f;
            break;

        case BATTLE_CASTLE_WALL1:
        case BATTLE_CASTLE_WALL2:
            if (IsBattleCastleStart() == false)
                break;

            if (o->ExtState == 0)
            {
                o->HiddenMesh = -1;
            }
            else if (o->ExtState == 99 && o->Visible)
            {
                if (o->HiddenMesh == -1)
                {
                    CreateEffect(o->Type, o->Position, o->Angle, o->Light, 1);
                    PlayBuffer(SOUND_BC_WALL_HIT);
                }
                o->HiddenMesh = 0;
            }
            break;
        case BATTLE_CASTLE_WALL3:
        case BATTLE_CASTLE_WALL4:
            if (IsBattleCastleStart() == false)
                break;

            if (o->ExtState == 0)
            {
                o->HiddenMesh = -1;
            }
            else if (o->ExtState == 99 && o->Visible)
            {
                if (o->HiddenMesh == -1)
                {
                    CreateEffect(o->Type, o->Position, o->Angle, o->Light, 1);
                    PlayBuffer(SOUND_BC_WALL_HIT);
                }
                o->HiddenMesh = 0;
            }
            break;
    }

    SetAttackDefenseObjectType(o);
    return false;
}

bool CreateBattleCastleObject(OBJECT* o)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    switch (o->Type)
    {
        case 8:
        case 9:
            o->ExtState = 0;
            break;

        case 7:
        case 10:
        case 13:
        case 14:
            //        case    18 :
            o->ExtState          = 0;
            o->m_bCollisionCheck = true;
            break;

        case BATTLE_CASTLE_WALL1:
        case BATTLE_CASTLE_WALL2:
        case BATTLE_CASTLE_WALL3:
        case BATTLE_CASTLE_WALL4:
            o->ExtState          = 0;
            o->m_bCollisionCheck = true;
            break;

        case 19:
            o->Scale = 1.f;
            break;

        case MODEL_BATTLE_GUARD2:
            o->Scale = 1.f;
            if (IsBattleCastleStart())
            {
                o->HiddenMesh = -2;
            }
            else
            {
                o->HiddenMesh = -1;
            }
            break;

        case 39:
            o->HiddenMesh = -2;
            break;

        case 41:
            o->Timer = float(rand() % 1000) * 0.01f;
            break;

        case 77:
        case 84:
            CreateOperate(o);
            break;

        case 79:
            CreateEffect(MODEL_TOWER_GATE_PLANE, o->Position, o->Angle, o->Light, 0, o);
            break;
    }

    SetAttackDefenseObjectType(o);
    return true;
}
}
