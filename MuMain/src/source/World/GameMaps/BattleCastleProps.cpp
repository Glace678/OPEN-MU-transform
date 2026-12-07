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

namespace
{
void UpdateBattleCastleMusic()
{
    const DWORD     current               = timeGetTime();
    constexpr DWORD musicReplayIntervalMs = 30 * 60 * 1000;
    if (current - runtime.lastMusicTime <= musicReplayIntervalMs && runtime.lastMusicTime != 0)
    {
        return;
    }

    runtime.lastMusicTime = current;
    if (IsBattleCastleStart())
    {
        StopMp3(MUSIC_CASTLE_PEACE);
        PlayMp3(MUSIC_CASTLE_BATTLE_START);
    }
    else
    {
        StopMp3(MUSIC_CASTLE_BATTLE_START);
        PlayMp3(MUSIC_CASTLE_PEACE);
    }
}

void PlayBattleCastleAmbientSounds()
{
    PlayBuffer(SOUND_BC_AMBIENT);
    if (!IsBattleCastleStart() || !rand_fps_check(10))
    {
        return;
    }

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

void SpawnAttackerSiegeStone(int heroTileY)
{
    if (heroTileY <= 50 || heroTileY >= 131)
    {
        return;
    }

    int    offsetX = rand() % 1000 - 500;
    vec3_t position;
    vec3_t angle = {0.f, 0.f, 0.f};
    vec3_t light = {1.f, 1.f, 1.f};

    if (offsetX < 30 && offsetX > 0)
    {
        offsetX = 100 + rand() % 30;
    }
    else if (offsetX > -30 && offsetX < 0)
    {
        offsetX -= 100 + rand() % 30;
    }

    position[0] = Hero->Object.Position[0] + offsetX;
    position[2] = 500.f;

    int siegeTileY = 45;
    if (heroTileY <= 55)
    {
        siegeTileY = heroTileY - (rand() % 10 + 10);
    }
    position[1] = siegeTileY * TERRAIN_SCALE + (rand() % 40 - 20);
    CreateEffect(MODEL_FLY_BIG_STONE1, position, angle, light, 0);
}

void SpawnDefenderSiegeStone(int heroTileY)
{
    if (heroTileY <= 70 || heroTileY >= 177)
    {
        return;
    }

    int    offsetX = rand() % 1000 - 500;
    vec3_t position;
    vec3_t angle = {0.f, 0.f, 0.f};
    vec3_t light = {1.f, 1.f, 1.f};

    if (offsetX < 100 && offsetX > 0)
    {
        offsetX = 100 + rand() % 30;
    }
    else if (offsetX > -100 && offsetX < 0)
    {
        offsetX -= 100 + rand() % 30;
    }

    position[0] = Hero->Object.Position[0] + offsetX;
    position[2] = 500.f;

    int siegeTileY = 179;
    if (heroTileY >= 179)
    {
        siegeTileY = heroTileY - (rand() % 10 + 10);
    }
    position[1] = siegeTileY * TERRAIN_SCALE - (rand() % 40 - 20);
    CreateEffect(MODEL_FLY_BIG_STONE2, position, angle, light, 0);
}

void TrySpawnFlyingSiegeStone()
{
    if (runtime.lastStoneFlyEffect >= WorldTime - StoneFlyEffectInterval)
    {
        return;
    }

    runtime.lastStoneFlyEffect = WorldTime;
    const int heroTileY        = Hero->PositionY;
    if (rand() % 3)
    {
        SpawnAttackerSiegeStone(heroTileY);
    }
    else
    {
        SpawnDefenderSiegeStone(heroTileY);
    }
}

void TrySpawnBattlefieldArrowVolley(int heroTileY)
{
    const bool inVolleyBand = (heroTileY > 58 && heroTileY < 113) || (heroTileY > 117 && heroTileY < 159);
    if (!inVolleyBand || runtime.lastBattlefieldArrow >= WorldTime - ArrowEffectOnBattlefieldInterval)
    {
        return;
    }

    runtime.lastBattlefieldArrow = WorldTime;
    int length                   = (rand() % 4 + 2) / 2;
    int offsetX                  = (rand() % 1400 - 700) - 60.f * length;

    if (offsetX < 100 && offsetX > 0)
    {
        offsetX = 100 + rand() % 30;
    }
    else if (offsetX > -100 && offsetX < 0)
    {
        offsetX -= 100 + rand() % 30;
    }

    vec3_t position;
    vec3_t angle = {0.f, 0.f, 0.f};
    vec3_t light = {1.f, 1.f, 1.f};
    for (int i = -length; i < length; ++i)
    {
        offsetX += 60.f;
        position[0] = Hero->Object.Position[0] + offsetX;
        position[2] = 350.f;

        bool isAttackArrow = rand() % 2;
        if (heroTileY < 113)
        {
            isAttackArrow = true;
        }
        else if (heroTileY > 117)
        {
            isAttackArrow = false;
        }

        if (isAttackArrow)
        {
            const int siegeTileY = heroTileY - (rand() % 1 + 10);
            position[1]          = siegeTileY * TERRAIN_SCALE;
            angle[2]             = 180.f;
            CreateEffect(MODEL_ARROW, position, angle, light, 4);
        }
        else
        {
            const int siegeTileY = heroTileY + (rand() % 1 + 10);
            position[1]          = siegeTileY * TERRAIN_SCALE;
            CreateEffect(MODEL_ARROW, position, angle, light, 4);
        }
    }
}

void TrySpawnStampRoomArrow(int heroTileY)
{
    if (runtime.lastStampRoomArrow >= WorldTime - ArrowEffectInStampRoomInterval)
    {
        return;
    }

    runtime.lastStampRoomArrow = WorldTime;
    if (heroTileY <= 58 || heroTileY >= 159)
    {
        return;
    }

    vec3_t position;
    vec3_t angle = {0.f, 0.f, 0.f};
    vec3_t light = {1.f, 1.f, 1.f};

    int offsetX = rand() % 1400 - 700;
    if (offsetX < 100 && offsetX > 0)
    {
        offsetX = 100 + rand() % 30;
    }
    else if (offsetX > -100 && offsetX < 0)
    {
        offsetX -= 100 + rand() % 30;
    }

    position[0] = Hero->Object.Position[0] + offsetX;
    position[2] = 350.f;

    BYTE arrowSubtype = 3;
    if (heroTileY < 82 || heroTileY > 112 || rand_fps_check(10))
    {
        arrowSubtype = 4;
        if (rand_fps_check(10))
        {
            arrowSubtype = 3;
        }
    }

    bool isAttackArrow = rand() % 2;
    if (heroTileY < 82)
    {
        isAttackArrow = true;
    }
    else if (heroTileY > 112)
    {
        isAttackArrow = false;
    }

    if (isAttackArrow)
    {
        const int siegeTileY = heroTileY - (rand() % 3 + 10);
        position[1]          = siegeTileY * TERRAIN_SCALE + (rand() % 60 - 30);
        angle[2]             = 180.f;
        CreateEffect(MODEL_ARROW, position, angle, light, arrowSubtype);
    }
    else
    {
        const int siegeTileY = heroTileY + (rand() % 3 + 10);
        position[1]          = siegeTileY * TERRAIN_SCALE - (rand() % 60 - 30);
        CreateEffect(MODEL_ARROW, position, angle, light, arrowSubtype);
    }
}
}

bool MoveBattleCastleObjectSetting(int& objCount, int object)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    runtime.buildTimes.clear();
    UpdateBattleCastleMusic();
    PlayBattleCastleAmbientSounds();

    if (IsBattleCastleStart())
    {
        TrySpawnFlyingSiegeStone();
        const int heroTileY = Hero->PositionY;
        TrySpawnBattlefieldArrowVolley(heroTileY);
        TrySpawnStampRoomArrow(heroTileY);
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
