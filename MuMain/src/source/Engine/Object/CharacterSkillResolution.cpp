// Resolve the local and targeted visual consequences of completed character attacks.
// Called synchronously by the character pipeline; traversal and random draws retain their original order.
#include "stdafx.h"
#include "Engine/Object/CharacterPipelineInternal.h"
#include "I18N/All.h"
#include "Audio/DSPlaySound.h"
#include "Core/Input/Input.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "GameLogic/Social/PartyManager.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneCore.h"
#include "World/MapInfra/w_MapHeaders.h"
#include <array>
#include <list>


namespace
{
struct FinishedAttackScratch
{
    CHARACTER* character;
    OBJECT* object;
    BMD* model;
    vec3_t& relative;
    vec3_t& position;
    vec3_t& light;
    float& luminosity;
};

void FinishSummonLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 3, o);
}

void FinishRagefulBlowLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    {
        o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
        o->WeaponLevel = (BYTE)c->Weapon[0].Level;
        CreateEffect(MODEL_SKILL_FURY_STRIKE, o->Position, o->Angle, o->Light, 0, o, o->PKKey,
                     FindHotKey((c->Skill)));
        PlayBuffer(SOUND_FURY_STRIKE1);
    }
}

void FinishStrikeOfDestructionLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
    o->WeaponLevel = (BYTE)c->Weapon[0].Level;
    Vector(0.f, 0.f, 0.f, o->Light);
    o->Light[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
    o->Light[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
    o->Light[2] = o->Position[2];
    CreateEffect(MODEL_BLOW_OF_DESTRUCTION, o->Position, o->Angle, o->Light, 0, o);
    PlayBuffer(SOUND_SKILL_BLOWOFDESTRUCTION);
}

void FinishFireSlashLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
    o->WeaponLevel = (BYTE)c->Weapon[0].Level;
}

void FinishPowerSlashLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
    o->WeaponLevel = (BYTE)c->Weapon[0].Level;
}

void FinishSwellLifeLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        vec3_t Angle  = {0.0f, 0.0f, 0.0f};
        int    iCount = 36;
        for (int i = 0; i < iCount; ++i)
        {
            Angle[0] = -10.f;
            Angle[1] = 0.f;
            Angle[2] = i * 10.f;
            vec3_t Position;
            VectorCopy(o->Position, Position);
            Position[2] += 100.f;
            CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 2, o, 60.f, 0, 0);

            if ((i % 20) == 0)
            {
                CreateEffect(BITMAP_MAGIC + 1, o->Position, Angle, o->Light, 4, o);
            }
        }
    }
        PlayBuffer(SOUND_SWELLLIFE);
}

void FinishStunLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    //            CreateEffect ( MODEL_STUN_STONE, o->Position, o->Angle, o->Light, 1 );
    CreateJoint(BITMAP_FLASH, o->Position, o->Position, o->Angle, 7, NULL);

    PlayBuffer(SOUND_BMS_STUN);
}

void FinishRemovalStunLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        if (c->TargetCharacter != -1)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;
            if (to != o)
            {
                VectorCopy(to->Position, Position);
                Position[2] += 1200.f;
                CreateJoint(BITMAP_FLASH, Position, Position, to->Angle, 0, to, 120.f);

                PlayBuffer(SOUND_BMS_STUN_REMOVAL);
            }
        }
    }
}

void FinishManaLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    {
        vec3_t Angle  = {0.0f, 0.0f, 0.0f};
        int    iCount = 36;

        for (int i = 0; i < iCount; ++i)
        {
            Angle[0] = -10.f;
            Angle[1] = 0.f;
            Angle[2] = i * 10.f;
            vec3_t Position;
            VectorCopy(o->Position, Position);
            Position[2] += 100.f;
            CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 21, o, 60.f, 0, 0);
            if ((i % 20) == 0)
                CreateEffect(BITMAP_MAGIC + 1, o->Position, Angle, Light, 10, o);
        }
    }
        PlayBuffer(SOUND_BMS_MANA);
}

void FinishInvisibleLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    {
        if (c->TargetCharacter != -1)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;

            DeleteJoint(MODEL_SPEARSKILL, to, 4);
            DeleteJoint(MODEL_SPEARSKILL, to, 9);
            //				if(to != o)
            //				{
            CreateEffect(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 6, to);
            PlayBuffer(SOUND_BMS_INVISIBLE);
            //				}
        }
    }
}

void FinishRemovalInvisibleLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        if (c->TargetCharacter != -1)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;

            if (to != o)
            {
                VectorCopy(to->Position, Position);
                Position[2] += 1200.f;
                CreateJoint(BITMAP_FLASH, Position, Position, to->Angle, 1, to, 120.f);

                PlayBuffer(SOUND_BMS_STUN_REMOVAL);
            }
        }
    }
}

void FinishRemovalBuffLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        vec3_t Angle;
        vec3_t Position;
        VectorCopy(o->Position, Position);
        Position[2] += 100.f;

        std::list<eBuffState> bufflist;

        //debuff
        bufflist.push_back(eDeBuff_Poison);
        bufflist.push_back(eDeBuff_Freeze);
        bufflist.push_back(eDeBuff_Harden);
        bufflist.push_back(eDeBuff_Defense);
        bufflist.push_back(eDeBuff_Stun);
        bufflist.push_back(eDeBuff_Sleep);
        bufflist.push_back(eDeBuff_BlowOfDestruction);

        //buff
        bufflist.push_back(eBuff_Life);
        bufflist.push_back(eBuff_Attack);
        bufflist.push_back(eBuff_Defense);
        bufflist.push_back(eBuff_AddAG);
        bufflist.push_back(eBuff_Cloaking);
        bufflist.push_back(eBuff_AddSkill);
        bufflist.push_back(eBuff_WizDefense);
        bufflist.push_back(eBuff_AddCriticalDamage);
        bufflist.push_back(eBuff_CrywolfAltarOccufied);

        g_CharacterUnRegisterBuffList(o, bufflist);

        Vector(0.f, 0.f, 45.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 5, o, 170.0f);
        Position[2] -= 10.f;
        Vector(0.f, 0.f, 135.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 6, o, 170.0f);
        Position[2] -= 10.f;
        Vector(0.f, 0.f, 225.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 7, o, 170.0f);

        Vector(0.f, 0.f, 90.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 5, o, 170.0f);
        Position[2] -= 10.f;
        Vector(0.f, 0.f, 180.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 6, o, 170.0f);
        Position[2] -= 10.f;
        Vector(0.f, 0.f, 270.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 7, o, 170.0f);
    }

        PlayBuffer(SOUND_BMS_MAGIC_REMOVAL);
}

void FinishImproveAgLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    {
        vec3_t Angle = {-45.f, 0.f, 45.f};
        vec3_t Light = {1.f, 1.f, 1.f};
        vec3_t Position;

        Position[0] = o->Position[0] + sinf(45 * 0.1f) * 80.f;
        Position[1] = o->Position[1] + cosf(45 * 0.1f) * 80.f;
        Position[2] = o->Position[2] + 300;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Position, Angle, 10, o, 15.f);
        Angle[2] = 405.f;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Position, Angle, 10, o, 15.f);

        Angle[2]    = 225.f;
        Position[0] = o->Position[0] + cosf(225 * 0.1f) * 80.f;
        Position[1] = o->Position[1] + sinf(225 * 0.1f) * 80.f;
        Position[2] = o->Position[2] + 300;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Position, Angle, 10, o, 15.f);
        Angle[2] = 450.f;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Position, Angle, 10, o, 15.f);
    }
        PlayBuffer(SOUND_SWELLLIFE);
}

void FinishAddCriticalLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 0.6f, 0.3f, Light);
    if (c->Weapon[0].Type != MODEL_ARROWS)
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
    }
    if (c->Weapon[1].Type != MODEL_BOLT &&
        (c->Weapon[1].Type < MODEL_SHIELD || c->Weapon[1].Type >= MODEL_SHIELD + MAX_ITEM_INDEX))
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[1].LinkBone], p, Position, true);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
    }
    PlayBuffer(SOUND_CRITICAL, o);
}

void FinishPartyTeleportLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 2, o);
    CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light, 3);

    PlayBuffer(SOUND_PART_TELEPORT, o);
}

void FinishThunderStrikeLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    CalcAddPosition(o, 0.f, -90.f, -50.f, Position);
    if (o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH)
    {
        Position[2] += 80.f;
    }
    else if (o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH)
    {
        Position[2] += 40.f;
    }

    CreateEffect(BITMAP_FLARE_FORCE, Position, o->Angle, o->Light, 0, o);

    PlayBuffer(SOUND_ELEC_STRIKE, o);
}

void FinishRiderLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    CreateEffect(BITMAP_SHOTGUN, o->Position, o->Angle, o->Light, 0, o, o->PKKey, CurrentSkill);

    PlayBuffer(SOUND_SKILL_SWORD3);
}

void FinishTwistingSlashLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
    o->WeaponLevel = (BYTE)c->Weapon[0].Level;
    CreateEffect(MODEL_SKILL_WHEEL1, o->Position, o->Angle, o->Light, 0, o, o->PKKey,
                 FindHotKey((c->Skill)));

    if (SceneFlag != LOG_IN_SCENE)
        PlayBuffer(SOUND_SKILL_SWORD4);

    c->PostMoveProcess_Active(g_iLimitAttackTime);
}

void FinishHellFireLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 0, o, o->PKKey, FindHotKey((c->Skill)));
    CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light);

    if (gMapManager.InHellas() == true)
    {
        AddWaterWave((c->PositionX), (c->PositionY), 2, -1500);
    }

    PlayBuffer(SOUND_HELLFIRE);
}

void FinishNovaLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 1, o);
    StopBuffer(SOUND_NUKE1, true);
    PlayBuffer(SOUND_NUKE2);
}

void FinishDecayLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Position[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
    Position[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);

    Vector(0.8f, 0.5f, 0.1f, Light);
    CreateEffect(MODEL_FIRE, Position, o->Angle, Light, 6, NULL, 0);
    CreateEffect(MODEL_FIRE, Position, o->Angle, Light, 6, NULL, 0);
    PlayBuffer(SOUND_DEATH_POISON1);

    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
}

void FinishIceStormLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    {
        vec3_t TargetPosition, Pos;
        TargetPosition[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
        TargetPosition[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
        TargetPosition[2] = RequestTerrainHeight(TargetPosition[0], TargetPosition[1]);

        for (int i = 0; i < 10; ++i)
        {
            Pos[0] = TargetPosition[0];
            Pos[1] = TargetPosition[1];
            Pos[2] = TargetPosition[2] + (rand() % 50) * i;
            CreateEffect(MODEL_BLIZZARD, Pos, o->Angle, Light, 0, NULL, i + 1);
        }
        if (c == Hero)
        {
            ++CharacterMachine->PacketSerial;
        }

        PlayBuffer(SOUND_SUDDEN_ICE1);
    }
}

void FinishFlameLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    Position[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
    Position[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);
    CreateEffect(BITMAP_FLAME, Position, o->Angle, o->Light, 0, o, o->PKKey, FindHotKey(AT_SKILL_FLAME));

    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
    if (SceneFlag != LOG_IN_SCENE)
        PlayBuffer(SOUND_FLAME);
}

void FinishStormLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    CreateEffect(MODEL_STORM, o->Position, o->Angle, Light, 0, o, o->PKKey, FindHotKey(AT_SKILL_STORM));
    PlayBuffer(SOUND_STORM);
}

void FinishFireScreamLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    {
        int     SkillIndex = FindHotKey((c->Skill));
        OBJECT* pObj       = o;
        vec3_t  ap, P, dp;
        float   BkO = pObj->Angle[2];

        VectorCopy(pObj->Position, ap);
        CreateEffect(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);
        CreateEffect(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);

        Vector(80.f, 0.f, 0.f, P);

        pObj->Angle[2] += 10.f;

        AngleMatrix(pObj->Angle, pObj->Matrix);
        VectorRotate(P, pObj->Matrix, dp);
        VectorAdd(dp, pObj->Position, pObj->Position);
        CreateEffect(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);
        CreateEffect(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);

        VectorCopy(ap, pObj->Position);
        VectorCopy(pObj->Position, ap);
        Vector(-80.f, 0.f, 0.f, P);
        pObj->Angle[2] -= 20.f;

        AngleMatrix(pObj->Angle, pObj->Matrix);
        VectorRotate(P, pObj->Matrix, dp);
        VectorAdd(dp, pObj->Position, pObj->Position);
        CreateEffect(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);
        CreateEffect(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);
        VectorCopy(ap, pObj->Position);
        pObj->Angle[2] = BkO;

        if ((c->Helper.Type >= MODEL_HORN_OF_UNIRIA && c->Helper.Type <= MODEL_DARK_HORSE_ITEM) && !c->SafeZone)
        {
            SetAction(o, PLAYER_ATTACK_RIDE_STRIKE);
        }
        else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
        {
            SetAction(o, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
        }
        else
        {
            SetAction(o, PLAYER_ATTACK_STRIKE);
        }

        PlayBuffer(SOUND_FIRE_SCREAM);
    }
}

void FinishFlashLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    CalcAddPosition(o, -20.f, -90.f, 100.f, Position);
    CreateEffect(BITMAP_BOSS_LASER, Position, o->Angle, Light, 0, o, o->PKKey, FindHotKey(AT_SKILL_FLASH));
    PlayBuffer(SOUND_FLASH);
}

void FinishBlastLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    Position[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
    Position[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);
    {
        int SkillIndex = FindHotKey((c->Skill));
        CreateEffect(MODEL_SKILL_BLAST, Position, o->Angle, o->Light, 0, o, o->PKKey, SkillIndex);
        CreateEffect(MODEL_SKILL_BLAST, Position, o->Angle, o->Light, 0, o, o->PKKey, SkillIndex);
    }

    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
}

void FinishInfernoLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateInferno(o->Position);
    CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light, 0, o, o->PKKey,
                 FindHotKey(c->Skill));

    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
}

void FinishEvilSpiritLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    vec3_t Position;
    VectorCopy(o->Position, Position);
    Position[2] += 100.f;

    for (int i = 0; i < 4; i++)
    {
        vec3_t Angle;
        Vector(0.f, 0.f, i * 90.f, Angle);

        int SkillIndex = FindHotKey((c->Skill));
        CreateJoint(BITMAP_JOINT_SPIRIT, Position, o->Position, Angle, 0, o, 80.f, o->PKKey, SkillIndex,
                    o->m_bySkillSerialNum);
        CreateJoint(BITMAP_JOINT_SPIRIT, Position, o->Position, Angle, 0, o, 20.f);
    }
    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
    PlayBuffer(SOUND_EVIL);
}

bool IsPlasmaStormSecondaryTarget(CHARACTER* target)
{
    if (target->Object.Live != TRUE)
        return false;
    if (target->Object.Kind == KIND_MONSTER)
        return target->Object.CurrentAction != MONSTER01_DIE;
    return target->Object.Kind == KIND_PLAYER && target->Object.CurrentAction != PLAYER_DIE1 &&
           CheckAttack_Fenrir(target) == true && CInput::Instance().IsKeyDown(VK_LCONTROL);
}

