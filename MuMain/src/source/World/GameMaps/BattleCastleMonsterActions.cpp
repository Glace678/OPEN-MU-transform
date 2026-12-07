// Purpose: Siege creatures, guards and healing stone simulation.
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

namespace
{
void DisableRotationAndClearWeapons(CHARACTER& character)
{
    character.NotRotateOnMagicHit = true;
    character.Weapon[0].Type      = -1;
    character.Weapon[1].Type      = -1;
}

CHARACTER* SpawnCastleNpcCharacter(int key, int openNpcModel, int characterModel, int posX, int posY)
{
    OpenNpc(openNpcModel);
    CHARACTER* character = CreateCharacter(key, characterModel, posX, posY);
    if (!character)
    {
        return NULL;
    }
    DisableRotationAndClearWeapons(*character);
    return character;
}

CHARACTER* SpawnCastleMonsterCharacter(
    int key, EMonsterModelType openModel, int characterModel, int posX, int posY)
{
    OpenMonsterModel(openModel);
    CHARACTER* character = CreateCharacter(key, characterModel, posX, posY);
    if (!character)
    {
        return NULL;
    }
    DisableRotationAndClearWeapons(*character);
    return character;
}

CHARACTER* CreateCrownOrSwitchMonster(EMonsterType type, int posX, int posY, int key)
{
    CHARACTER* character = NULL;
    switch (type)
    {
        case MONSTER_SHIELD:
            character = SpawnCastleNpcCharacter(key, MODEL_NPC_BARRIER, MODEL_NPC_BARRIER, posX, posY);
            if (!character)
            {
                break;
            }
            character->m_bIsSelected          = false;
            character->Object.m_bRenderShadow = false;
            character->Object.Scale           = 1.52f;
            character->Object.LifeTime        = 0;
            break;

        case MONSTER_CROWN:
            character = SpawnCastleNpcCharacter(key, MODEL_NPC_CROWN, MODEL_NPC_CROWN, posX, posY);
            if (!character)
            {
                break;
            }
            character->Object.m_bRenderShadow = false;
            break;

        case MONSTER_CROWN_SWITCH1:
        case MONSTER_CROWN_SWITCH2:
            character = SpawnCastleNpcCharacter(key, MODEL_NPC_CHECK_FLOOR, MODEL_NPC_CHECK_FLOOR, posX, posY);
            if (!character)
            {
                break;
            }
            character->Object.Velocity = character->Object.Position[2];
            if (IsBattleCastleStart() == false)
            {
                character->Object.Position[2] -= 100.f;
            }
            break;

        case MONSTER_CASTLE_GATE_SWITCH:
            character = SpawnCastleNpcCharacter(key, MODEL_NPC_GATE_SWITCH, MODEL_NPC_GATE_SWITCH, posX, posY);
            if (!character)
            {
                break;
            }
            character->Object.Scale = 1.1f;
            break;

        default:
            break;
    }
    return character;
}

CHARACTER* CreateCastleStaffOrCatapult(EMonsterType type, int posX, int posY, int key)
{
    CHARACTER* character = NULL;
    switch (type)
    {
        case MONSTER_GUARD:
            character = SpawnCastleNpcCharacter(key, 77, MODEL_BATTLE_GUARD2, posX, posY);
            if (character)
            {
                character->Object.Scale = 1.1f;
            }
            break;

        case MONSTER_SLINGSHOT_ATTACK:
            character = SpawnCastleNpcCharacter(key, MODEL_NPC_CAPATULT_ATT, MODEL_NPC_CAPATULT_ATT, posX, posY);
            if (character)
            {
                character->Object.m_bRenderShadow = false;
                character->Object.Scale           = 0.8f;
                character->Object.m_fEdgeScale    = 1.03f;
            }
            break;

        case MONSTER_SLINGSHOT_DEFENSE:
            character = SpawnCastleNpcCharacter(key, MODEL_NPC_CAPATULT_DEF, MODEL_NPC_CAPATULT_DEF, posX, posY);
            if (character)
            {
                character->Object.m_bRenderShadow = false;
                character->Object.Scale           = 0.8f;
                character->Object.m_fEdgeScale    = 1.03f;
            }
            break;

        case MONSTER_SENIOR:
            character = SpawnCastleNpcCharacter(key, MODEL_NPC_SENATUS, MODEL_NPC_SENATUS, posX, posY);
            if (character)
            {
                character->Object.Scale = 1.1f;
            }
            break;

        case MONSTER_GUARDSMAN:
            character = SpawnCastleNpcCharacter(key, MODEL_NPC_CLERK, MODEL_NPC_CLERK, posX, posY);
            if (character)
            {
                character->Object.Scale   = 1.f;
                character->Object.SubType = rand() % 2 + 10;
            }
            break;

        default:
            break;
    }
    return character;
}

CHARACTER* CreateSiegeFortificationMonster(EMonsterType type, int posX, int posY, int key)
{
    CHARACTER* character = NULL;
    switch (type)
    {
        case MONSTER_CASTLE_GATE1:
            character = SpawnCastleMonsterCharacter(
                key, MONSTER_MODEL_CASTLE_GATE1, MODEL_CASTLE_GATE1, posX, posY);
            if (character)
            {
                character->Object.Scale           = 1.0f;
                character->Object.m_bRenderShadow = false;
            }
            break;

        case MONSTER_LIFE_STONE:
            character = SpawnCastleMonsterCharacter(
                key, MONSTER_MODEL_LIFE_STONE, MODEL_LIFE_STONE, posX, posY);
            if (character)
            {
                character->Object.Scale           = 1.0f;
                character->Object.m_bRenderShadow = false;
                character->Object.BlendMesh       = 3;
                CreateEffect(
                    MODEL_AURORA, character->Object.Position, character->Object.Angle,
                    character->Object.Light, 0, &character->Object, 120);
            }
            break;

        case MONSTER_GUARDIAN_STATUE:
            character = SpawnCastleMonsterCharacter(
                key, MONSTER_MODEL_GUARDIAN_STATUE, MODEL_GUARDIAN_STATUE, posX, posY);
            if (character)
            {
                character->Object.Scale           = 1.f;
                character->Object.m_fEdgeScale    = 1.03f;
                character->Object.m_bRenderShadow = false;
                character->Object.HiddenMesh      = -2;
                if (IsBattleCastleStart())
                {
                    character->Object.HiddenMesh = -1;
                }
                CreateEffect(
                    MODEL_AURORA, character->Object.Position, character->Object.Angle,
                    character->Object.Light, 0, &character->Object, 120);
            }
            break;

        case MONSTER_CANON_TOWER:
            character = SpawnCastleMonsterCharacter(
                key, MONSTER_MODEL_CANON_TOWER, MODEL_CANON_TOWER, posX, posY);
            if (character)
            {
                character->Object.Scale           = 1.f;
                character->Object.m_fEdgeScale    = 1.04f;
                character->Object.m_bRenderShadow = false;
                if (IsBattleCastleStart())
                {
                    character->Object.HiddenMesh = -1;
                }
                else
                {
                    character->Object.HiddenMesh = -2;
                }
                character->Object.HiddenMesh = -1;
            }
            break;

        default:
            break;
    }
    return character;
}

CHARACTER* CreateSiegeFieldUnitMonster(EMonsterType type, int posX, int posY, int key)
{
    CHARACTER* character = NULL;
    switch (type)
    {
        case MONSTER_TRAP:
            character = CreateCharacter(key, 11, posX, posY);
            if (character)
            {
                character->NotRotateOnMagicHit    = true;
                character->Object.m_bRenderShadow = false;
            }
            break;

        case MONSTER_GUARDIAN:
            character = SpawnCastleMonsterCharacter(
                key, MONSTER_MODEL_GUARDIAN_STATUE, MODEL_GUARDIAN_STATUE, posX, posY);
            if (character)
            {
                character->Object.Scale           = 1.f;
                character->Object.m_bRenderShadow = false;
            }
            break;

        case MONSTER_BATTLE_GUARD1:
            character = SpawnCastleMonsterCharacter(
                key, MONSTER_MODEL_BATTLE_GUARD1, MODEL_BATTLE_GUARD1, posX, posY);
            if (character)
            {
                character->Object.Scale = 1.f;
            }
            break;

        case MONSTER_BATTLE_GUARD2:
            character = SpawnCastleMonsterCharacter(
                key, MONSTER_MODEL_BATTLE_GUARD2, MODEL_BATTLE_GUARD2, posX, posY);
            if (character)
            {
                character->Object.Scale   = 1.f;
                character->Object.SubType = 30;
            }
            break;

        default:
            break;
    }
    return character;
}

void UpdateBattleGuardAi(OBJECT* object)
{
    constexpr float engageRange = 500.f;
    if (object->AI == GUARD_STOP)
    {
        object->AttackPoint[0] = 0;
        if (CalcDistanceChrToChr(object, 1, engageRange) || runtime.guardAi == GUARD_ATTACK_READY)
        {
            SetAction(object, 4);
            runtime.guardAi        = GUARD_ATTACK_READY;
            object->AI             = GUARD_READY;
            object->AttackPoint[0] = 300;
        }
    }

    const bool shouldReevaluate = object->CurrentAction != MONSTER01_SHOCK && object->AI != GUARD_STOP
        && (object->AttackPoint[0] < 0 || runtime.guardAi == GUARD_STOP);
    if (shouldReevaluate)
    {
        if (CalcDistanceChrToChr(object, 1, engageRange))
        {
            object->AttackPoint[0] = 300;
            runtime.guardAi        = GUARD_ATTACK_READY;
        }
        else
        {
            SetAction(object, 0);
            object->AI      = GUARD_STOP;
            runtime.guardAi = GUARD_STOP;
        }
    }
    object->AttackPoint[0]--;
}
}

