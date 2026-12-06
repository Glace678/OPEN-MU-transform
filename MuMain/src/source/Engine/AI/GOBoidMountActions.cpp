// 职责：映射骑士动作与坐骑姿态。
// 不变量：模拟与显示位姿分开；物种规则和调用顺序保持 25 Hz 基准。
#include "stdafx.h"
#include "GOBoidInternal.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Audio/DSPlaySound.h"
#include "World/MapInfra/MapManager.h"

namespace mu::boid
{

namespace
{
bool HideInSafeZone(OBJECT* o, OBJECT* owner, bool force)
{
    if (force)
        return false;

    const int terrainIndex = TERRAIN_INDEX_REPEAT(static_cast<int>(owner->Position[0] / TERRAIN_SCALE),
                                                   static_cast<int>(owner->Position[1] / TERRAIN_SCALE));
    if (!(TerrainWall[terrainIndex] & TW_SAFEZONE))
        return false;

    o->Alpha = 0.f;
    return true;
}

void FadeMountOnTeleport(OBJECT* o, const OBJECT* owner)
{
    if (owner->Teleport == TELEPORT_BEGIN || owner->Teleport == TELEPORT)
        o->Alpha = std::max(0.f, o->Alpha - 0.1f);
    else
        o->Alpha = 1.f;
}

bool FlyingPegasusMap()
{
    return gMapManager.WorldActive == WD_8TARKAN || gMapManager.WorldActive == WD_10HEAVEN ||
           g_Direction.m_CKanturu.IsMayaScene();
}

void GroundFenrirMovement(OBJECT* o, OBJECT* owner)
{
    const auto action = owner->CurrentAction;
    if ((action >= PLAYER_FENRIR_WALK && action <= PLAYER_FENRIR_WALK_ONE_LEFT) ||
        (action >= PLAYER_RAGE_FENRIR_WALK && action <= PLAYER_RAGE_FENRIR_WALK_TWO_SWORD))
    {
        SetAction(o, FENRIR_WALK);
        o->Velocity = 1.0f;
    }
    else if ((action >= PLAYER_FENRIR_RUN && action <= PLAYER_FENRIR_RUN_ONE_LEFT_ELF) ||
             (action >= PLAYER_RAGE_FENRIR_RUN && action <= PLAYER_RAGE_FENRIR_RUN_ONE_LEFT))
    {
        SetAction(o, FENRIR_RUN);
        o->Velocity = 0.6f;
    }
}

bool ApplyFenrirBattleAction(OBJECT* o, const OBJECT* owner)
{
    const auto action = owner->CurrentAction;
    unsigned short mountAction = FENRIR_STAND;
    if ((action >= PLAYER_FENRIR_ATTACK && action <= PLAYER_FENRIR_ATTACK_BOW) ||
        IsAliceRideAction_Fenrir(action) || action == PLAYER_RAGE_FENRIR_ATTACK_RIGHT)
        mountAction = FENRIR_ATTACK;
    else if (action >= PLAYER_FENRIR_SKILL && action <= PLAYER_FENRIR_SKILL_ONE_LEFT)
        mountAction = FENRIR_ATTACK_SKILL;
    else if (action >= PLAYER_FENRIR_DAMAGE && action <= PLAYER_FENRIR_DAMAGE_ONE_LEFT)
        mountAction = FENRIR_DAMAGE;
    else if ((action >= PLAYER_FENRIR_STAND && action <= PLAYER_FENRIR_STAND_ONE_LEFT) || action == PLAYER_DIE1)
        mountAction = FENRIR_STAND;
    else if (action >= PLAYER_RAGE_FENRIR_DAMAGE && action <= PLAYER_RAGE_FENRIR_DAMAGE_ONE_LEFT)
        mountAction = FENRIR_DAMAGE;
    else if (action >= PLAYER_RAGE_FENRIR && action <= PLAYER_RAGE_FENRIR_ONE_LEFT)
        mountAction = FENRIR_ATTACK_SKILL;
    else if (!((action >= PLAYER_RAGE_FENRIR_STAND && action <= PLAYER_RAGE_FENRIR_STAND_ONE_LEFT) ||
               (action >= PLAYER_SKILL_THRUST && action <= PLAYER_SKILL_HP_UP_OURFORCES)))
        return false;

    SetAction(o, mountAction);
    o->Velocity = 0.4f;
    return true;
}

void UpdateFenrir(OBJECT* o, OBJECT* owner, BMD* b, bool force)
{
    if (HideInSafeZone(o, owner, force))
        return;

    FadeMountOnTeleport(o, owner);
    VectorCopy(owner->HeadAngle, o->HeadAngle);
    AlignMountedBody(o);
    if (ApplyFenrirBattleAction(o, owner))
        return;

    GroundFenrirMovement(o, owner);
    EmitFenrirFeet(o, owner, b);
}

void UpdateHorseAction(OBJECT* o, OBJECT* owner, BMD* b)
{
    const auto action = owner->CurrentAction;
    o->Velocity = 0.34f;
    if (action == PLAYER_ATTACK_DARKHORSE)
        SetAction(o, 3);
    else if (action == PLAYER_RUN_RIDE_HORSE)
    {
        SetAction(o, 1);
        EmitHorseFeet(o, owner, b);
    }
    else if (action >= PLAYER_ATTACK_RIDE_STRIKE && action <= PLAYER_ATTACK_RIDE_ATTACK_MAGIC)
        SetAction(o, 2);
    else if (action == PLAYER_IDLE1_DARKHORSE || action == PLAYER_IDLE2_DARKHORSE)
    {
        SetAction(o, action == PLAYER_IDLE1_DARKHORSE ? 5 : 6);
        o->Velocity = 1.0f;
    }
    else
    {
        SetAction(o, 0);
        o->WeaponLevel = 0;
        o->Velocity = 0.3f;
    }
}

void UpdateHorse(OBJECT* o, OBJECT* owner, BMD* b, bool force)
{
    if (HideInSafeZone(o, owner, force))
        return;

    b->BoneHead = 7;
    VectorCopy(owner->HeadAngle, o->HeadAngle);
    AlignMountedBody(o);
    UpdateHorseAction(o, owner, b);
    EmitHorseBreath(o, owner, b);
    EmitHorseAttack(o, b);
    EmitHorseExtState(o, owner);
    o->Live = owner->Live;
}

bool IsPegasusMoving(unsigned short action)
{
    return (action >= PLAYER_WALK_MALE && action <= PLAYER_RUN_RIDE_WEAPON) || action == PLAYER_FLY_RIDE ||
           action == PLAYER_FLY_RIDE_WEAPON || action == PLAYER_RAGE_UNI_RUN || action == PLAYER_RAGE_UNI_RUN_ONE_RIGHT;
}

void UpdatePegasus(OBJECT* o, OBJECT* owner, bool force)
{
    if (HideInSafeZone(o, owner, force))
        return;

    FadeMountOnTeleport(o, owner);
    AlignMountedBody(o);
    const auto action = owner->CurrentAction;
    const bool pegasus = o->Type == MODEL_PEGASUS;
    const bool flyingMap = FlyingPegasusMap();
    if (IsPegasusMoving(action))
    {
        SetAction(o, pegasus && flyingMap ? 3 : 2);
        EmitMountDust(o, owner, DustSource::Pegasus);
    }
    else if (action == PLAYER_SKILL_RIDER || action == PLAYER_SKILL_RIDER_FLY)
        SetAction(o, flyingMap ? 7 : 6);
    else if ((action >= PLAYER_ATTACK_FIST && action <= PLAYER_ATTACK_RIDE_CROSSBOW) ||
             IsAliceRideAction_UniDino(action))
    {
        int attackAction = 3;
        if (pegasus)
            attackAction = flyingMap ? 5 : 4;
        SetAction(o, attackAction);
    }
    else
        SetAction(o, pegasus && flyingMap ? 1 : 0);
    o->Velocity = 0.34f;
    o->Live = owner->Live;
}
}  // namespace

bool RiderAttached(const OBJECT* mount)
{
    switch (mount->Type)
    {
        case MODEL_FENRIR_BLACK:
        case MODEL_FENRIR_BLUE:
        case MODEL_FENRIR_RED:
        case MODEL_FENRIR_GOLD:
        case MODEL_DARK_HORSE:
        case MODEL_PEGASUS:
        case MODEL_UNICON:
            return true;
        default:
            return false;
    }
}

void AlignMountedBody(OBJECT* mount)
{
    VectorCopy(mount->Owner->Position, mount->Position);
    VectorCopy(mount->Owner->Angle, mount->Angle);

    if (mount->Type != MODEL_PEGASUS)
        return;
    if (FlyingPegasusMap())
        mount->Position[2] -= 10.f;
    else if (gMapManager.WorldActive != -1)
        mount->Position[2] -= 30.f;
}

void UpdateMountAction(OBJECT* o, OBJECT* owner, BMD* b, bool force)
{
    switch (o->Type)
    {
        case MODEL_FENRIR_BLACK:
        case MODEL_FENRIR_BLUE:
        case MODEL_FENRIR_RED:
        case MODEL_FENRIR_GOLD:
            UpdateFenrir(o, owner, b, force);
            break;
        case MODEL_DARK_HORSE:
            UpdateHorse(o, owner, b, force);
            break;
        case MODEL_PEGASUS:
        case MODEL_UNICON:
            UpdatePegasus(o, owner, force);
            break;
        case MODEL_BUTTERFLY01:
        {
            vec3_t light = {0.4f, 0.6f, 1.f};
            if (SimChance(2))
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, light, 1);
            break;
        }
        case MODEL_HELPER:
            EmitHelperSparks(o, owner);
            break;
    }
}
}