void EmitPlasmaStormTargetJoints(OBJECT* caster, OBJECT* target, vec3_t position, int fenrirType, int accent)
{
    vec3_t angle;
    for (int i = 0; i < 2; ++i)
    {
        CalcAddPosition(caster, 0.f, -140.f, 130.f, position);
        Vector((float)(rand() % 360), 0.0f, (float)(rand() % 360), angle);
        CreateJoint(MODEL_FENRIR_SKILL_THUNDER, position, target->Position, angle, fenrirType, target, 100.f);
        CreateJoint(MODEL_FENRIR_SKILL_THUNDER, position, target->Position, angle, accent + fenrirType, target, 80.f);
    }
}

void FinishPlasmaStormFenrirLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    PlayBuffer(SOUND_FENRIR_SKILL);
    OBJECT* targets[MAX_FENRIR_SKILL_MONSTER_NUM];
    int targetCount = 0;
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        auto* target = &CharactersClient[i];
        if (!IsPlasmaStormSecondaryTarget(target))
            continue;
        const float dx = c->Object.Position[0] - target->Object.Position[0];
        const float dy = c->Object.Position[1] - target->Object.Position[1];
        const float distance = sqrtf(dx * dx + dy * dy) / TERRAIN_SCALE;
        if (!(distance <= gSkillManager.GetSkillDistance(AT_SKILL_PLASMA_STORM_FENRIR)))
            continue;
        targets[targetCount++] = &target->Object;
        if (targetCount >= 10)
            break;
    }

    // Historical frame sequence consumes this sample even without a selected target.
    (void)(rand() % 360);
    if (!(c->m_iFenrirSkillTarget != -1 && c->m_iFenrirSkillTarget < MAX_CHARACTERS_CLIENT))
        return;

    const auto fenrirType = GetFenrirType(c);
    EmitPlasmaStormTargetJoints(o, &CharactersClient[c->m_iFenrirSkillTarget].Object, Position, fenrirType, 3);
    for (int i = 0; i < targetCount; ++i)
        EmitPlasmaStormTargetJoints(o, targets[i], Position, fenrirType, 4);

    vec3_t vAngle;
    for (int k = 0; k < 6; k++)
    {
        CalcAddPosition(o, 0.f, 10.f + (rand() % 40 - 20), 130.f, Position);
        Vector((float)(rand() % 360), 0.0f, (float)(rand() % 360), vAngle);
        CreateJoint(BITMAP_FLARE_FORCE, Position, Position, vAngle, 11 + fenrirType, NULL, 60.f);
    }
}

void FinishRushLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    CreateEffect(MODEL_SWORD_FORCE, o->Position, o->Angle, Light, 0, o);
    PlayBuffer(SOUND_BCS_RUSH);
}

void FinishOccupyLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    {
        CreateEffect(MODEL_SWORD_FORCE, o->Position, o->Angle, Light, 2, o);
        PlayBuffer(SOUND_BCS_RUSH);
    }
}

void FinishBrandOfSkillLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);
    if (c->Weapon[0].Type != MODEL_ARROWS)
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
    }
    if (c->Weapon[1].Type != MODEL_BOLT &&
        (c->Weapon[1].Type < MODEL_SHIELD || c->Weapon[1].Type >= MODEL_SHIELD + MAX_ITEM_INDEX))
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[1].LinkBone], p, Position, true);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
    }
    CreateEffect(MODEL_MANA_RUNE, o->Position, o->Angle, o->Light);

    PlayBuffer(SOUND_BCS_BRAND_OF_SKILL);
}

void FinishAliceBerserkerLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    Vector(1.0f, 0.1f, 0.2f, Light);
    CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, Light, 11, o);
    CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, Light, 0, o);
    CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT2, o->Position, o->Angle, Light, 0, o);
    PlayBuffer(SOUND_SKILL_BERSERKER);
}

void FinishAliceWeaknessLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    Vector(2.0f, 0.1f, 0.1f, Light);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 7.0f);
    Vector(2.0f, 0.4f, 0.3f, Light);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 2.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 1.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 0.2f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 0.1f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT2, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT22, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT222, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0,
                 0.6f);
    Vector(1.4f, 0.2f, 0.2f, Light);
    CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.5f);
    CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 1.f);
    PlayBuffer(SOUND_SKILL_WEAKNESS);
}

void FinishAliceEnervationLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    Vector(0.25f, 1.0f, 0.7f, Light);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 7.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 2.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 1.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 0.2f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 0.1f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT2, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT22, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT222, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0,
                 0.6f);
    CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.5f);
    CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 1.f);
    PlayBuffer(SOUND_SKILL_ENERVATION);
}

void FinishFlameStrikeLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    {
        //DeleteEffect(MODEL_EFFECT_FLAME_STRIKE, o, 0);
        CreateEffect(MODEL_EFFECT_FLAME_STRIKE, o->Position, o->Angle, o->Light, 0, o);
        PlayBuffer(SOUND_SKILL_FLAME_STRIKE);
    }
}

void FinishGiganticStormLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    {
        vec34_t Matrix;
        vec3_t  vAngle, vDirection, vPosition;
        float   fAngle;
        for (int i = 0; i < 5; ++i)
        {
            Vector(0.f, 200.f, 0.f, vDirection);
            fAngle = o->Angle[2] + i * 72.f;
            Vector(0.f, 0.f, fAngle, vAngle);
            AngleMatrix(vAngle, Matrix);
            VectorRotate(vDirection, Matrix, vPosition);
            VectorAdd(vPosition, o->Position, vPosition);

            CreateEffect(BITMAP_JOINT_THUNDER, vPosition, o->Angle, o->Light);
        }
        PlayBuffer(SOUND_SKILL_GIGANTIC_STORM);
    }
}

void FinishLightningShockLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    {
        // 				CHARACTER *tc = &CharactersClient[c->TargetCharacter];
        // 				OBJECT *to = &tc->Object;
        //
        // 				CreateEffect(MODEL_LIGHTNING_SHOCK, to->Position, to->Angle, to->Light, 2, to);
        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);

        CreateEffect(MODEL_LIGHTNING_SHOCK, o->Position, o->Angle, vLight, 0, o);
        PlayBuffer(SOUND_SKILL_LIGHTNING_SHOCK);
    }
}

void FinishKillingBlowLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    {
        o->Angle[2]       = CreateAngle2D(o->Position, c->TargetPosition);
        o->m_sTargetIndex = c->TargetCharacter;
    }
}

void FinishBeastUppercutLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    {
        o->m_sTargetIndex = c->TargetCharacter;
    }
}

void FinishTripleShotTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateArrows(c, o, NULL, FindHotKey((c->Skill)), 1);
}

void FinishPenetrationTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateArrows(c, o, NULL, FindHotKey((c->Skill)), 0, (c->Skill));
}

void FinishIceArrowTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateArrows(c, o, NULL, FindHotKey((c->Skill)), 0, (c->Skill));
}

void FinishDeepimpactTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateArrows(c, o, to, FindHotKey((c->Skill)), 0, (c->Skill));
    PlayBuffer(SOUND_BCS_DEEP_IMPACT);
}

void FinishHealingTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* to = &target->Object;
    CreateEffect(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 1, to);
}

void FinishDefenseTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    if (c->SkillSuccess)
    {
        if (g_isCharacterBuff(o, eBuff_Cloaking))
        {
            return;
        }

        CreateEffect(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 2, to);

        if (!g_isCharacterBuff(to, eBuff_Defense))
        {
            g_CharacterRegisterBuff(to, eBuff_Defense);

            for (int j = 0; j < 5; ++j)
            {
                CreateJoint(MODEL_SPEARSKILL, to->Position, to->Position, to->Angle, 4, to, 20.0f, -1,
                            0, 0, c->TargetCharacter);
            }
        }
        else if (!SearchJoint(MODEL_SPEARSKILL, to, 4) && !SearchJoint(MODEL_SPEARSKILL, to, 9))
        {
            for (int j = 0; j < 5; ++j)
            {
                CreateJoint(MODEL_SPEARSKILL, to->Position, to->Position, to->Angle, 4, to, 20.0f, -1,
                            0, 0, c->TargetCharacter);
            }
        }
    }
}

void FinishAttackTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;
    CreateEffect(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 3, to);
    if (c->SkillSuccess)
    {
        g_CharacterRegisterBuff(to, eBuff_Attack);
    }
}

void FinishIceTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    auto* to = &target->Object;
    CreateEffect(MODEL_ICE, to->Position, o->Angle, Light);

    for (int i = 0; i < 5; i++)
        CreateEffect(MODEL_ICE_SMALL, to->Position, o->Angle, o->Light);

    if (c->SkillSuccess)
    {
        if (!g_isCharacterBuff(to, eDeBuff_Freeze))
        {
            g_CharacterRegisterBuff(to, eDeBuff_Freeze);
        }
    }
    PlayBuffer(SOUND_ICE);
}

void FinishSoulBarrierTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    if (o->Type == MODEL_DARK_PHEONIX_SHIELD)
    {
        g_CharacterRegisterBuff(o, eBuff_WizDefense);
    }
    else
    {
        if (g_isCharacterBuff(to, eBuff_Cloaking))
            return;
        g_CharacterRegisterBuff(to, eBuff_WizDefense);

        PlayBuffer(SOUND_SOULBARRIER);
        DeleteJoint(MODEL_SPEARSKILL, to, 0);
        for (int j = 0; j < 5; ++j)
        {
            CreateJoint(MODEL_SPEARSKILL, to->Position, to->Position, to->Angle, 0, to, 20.0f);
        }
    }
}

void FinishPoisonTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    auto* to = &target->Object;
    if (o->Type == MODEL_PLAYER)
        CreateEffect(MODEL_POISON, to->Position, o->Angle, o->Light);
    Vector(0.4f, 0.6f, 1.f, Light);

    for (int i = 0; i < 10; i++)
        CreateParticle(BITMAP_SMOKE, to->Position, o->Angle, Light, 1);

    if (c->SkillSuccess)
    {
        g_CharacterRegisterBuff(to, eDeBuff_Poison);
    }
    PlayBuffer(SOUND_HEART);
}

void FinishMeteoTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateEffect(MODEL_FIRE, to->Position, to->Angle, o->Light);
    PlayBuffer(SOUND_METEORITE01);
}

void FinishJavelinTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateEffect(MODEL_SKILL_JAVELIN, o->Position, o->Angle, o->Light, 0, to);
    CreateEffect(MODEL_SKILL_JAVELIN, o->Position, o->Angle, o->Light, 1, to);
    CreateEffect(MODEL_SKILL_JAVELIN, o->Position, o->Angle, o->Light, 2, to);

    PlayBuffer(SOUND_BCS_JAVELIN);
}

void FinishDeathCannonTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    Vector(0.f, 0.f, o->Angle[2], Angle);
    VectorCopy(o->Position, Position);

    Position[2] += 130.f;
    CreateJoint(BITMAP_JOINT_FORCE, Position, Position, Angle, 4, NULL, 40.f);

    PlayBuffer(SOUND_BCS_DEATH_CANON);
}

void FinishSpaceSplitTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateEffect(MODEL_PIER_PART, o->Position, o->Angle, o->Light, 2, to);
    PlayBuffer(SOUND_BCS_SPACE_SPLIT);
}

void FinishFireballTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateEffect(MODEL_FIRE, o->Position, Angle, o->Light, 1, to);
    PlayBuffer(SOUND_METEORITE01);
}

void FinishFlameTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto* to = &target->Object;
    Position[0] = to->Position[0];
    Position[1] = to->Position[1];
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);
    CreateEffect(BITMAP_FLAME, Position, o->Angle, o->Light, 5, o, o->PKKey,
                 FindHotKey(AT_SKILL_FLAME));
    PlayBuffer(SOUND_FLAME);
}

void FinishPowerwaveTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    if (o->Type == MODEL_ICE_QUEEN)
    {
        Angle[2] += 10.f;
        CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light);
        Angle[2] -= 20.f;
        CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light);
        Angle[2] += 10.f;
    }
    CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light);
    PlayBuffer(SOUND_MAGIC);
}

void FinishForceTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    CreateEffect(MODEL_WAVES, o->Position, o->Angle, o->Light, 1);
    CreateEffect(MODEL_WAVES, o->Position, o->Angle, o->Light, 1);
    CreateEffect(MODEL_PIERCING2, o->Position, o->Angle, o->Light);
    PlayBuffer(SOUND_ATTACK_SPEAR);
}

void FinishFireburstTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto* to = &target->Object;
    {
        vec3_t Angle = {0.f, 0.f, o->Angle[2]};
        vec3_t Pos   = {0.f, 0.f, (to->BoundingBoxMax[2] / 1.f)};

        Vector(40.f, 0.f, 10.f, p);
        b->TransformPosition(o->BoneTransform[0], p, Position, true);
        Angle[2] = o->Angle[2] + 90;
        CreateEffect(MODEL_PIER_PART, Position, Angle, Pos, 0, to);
        Pos[2] -= to->BoundingBoxMax[2] / 2;
        Angle[2] = o->Angle[2];
        CreateEffect(MODEL_PIER_PART, Position, Angle, Pos, 0, to);
        Angle[2] = o->Angle[2] - 90;
        CreateEffect(MODEL_PIER_PART, Position, Angle, Pos, 0, to);

        Vector(1.f, 0.6f, 0.3f, Light);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
    }
}

void FinishEnergyballTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    switch (c->MonsterIndex)
    {
        case MONSTER_DEVIL:
        case MONSTER_VEPAR:
        case MONSTER_BEAM_KNIGHT:
        case MONSTER_CURSED_KING:
        case MONSTER_ALQUAMOS:
        case MONSTER_QUEEN_RAINER:
        case MONSTER_DRAKAN:
        case MONSTER_GREAT_DRAKAN:
        case MONSTER_DARK_PHOENIX:
        case MONSTER_MAGIC_SKELETON_1:
        case MONSTER_MAGIC_SKELETON_2:
        case MONSTER_MAGIC_SKELETON_3:
        case MONSTER_MAGIC_SKELETON_4:
        case MONSTER_MAGIC_SKELETON_5:
        case MONSTER_MAGIC_SKELETON_6:
        case MONSTER_MAGIC_SKELETON_7:
        case MONSTER_GIANT_OGRE_1:
        case MONSTER_GIANT_OGRE_2:
        case MONSTER_GIANT_OGRE_3:
        case MONSTER_GIANT_OGRE_4:
        case MONSTER_GIANT_OGRE_5:
        case MONSTER_GIANT_OGRE_6:
        case MONSTER_GIANT_OGRE_7:
        case MONSTER_CHAOS_CASTLE_2:
        case MONSTER_CHAOS_CASTLE_4:
        case MONSTER_CHAOS_CASTLE_6:
        case MONSTER_CHAOS_CASTLE_8:
        case MONSTER_CHAOS_CASTLE_10:
        case MONSTER_CHAOS_CASTLE_12:
        case MONSTER_CHAOS_CASTLE_14:
        case MONSTER_GIGAS_GOLEM:
        case MONSTER_POISON_GOLEM:
            break;
        default:
            if (o->Type == MODEL_YETI)
            {
                CreateEffect(MODEL_SNOW1, o->Position, Angle, o->Light, 0, to);
            }
            else if (o->Type == MODEL_GRIZZLY)
            {
                CreateEffect(MODEL_WOOSISTONE, o->Position, Angle, o->Light, 0, to);
            }
            else if (o->Type == MODEL_SAPITRES)
            {
                vec3_t vLight;
                Vector(1.0f, 1.0f, 1.0f, vLight);
                CreateEffect(MODEL_EFFECT_SAPITRES_ATTACK, o->Position, o->Angle, vLight, 0, to);
            }
            else
            {
                CreateEffect(BITMAP_ENERGY, o->Position, Angle, o->Light, 0, to);
                PlayBuffer(SOUND_MAGIC);
            }
            break;
    }
}

void FinishAliceLightningorbTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    {
        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);

        CreateEffect(MODEL_LIGHTNING_ORB, o->Position, o->Angle, vLight, 0, to);

        PlayBuffer(SOUND_SUMMON_SKILL_LIGHTORB);
    }
}

void FinishAliceBlindTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    {
        int    iSkillIndex = (c->Skill);
        vec3_t vLight;

        if (iSkillIndex == AT_SKILL_ALICE_SLEEP || iSkillIndex == AT_SKILL_ALICE_SLEEP_STR)
        {
            Vector(0.7f, 0.3f, 0.8f, vLight);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_BLIND)
        {
            Vector(1.0f, 1.0f, 1.0f, vLight);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_THORNS)
        {
            Vector(0.8f, 0.5f, 0.2f, vLight);
        }
        if (iSkillIndex == AT_SKILL_ALICE_SLEEP || iSkillIndex == AT_SKILL_ALICE_THORNS ||
            iSkillIndex == AT_SKILL_ALICE_SLEEP_STR)
        {
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, vLight, 11, o);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_BLIND)
        {
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, vLight, 12, o);
        }

        if (iSkillIndex == AT_SKILL_ALICE_SLEEP || iSkillIndex == AT_SKILL_ALICE_SLEEP_STR)
        {
            Vector(0.8f, 0.3f, 0.9f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, to->Position, to->Angle, vLight, 0, to);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT2, to->Position, to->Angle, vLight, 0, to);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_BLIND)
        {
            Vector(1.0f, 1.0f, 1.0f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, to->Position, to->Angle, vLight, 1, to);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT2, to->Position, to->Angle, vLight, 1, to);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_THORNS)
        {
            Vector(0.8f, 0.5f, 0.2f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, to->Position, to->Angle, vLight, 2, to);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT2, to->Position, to->Angle, vLight, 2, to);
        }
    }
}

void FinishAliceChainlightningTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{

    {
        PlayBuffer(SOUND_SKILL_CHAIN_LIGHTNING);
    }
}

void FinishAliceDrainlifeTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* tc = target;
    {
        CHARACTER* pTargetChar = tc;
        OBJECT*    pSourceObj  = o;
        pSourceObj->Owner      = &(pTargetChar->Object);

        CreateEffect(MODEL_ALICE_DRAIN_LIFE, pSourceObj->Position, pSourceObj->Angle, pSourceObj->Light, 0,
                     pSourceObj);
        PlayBuffer(SOUND_SKILL_DRAIN_LIFE);
    }
}


template<typename Handler>
struct FinishedSkillRoute
{
    int skill;
    Handler draw;
};

template<typename Handler, std::size_t Count>
constexpr auto BuildFinishedSkillIndex(const FinishedSkillRoute<Handler> (&routes)[Count])
{
    std::array<Handler, MAX_SKILLS> bySkill{};
    for (const auto& entry : routes)
        bySkill.at(entry.skill) = entry.draw;
    return bySkill;
}

template<typename Handler>
Handler FindFinishedSkill(const std::array<Handler, MAX_SKILLS>& bySkill, int skill)
{
    if (skill < 0 || skill >= MAX_SKILLS)
        return nullptr;
    return bySkill[skill];
}

using FinishedLocalSkillHandler = void (*)(FinishedAttackScratch&);
using FinishedTargetSkillHandler = void (*)(FinishedAttackScratch&, CHARACTER*, vec3_t);

constexpr FinishedSkillRoute<FinishedLocalSkillHandler> kFinishedLocalSkillRoutes[] = {
#ifdef ADD_ELF_SUMMON
    {AT_SKILL_SUMMON + 7, FinishSummonLocalSkill},
#endif
    {AT_SKILL_SUMMON, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 1, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 2, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 3, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 4, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 5, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 6, FinishSummonLocalSkill},
    {AT_SKILL_RAGEFUL_BLOW, FinishRagefulBlowLocalSkill},
    {AT_SKILL_RAGEFUL_BLOW_STR, FinishRagefulBlowLocalSkill},
    {AT_SKILL_RAGEFUL_BLOW_MASTERY, FinishRagefulBlowLocalSkill},
    {AT_SKILL_STRIKE_OF_DESTRUCTION, FinishStrikeOfDestructionLocalSkill},
    {AT_SKILL_STRIKE_OF_DESTRUCTION_STR, FinishStrikeOfDestructionLocalSkill},
    {AT_SKILL_FIRE_SLASH, FinishFireSlashLocalSkill},
    {AT_SKILL_FIRE_SLASH_STR, FinishFireSlashLocalSkill},
    {AT_SKILL_POWER_SLASH, FinishPowerSlashLocalSkill},
    {AT_SKILL_POWER_SLASH_STR, FinishPowerSlashLocalSkill},
    {AT_SKILL_SWELL_LIFE, FinishSwellLifeLocalSkill},
    {AT_SKILL_SWELL_LIFE_STR, FinishSwellLifeLocalSkill},
    {AT_SKILL_SWELL_LIFE_PROFICIENCY, FinishSwellLifeLocalSkill},
    {AT_SKILL_STUN, FinishStunLocalSkill},
    {AT_SKILL_REMOVAL_STUN, FinishRemovalStunLocalSkill},
    {AT_SKILL_MANA, FinishManaLocalSkill},
    {AT_SKILL_INVISIBLE, FinishInvisibleLocalSkill},
    {AT_SKILL_REMOVAL_INVISIBLE, FinishRemovalInvisibleLocalSkill},
    {AT_SKILL_REMOVAL_BUFF, FinishRemovalBuffLocalSkill},
    {AT_SKILL_IMPROVE_AG, FinishImproveAgLocalSkill},
    {AT_SKILL_ADD_CRITICAL, FinishAddCriticalLocalSkill},
    {AT_SKILL_ADD_CRITICAL_STR1, FinishAddCriticalLocalSkill},
    {AT_SKILL_ADD_CRITICAL_STR2, FinishAddCriticalLocalSkill},
    {AT_SKILL_ADD_CRITICAL_STR3, FinishAddCriticalLocalSkill},
    {AT_SKILL_PARTY_TELEPORT, FinishPartyTeleportLocalSkill},
    {AT_SKILL_THUNDER_STRIKE, FinishThunderStrikeLocalSkill},
    {AT_SKILL_RIDER, FinishRiderLocalSkill},
    {AT_SKILL_TWISTING_SLASH, FinishTwistingSlashLocalSkill},
    {AT_SKILL_TWISTING_SLASH_STR, FinishTwistingSlashLocalSkill},
    {AT_SKILL_TWISTING_SLASH_STR_MG, FinishTwistingSlashLocalSkill},
    {AT_SKILL_TWISTING_SLASH_MASTERY, FinishTwistingSlashLocalSkill},
    {AT_SKILL_HELL_FIRE, FinishHellFireLocalSkill},
    {AT_SKILL_HELL_FIRE_STR, FinishHellFireLocalSkill},
    {AT_SKILL_NOVA, FinishNovaLocalSkill},
    {AT_SKILL_DECAY, FinishDecayLocalSkill},
    {AT_SKILL_DECAY_STR, FinishDecayLocalSkill},
    {AT_SKILL_ICE_STORM, FinishIceStormLocalSkill},
    {AT_SKILL_FLAME, FinishFlameLocalSkill},
    {AT_SKILL_FLAME_STR, FinishFlameLocalSkill},
    {AT_SKILL_FLAME_STR_MG, FinishFlameLocalSkill},
    {AT_SKILL_STORM, FinishStormLocalSkill},
    {AT_SKILL_FIRE_SCREAM, FinishFireScreamLocalSkill},
    {AT_SKILL_FIRE_SCREAM_STR, FinishFireScreamLocalSkill},
    {AT_SKILL_FLASH, FinishFlashLocalSkill},
    {AT_SKILL_BLAST, FinishBlastLocalSkill},
    {AT_SKILL_BLAST_STR, FinishBlastLocalSkill},
    {AT_SKILL_BLAST_STR_MG, FinishBlastLocalSkill},
    {AT_SKILL_INFERNO, FinishInfernoLocalSkill},
    {AT_SKILL_INFERNO_STR, FinishInfernoLocalSkill},
    {AT_SKILL_INFERNO_STR_MG, FinishInfernoLocalSkill},
    {AT_SKILL_EVIL_SPIRIT, FinishEvilSpiritLocalSkill},
    {AT_SKILL_EVIL_SPIRIT_STR, FinishEvilSpiritLocalSkill},
    {AT_SKILL_EVIL_SPIRIT_STR_MG, FinishEvilSpiritLocalSkill},
    {AT_SKILL_PLASMA_STORM_FENRIR, FinishPlasmaStormFenrirLocalSkill},
    {AT_SKILL_RUSH, FinishRushLocalSkill},
    {AT_SKILL_OCCUPY, FinishOccupyLocalSkill},
    {AT_SKILL_BRAND_OF_SKILL, FinishBrandOfSkillLocalSkill},
    {AT_SKILL_ALICE_BERSERKER, FinishAliceBerserkerLocalSkill},
    {AT_SKILL_ALICE_BERSERKER_STR, FinishAliceBerserkerLocalSkill},
    {AT_SKILL_ALICE_WEAKNESS, FinishAliceWeaknessLocalSkill},
    {AT_SKILL_ALICE_ENERVATION, FinishAliceEnervationLocalSkill},
    {AT_SKILL_FLAME_STRIKE, FinishFlameStrikeLocalSkill},
    {AT_SKILL_GIGANTIC_STORM, FinishGiganticStormLocalSkill},
    {AT_SKILL_LIGHTNING_SHOCK, FinishLightningShockLocalSkill},
    {AT_SKILL_LIGHTNING_SHOCK_STR, FinishLightningShockLocalSkill},
    {AT_SKILL_KILLING_BLOW, FinishKillingBlowLocalSkill},
    {AT_SKILL_KILLING_BLOW_STR, FinishKillingBlowLocalSkill},
    {AT_SKILL_KILLING_BLOW_MASTERY, FinishKillingBlowLocalSkill},
    {AT_SKILL_BEAST_UPPERCUT, FinishBeastUppercutLocalSkill},
    {AT_SKILL_BEAST_UPPERCUT_STR, FinishBeastUppercutLocalSkill},
    {AT_SKILL_BEAST_UPPERCUT_MASTERY, FinishBeastUppercutLocalSkill},
};
constexpr auto kFinishedLocalSkillIndex = BuildFinishedSkillIndex(kFinishedLocalSkillRoutes);