CHARACTER* CreateBattleCastleMonster(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    if (gMapManager.InBattleCastle() == false)
        return NULL;

    switch (Type)
    {
        case MONSTER_SHIELD:
        case MONSTER_CROWN:
        case MONSTER_CROWN_SWITCH1:
        case MONSTER_CROWN_SWITCH2:
        case MONSTER_CASTLE_GATE_SWITCH:
            return CreateCrownOrSwitchMonster(Type, PositionX, PositionY, Key);

        case MONSTER_GUARD:
        case MONSTER_SLINGSHOT_ATTACK:
        case MONSTER_SLINGSHOT_DEFENSE:
        case MONSTER_SENIOR:
        case MONSTER_GUARDSMAN:
            return CreateCastleStaffOrCatapult(Type, PositionX, PositionY, Key);

        case MONSTER_CASTLE_GATE1:
        case MONSTER_LIFE_STONE:
        case MONSTER_GUARDIAN_STATUE:
        case MONSTER_CANON_TOWER:
            return CreateSiegeFortificationMonster(Type, PositionX, PositionY, Key);

        case MONSTER_TRAP:
        case MONSTER_GUARDIAN:
        case MONSTER_BATTLE_GUARD1:
        case MONSTER_BATTLE_GUARD2:
            return CreateSiegeFieldUnitMonster(Type, PositionX, PositionY, Key);

        default:
            return NULL;
    }
}