constexpr FinishedSkillRoute<FinishedTargetSkillHandler> kFinishedTargetSkillRoutes[] = {
    {AT_SKILL_TRIPLE_SHOT, FinishTripleShotTargetSkill},
    {AT_SKILL_TRIPLE_SHOT_STR, FinishTripleShotTargetSkill},
    {AT_SKILL_TRIPLE_SHOT_MASTERY, FinishTripleShotTargetSkill},
    {AT_SKILL_PENETRATION, FinishPenetrationTargetSkill},
    {AT_SKILL_PENETRATION_STR, FinishPenetrationTargetSkill},
    {AT_SKILL_ICE_ARROW, FinishIceArrowTargetSkill},
    {AT_SKILL_ICE_ARROW_STR, FinishIceArrowTargetSkill},
    {AT_SKILL_DEEPIMPACT, FinishDeepimpactTargetSkill},
    {AT_SKILL_HEALING, FinishHealingTargetSkill},
    {AT_SKILL_HEALING_STR, FinishHealingTargetSkill},
    {AT_SKILL_DEFENSE, FinishDefenseTargetSkill},
    {AT_SKILL_DEFENSE_STR, FinishDefenseTargetSkill},
    {AT_SKILL_DEFENSE_MASTERY, FinishDefenseTargetSkill},
    {AT_SKILL_ATTACK, FinishAttackTargetSkill},
    {AT_SKILL_ATTACK_STR, FinishAttackTargetSkill},
    {AT_SKILL_ATTACK_MASTERY, FinishAttackTargetSkill},
    {AT_SKILL_ICE, FinishIceTargetSkill},
    {AT_SKILL_ICE_STR, FinishIceTargetSkill},
    {AT_SKILL_ICE_STR_MG, FinishIceTargetSkill},
    {AT_SKILL_SOUL_BARRIER, FinishSoulBarrierTargetSkill},
    {AT_SKILL_SOUL_BARRIER_STR, FinishSoulBarrierTargetSkill},
    {AT_SKILL_SOUL_BARRIER_PROFICIENCY, FinishSoulBarrierTargetSkill},
    {AT_SKILL_POISON, FinishPoisonTargetSkill},
    {AT_SKILL_POISON_STR, FinishPoisonTargetSkill},
    {AT_SKILL_METEO, FinishMeteoTargetSkill},
    {AT_SKILL_JAVELIN, FinishJavelinTargetSkill},
    {AT_SKILL_DEATH_CANNON, FinishDeathCannonTargetSkill},
    {AT_SKILL_SPACE_SPLIT, FinishSpaceSplitTargetSkill},
    {AT_SKILL_FIREBALL, FinishFireballTargetSkill},
    {AT_SKILL_FLAME, FinishFlameTargetSkill},
    {AT_SKILL_FLAME_STR, FinishFlameTargetSkill},
    {AT_SKILL_FLAME_STR_MG, FinishFlameTargetSkill},
    {AT_SKILL_POWERWAVE, FinishPowerwaveTargetSkill},
    {AT_SKILL_FORCE, FinishForceTargetSkill},
    {AT_SKILL_FORCE_WAVE, FinishForceTargetSkill},
    {AT_SKILL_FORCE_WAVE_STR, FinishForceTargetSkill},
    {AT_SKILL_FIREBURST, FinishFireburstTargetSkill},
    {AT_SKILL_FIREBURST_STR, FinishFireburstTargetSkill},
    {AT_SKILL_FIREBURST_MASTERY, FinishFireburstTargetSkill},
    {AT_SKILL_ENERGYBALL, FinishEnergyballTargetSkill},
    {AT_SKILL_ALICE_LIGHTNINGORB, FinishAliceLightningorbTargetSkill},
    {AT_SKILL_ALICE_BLIND, FinishAliceBlindTargetSkill},
    {AT_SKILL_ALICE_SLEEP, FinishAliceBlindTargetSkill},
    {AT_SKILL_ALICE_SLEEP_STR, FinishAliceBlindTargetSkill},
    {AT_SKILL_ALICE_THORNS, FinishAliceBlindTargetSkill},
    {AT_SKILL_ALICE_CHAINLIGHTNING, FinishAliceChainlightningTargetSkill},
    {AT_SKILL_ALICE_CHAINLIGHTNING_STR, FinishAliceChainlightningTargetSkill},
    {AT_SKILL_ALICE_DRAINLIFE, FinishAliceDrainlifeTargetSkill},
    {AT_SKILL_ALICE_DRAINLIFE_STR, FinishAliceDrainlifeTargetSkill},
};
constexpr auto kFinishedTargetSkillIndex = BuildFinishedSkillIndex(kFinishedTargetSkillRoutes);