bool SettingBattleCastleMonsterLinkBone(CHARACTER* c, int Type)
{
    switch (Type)
    {
        case MODEL_NPC_CAPATULT_ATT:
            Vector(-200.f, -50.f, -100.f, c->Object.BoundingBoxMin);
            Vector(200.f, 50.f, 100.f, c->Object.BoundingBoxMax);
            break;

        case MODEL_CASTLE_GATE1:
            Vector(-140.f, -140.f, 0.f, c->Object.BoundingBoxMin);
            Vector(140.f, 140.f, 300.f, c->Object.BoundingBoxMax);
            c->SwordCount = 0;
            return true;
    }

    return false;
}

bool StopBattleCastleMonster(CHARACTER* c, OBJECT* o)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_BATTLE_GUARD1:
        case MONSTER_BATTLE_GUARD2:
            if (o->CurrentAction == 5)
            {
                o->PriorAction         = 4;
                o->PriorAnimationFrame = 0.f;
                o->CurrentAction       = 4;
                o->AnimationFrame      = 0.f;

                runtime.guardAi       = GUARD_ATTACK_READY;
                o->AI             = GUARD_READY;
                o->AttackPoint[0] = 300;
                return true;
            }
            else if (o->CurrentAction == 4)
            {
                o->PriorAction         = 4;
                o->PriorAnimationFrame = 0.f;
                o->CurrentAction       = 4;
                o->AnimationFrame      = 0.f;
                return true;
            }
            else if (o->CurrentAction == 2)
            {
                o->PriorAction         = 4;
                o->PriorAnimationFrame = 0.f;
                o->CurrentAction       = 4;
                o->AnimationFrame      = 0.f;
                return true;
            }
            else if (o->CurrentAction == 0)
            {
                o->PriorAction         = 0;
                o->PriorAnimationFrame = 0.f;
                o->CurrentAction       = 0;
                o->AnimationFrame      = 0.f;
                return true;
            }
            return false;

        case MONSTER_SLINGSHOT_ATTACK:
        case MONSTER_SLINGSHOT_DEFENSE:
            SetAction(o, 0);
            return true;

        case MONSTER_CASTLE_GATE1: {
            if (g_isCharacterBuff(o, eBuff_CastleGateIsOpen))
            {
                c->m_bIsSelected = false;
                SetAction(o, 2);
            }
            else
            {
                c->m_bIsSelected = true;
                SetAction(o, 0);
            }
        }
            return true;
    }
    return false;
}