void DescribeKalimaPortal(CHARACTER* c, OBJECT* o)
{
    if (o->Type == MODEL_WARCRAFT)
    {
        wchar_t Text[100];
        wchar_t ID[100];
        mu_swprintf(ID, L"%ls .", c->ID);
        mu_swprintf(Text, I18N::Game::DToKalima, c->Level);
        wcscat(ID, Text);
        AddObjectDescription(ID, o->Position);
    }
}

void AdvanceCharacterAnimation(CHARACTER* c, OBJECT* o, BMD* b)
{
    VectorCopy(o->Position, b->BodyOrigin);
    b->BodyScale     = o->Scale;
    b->CurrentAction = o->CurrentAction;

    CalcStopTime();
    HeroAttributeCalc(c);
    PushingCharacter(c, o);
    DeadCharacter(c, o, b);
    Alpha(o);

    if (c->Freeze > 0.f)
    {
        c->Freeze -= 0.03f;
    }

    AnimationCharacter(c, o, b);

    if (c->Dead > 0)
    {
        c->Dead += FPS_ANIMATION_FACTOR;
        if (c->Dead >= 15)
        {
            SetPlayerDie(c);
        }
        if (gMapManager.InBloodCastle() && o->m_bActionStart)
        {
            SetPlayerDie(c);
        }
    }
}

void RenderDeathstabBones(OBJECT* o, BMD* b, vec3_t p)
{
    if (gMapManager.InBattleCastle() || o->m_byHurtByDeathstab <= 0)
        return;

    if (rand_fps_check(2))
    {
        vec3_t pos1, pos2;

        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < b->NumBones; ++i)
        {
            if (b->Bones[i].Dummy)
                continue;
            int iParent = b->Bones[i].Parent;
            if (iParent > -1 && iParent < b->NumBones)
            {
                b->TransformPosition(o->BoneTransform[i], p, pos1, true);
                b->TransformPosition(o->BoneTransform[iParent], p, pos2, true);

                GetNearRandomPos(pos1, 20, pos1);
                GetNearRandomPos(pos2, 20, pos2);
                CreateJoint(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 20.f);
            }
        }
    }
    o->m_byHurtByDeathstab -= FPS_ANIMATION_FACTOR;
}

void RenderTeleportCast(OBJECT* o, BMD* b, vec3_t p, vec3_t Position, vec3_t Light)
{
    if ((o->CurrentAction == PLAYER_ATTACK_TELEPORT || o->CurrentAction == PLAYER_ATTACK_RIDE_TELEPORT ||
         o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_TELEPORT) &&
        o->AnimationFrame > 5.5f && rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        Vector(0.3f, 0.5f, 1.f, Light);
        b->TransformPosition(o->BoneTransform[42], p, Position, true);
        CreateParticle(BITMAP_LIGHT, Position, o->Angle, Light);
    }
}

void ReleaseUntargetedArrows(CHARACTER* c, OBJECT* o)
{
    BYTE Skill = 0;
    if (c->Skill == AT_SKILL_TRIPLE_SHOT || c->Skill == AT_SKILL_TRIPLE_SHOT_STR ||
        c->Skill == AT_SKILL_TRIPLE_SHOT_MASTERY)
        Skill = 1;
    if ((o->Type == MODEL_PLAYER &&
         (o->CurrentAction == PLAYER_ATTACK_BOW || o->CurrentAction == PLAYER_ATTACK_CROSSBOW ||
          o->CurrentAction == PLAYER_ATTACK_FLY_BOW || o->CurrentAction == PLAYER_ATTACK_FLY_CROSSBOW ||
          o->CurrentAction == PLAYER_FENRIR_ATTACK_BOW || o->CurrentAction == PLAYER_FENRIR_ATTACK_CROSSBOW ||
          o->CurrentAction == PLAYER_ATTACK_RIDE_BOW || o->CurrentAction == PLAYER_ATTACK_RIDE_CROSSBOW)) ||
        o->Type != MODEL_PLAYER && o->Kind == KIND_PLAYER)
    {
        if (AT_SKILL_MULTI_SHOT != (c->Skill))
            CreateArrows(c, o, NULL, FindHotKey((c->Skill)), Skill, (c->Skill));
    }

    if (o->Type == MODEL_HUNTER || o->Type == MODEL_VALKYRIE || o->Type == MODEL_SOLDIER ||
        o->Type == MODEL_ORC_ARCHER)
    {
        CreateArrows(c, o, NULL, 0, 0);
    }
}

void RenderTargetContactParticles(OBJECT* o, OBJECT* to, vec3_t Position, vec3_t Light)
{
    if (to->Type != MODEL_GHOST)
    {
        for (int i = 0; i < 10; i++)
        {
            Vector(to->Position[0] + (float)(rand() % 64 - 32), to->Position[1] + (float)(rand() % 64 - 32),
                   to->Position[2] + (float)(rand() % 64 + 90), Position);
            CreateParticle(BITMAP_BLOOD + 1, Position, o->Angle, Light);
        }
    }

    if (to->Type == MODEL_STATUE_OF_SAINT)
    {
        for (int i = 0; i < 5; i++)
        {
            if (rand_fps_check(2))
            {
                Position[0] = to->Position[0];
                Position[1] = to->Position[1];
                Position[2] = to->Position[2] + 50 + rand() % 30;

                CreateEffect(MODEL_STONE_COFFIN + 1, Position, o->Angle, o->Light);
            }
        }
        PlayBuffer(SOUND_HIT_CRISTAL);
    }
    battleCastle::RenderMonsterHitEffect(to);
}

void PlayTargetAttackContact(CHARACTER* c, OBJECT* o, CHARACTER* tc, OBJECT* to,
                             vec3_t Position, vec3_t Light, vec3_t Angle)
{
    if (o->Type == MODEL_PLAYER &&
        (o->CurrentAction == PLAYER_ATTACK_BOW || o->CurrentAction == PLAYER_ATTACK_CROSSBOW ||
         o->CurrentAction == PLAYER_ATTACK_FLY_BOW || o->CurrentAction == PLAYER_ATTACK_FLY_CROSSBOW ||
         o->CurrentAction == PLAYER_ATTACK_RIDE_BOW || o->CurrentAction == PLAYER_ATTACK_RIDE_CROSSBOW ||
         o->CurrentAction == PLAYER_FENRIR_ATTACK_BOW ||
         o->CurrentAction == PLAYER_FENRIR_ATTACK_CROSSBOW  // Elf ranged attack while riding Fenrir
         ))
    {
        if (AT_SKILL_MULTI_SHOT != (c->Skill))
            CreateArrows(c, o, to, FindHotKey((c->Skill)), 0, (c->Skill));
    }

    if (o->Type == MODEL_HUNTER || o->Type == MODEL_VALKYRIE || o->Type == MODEL_SOLDIER)
    {
        CreateArrows(c, o, to, 0, 0);
    }

    if (tc->Hit >= 1)
        RenderTargetContactParticles(o, to, Position, Light);
    if (o->CurrentAction >= PLAYER_ATTACK_SKILL_SWORD1 && o->CurrentAction <= PLAYER_ATTACK_SKILL_SWORD5)
    {
        CreateSpark(0, tc, to->Position, o->Angle);
    }
    VectorCopy(o->Angle, Angle);
    Angle[2] = CreateAngle2D(o->Position, to->Position);
}

void PlayTargetAttackHitFlags(CHARACTER* c, OBJECT* o, CHARACTER* tc, OBJECT* to,
                             vec3_t Position, vec3_t Light)
{
    VectorCopy(to->Position, Position);
    Position[2] += 120.f;

    int Hand = 0;
    if (o->CurrentAction == PLAYER_ATTACK_SWORD_LEFT1 || o->CurrentAction == PLAYER_ATTACK_SWORD_LEFT2)
        Hand = 1;

    if (tc == Hero)
    {
        Vector(1.f, 0.f, 0.f, Light);
    }
    else
    {
        Vector(1.f, 0.6f, 0.f, Light);
    }

    switch (c->AttackFlag)
    {
        case ATTACK_DIE:
            CreateJoint(BITMAP_JOINT_ENERGY, to->Position, to->Position, o->Angle, 0, o, 20.f);
            CreateJoint(BITMAP_JOINT_ENERGY, to->Position, to->Position, o->Angle, 1, o, 20.f);
            break;
    }
}

void PlayFinishedAttackSound(CHARACTER* c, OBJECT* o)
{
    switch ((c->Skill))
    {
        case AT_SKILL_HEALING:
        case AT_SKILL_HEALING_STR:
        case AT_SKILL_ATTACK:
        case AT_SKILL_ATTACK_STR:
        case AT_SKILL_ATTACK_MASTERY:
        case AT_SKILL_DEFENSE:
        case AT_SKILL_DEFENSE_STR:
        case AT_SKILL_DEFENSE_MASTERY:
        case AT_SKILL_SUMMON:
        case AT_SKILL_SUMMON + 1:
        case AT_SKILL_SUMMON + 2:
        case AT_SKILL_SUMMON + 3:
        case AT_SKILL_SUMMON + 4:
        case AT_SKILL_SUMMON + 5:
        case AT_SKILL_SUMMON + 6:
        case AT_SKILL_SUMMON + 7:
        case AT_SKILL_SOUL_BARRIER:
        case AT_SKILL_SOUL_BARRIER_STR:
        case AT_SKILL_SOUL_BARRIER_PROFICIENCY:
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
        case AT_SKILL_IMPALE:
        case AT_SKILL_SWELL_LIFE:
        case AT_SKILL_SWELL_LIFE_STR:
        case AT_SKILL_SWELL_LIFE_PROFICIENCY:
        case AT_SKILL_NOVA:
        case AT_SKILL_IMPROVE_AG:
        case AT_SKILL_ADD_CRITICAL:
        case AT_SKILL_ADD_CRITICAL_STR1:
        case AT_SKILL_ADD_CRITICAL_STR2:
        case AT_SKILL_ADD_CRITICAL_STR3:
        case AT_SKILL_PARTY_TELEPORT:
        case AT_SKILL_STUN:
        case AT_SKILL_REMOVAL_STUN:
        case AT_SKILL_MANA:
        case AT_SKILL_INVISIBLE:
        case AT_SKILL_REMOVAL_BUFF:
        case AT_SKILL_BRAND_OF_SKILL:
            break;
        default:
            if (MONSTER_MOLT <= c->MonsterIndex && c->MonsterIndex <= MONSTER_GREAT_DRAKAN)
            {
            }
            else
            {
                ITEM* r = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT];
                ITEM* l = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT];

                if ((r->Type >= ITEM_BOW && r->Type < ITEM_BOW + MAX_ITEM_INDEX) &&
                    (l->Type >= ITEM_BOW && l->Type < ITEM_BOW + MAX_ITEM_INDEX))
                {
                    PlayBuffer(static_cast<ESound>(SOUND_ATTACK_MELEE_HIT1 + 5 + rand() % 4), o);
                }
                else
                {
                    PlayBuffer(static_cast<ESound>(SOUND_ATTACK_MELEE_HIT1 + rand() % 4), o);
                }
            }
            break;
    }
}

void ResolveCompletedCharacterAttack(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;

    c->AttackTime = 0;
    c->LastAttackEffectTime = -1;
    o->PKKey = getTargetCharacterKey(c, SelectedCharacter);
    if (const auto handler = FindFinishedSkill(kFinishedLocalSkillIndex, c->Skill))
        handler(scratch);

    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
    {
        ReleaseUntargetedArrows(c, o);
    }
    else
    {
        auto* target = &CharactersClient[c->TargetCharacter];
        auto* targetObject = &target->Object;
        vec3_t facing;
        PlayTargetAttackContact(c, o, target, targetObject, scratch.position, scratch.light, facing);

        if (const auto handler = FindFinishedSkill(kFinishedTargetSkillIndex, c->Skill))
            handler(scratch, target, facing);
        PlayTargetAttackHitFlags(c, o, target, targetObject, scratch.position, scratch.light);
        PlayFinishedAttackSound(c, o);
    }

    c->Skill = 0;
    c->Damage = 0;
    c->AttackFlag = ATTACK_FAIL;
}
void AdvanceCharacterExpiryAndPet(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (c->m_iDeleteTime > 0)
    {
        c->m_iDeleteTime -= FPS_ANIMATION_FACTOR;
    }
    if (static_cast<int>(c->m_iDeleteTime) != -128 && c->m_iDeleteTime <= 0)
    {
        c->m_iDeleteTime = -128;
        DeleteCharacter(c, o);
    }
    battleCastle::SetBuildTimeLocation(o);

    CreateWeaponBlur(c, o, b);

    switch (o->Type)
    {
        case MODEL_BALL:
            CreateFire(0, o, 0.f, 0.f, 0.f);
            break;
    }

    giPetManager::MovePet(c);

    if (c->Dead > 0)
    {
        if (g_isCharacterBuff(o, eBuff_BlessPotion))
            g_CharacterUnRegisterBuff(o, eBuff_BlessPotion);
        if (g_isCharacterBuff(o, eBuff_SoulPotion))
            g_CharacterUnRegisterBuff(o, eBuff_SoulPotion);
    }
}

}

void MoveCharacter(CHARACTER* c, OBJECT* o)
{
    DescribeKalimaPortal(c, o);
    auto* model = &Models[o->Type];
    AdvanceCharacterAnimation(c, o, model);

    vec3_t p, Position;
    vec3_t Light;
    float  Luminosity = (float)(rand() % 6 + 2) * 0.1f;

    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);

    RenderDeathstabBones(o, model, p);
    RenderTeleportCast(o, model, p, Position, Light);

    if ((int)c->AttackTime > 0)
    {
        AttackStage(c, o);
        AttackEffect(c);
        c->AttackTime += FPS_ANIMATION_FACTOR;
    }

    if ((int)c->AttackTime >= g_iLimitAttackTime)
    {
        FinishedAttackScratch attack{c, o, model, p, Position, Light, Luminosity};
        ResolveCompletedCharacterAttack(attack);
    }

    AdvanceCharacterExpiryAndPet(c, o, model);
}

void PlayWalkSound()
{
    OBJECT* o = &Hero->Object;
    if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
    {
    }
    else
    {
        if (gMapManager.WorldActive == WD_2DEVIAS && (HeroTile != 3 && HeroTile < 10))
        {
            PlayBuffer(SOUND_HUMAN_WALK_SNOW);
        }
        else if (gMapManager.WorldActive == WD_0LORENCIA && HeroTile == 0)
        {
            PlayBuffer(SOUND_HUMAN_WALK_GRASS);
        }
        else if (gMapManager.WorldActive == WD_3NORIA && HeroTile == 0)
        {
            PlayBuffer(SOUND_HUMAN_WALK_GRASS);
        }
        else if ((gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
                  gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
                 !Hero->SafeZone)
        {
            PlayBuffer(SOUND_HUMAN_WALK_SWIM);
        }
        else if (IsIceCity())
        {
            PlayBuffer(SOUND_HUMAN_WALK_SNOW);
        }
        else if (IsSantaTown())
        {
            PlayBuffer(SOUND_HUMAN_WALK_SNOW);
        }
        else
        {
            PlayBuffer(SOUND_HUMAN_WALK_GROUND);
        }
    }
}