bool MoveBattleCastleMonster(CHARACTER* c, OBJECT* o)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_CROWN:
            o->Position[2]     = RequestTerrainHeight(o->Position[0], o->Position[1]) + 200.f;
            runtime.crownActive = g_isCharacterBuff(o, eBuff_CastleCrown);
            c->m_bIsSelected   = runtime.crownActive;
            break;

        case MONSTER_CASTLE_GATE1:
            runtime.gatePresent = true;
            break;

        case MONSTER_GUARDIAN_STATUE:
            o->HiddenMesh    = -1;
            c->m_bIsSelected = true;
            if (IsBattleCastleStart() == false)
            {
                o->HiddenMesh    = -2;
                c->m_bIsSelected = false;
            }
            break;

        case MONSTER_BATTLE_GUARD1:
        case MONSTER_BATTLE_GUARD2:
            UpdateBattleGuardAi(o);
            break;

        case MONSTER_LIFE_STONE:
            if (c->m_byFriend == 128)
            {
                runtime.lifeStonePosition[0] = o->Position[0];
                runtime.lifeStonePosition[1] = o->Position[1];
            }
            break;
    }
    return false;
}

bool SetCurrentAction_BattleCastleMonster(CHARACTER* c, OBJECT* o)
{
    switch (o->Type)
    {
        case 11:
            break;

        case MODEL_BATTLE_GUARD1:
        case MODEL_BATTLE_GUARD2:
            o->AI = GUARD_ATTACK;
            SetAction(o, 5);
            return true;
    }
    return false;
}

bool AttackEffect_BattleCastleMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    CHARACTER* tc = NULL;
    OBJECT*    to = NULL;
    vec3_t     Light;
    vec3_t     p, Position;

    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);
    if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
    {
        tc = &CharactersClient[c->TargetCharacter];
        to = &tc->Object;
    }

    switch (c->MonsterIndex)
    {
        case MONSTER_TRAP:
            if (c->CheckAttackTime(5))
            {
                VectorCopy(o->Position, Position);
                Position[2] += 500.f;
                CreateEffect(MODEL_BATTLE_GUARD2, Position, o->Angle, o->Light, 0);
                c->SetLastAttackEffectTime();
            }
            return true;

        case MONSTER_CANON_TOWER:
            if (rand_fps_check(1))
            {
                CreateEffect(BITMAP_JOINT_FORCE, o->Position, o->Angle, o->Light);
            }
            return true;
    }
    return false;
}

void CreateGuardStoneHealingVisual(CHARACTER* c, float Range)
{
    OBJECT* o        = &c->Object;
    bool    bHealing = false;

    if (g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
    {
        for (int i = 0; i < 4; ++i)
        {
            if (InArea(g_fGuardStoneLocation[i][0], g_fGuardStoneLocation[i][1], o->Position, Range))
            {
                bHealing = true;
                break;
            }
        }
    }
    else  //if ( (o->State&STATE_REGIMENT_ATTACK)==STATE_REGIMENT_ATTACK )
    {
        if (runtime.lifeStonePosition[0] != 0.f && runtime.lifeStonePosition[1] != 0.f &&
            Hero->GuildMarkIndex == c->GuildMarkIndex)
        {
            if (InArea(runtime.lifeStonePosition[0], runtime.lifeStonePosition[1], o->Position, Range))
            {
                bHealing = true;
            }
        }
    }

    if (bHealing && runtime.lastHealingParticle < WorldTime - HealingParticleInterval)
    {
        runtime.lastHealingParticle = WorldTime;
        CreateParticle(BITMAP_PLUS, o->Position, o->Angle, o->Light);
    }
}

bool MoveBattleCastleMonsterVisual(OBJECT* o, BMD* b)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    float  Luminosity;
    vec3_t Light;

    switch (o->Type)
    {
        case 11:
            //            o->HiddenMesh = -2;
            break;

        case MODEL_NPC_CROWN:
            o->HiddenMesh = -1;
            if (IsBattleCastleStart())
            {
                if (runtime.crownActive == false)
                {
                    o->HiddenMesh = -2;
                }
            }
            break;

        case MODEL_CASTLE_GATE1:
            o->Angle[2] = 0.f;
            return true;

        case MODEL_GUARDIAN_STATUE:
            o->Angle[2] = 0.f;

            Luminosity = sinf(WorldTime * 0.0005) * 0.58f + 0.42f;
            Vector(Luminosity * 0.2f, Luminosity * 0.7f, Luminosity * 1.f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
            return true;

        case MODEL_GREAT_DRAKAN:
            o->Angle[2] = 0.f;
            return true;

        case MODEL_BATTLE_GUARD1:
            o->Angle[2] = 0.f;
            return true;

        case MODEL_BATTLE_GUARD2:
            o->Angle[2] = 0.f;
            return true;

        case MODEL_GOLDEN_GOBLIN:
            o->Angle[2] = 0.f;
            return true;

        case MODEL_CANON_TOWER:
            o->Angle[2] = 45.f;
            return true;
    }

    return false;
}
}
