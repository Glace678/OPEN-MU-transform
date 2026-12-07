// Purpose: Handle Wizard, Elf and Summoner spell casts.
// Entry points: UseSkillWizard, UseSkillElf and UseSkillSummon.
// Collaborators: CombatTarget and SkillExecution.
// Invariant: Keep original casts, target validation, and haptic markers.
#include "stdafx.h"
#include "Core/Haptics/ClientCombatFeedback.h"
#include "GameLogic/Combat/SkillCast.h"
#include "Character/CharacterManager.h"   // gCharacterManager
#include "GameLogic/Social/MonkSystem.h"  // g_CMonkSystem

// Includes mirror ZzzInterface.cpp, the unit these were extracted from.
#include "Core/Platform/Imm.h"
#include "UI/Legacy/UIManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/PlayerActionState.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "GameLogic/Combat/ClassAttack.h"
#include "GameLogic/Combat/CombatTarget.h"
#include "GameLogic/Combat/SkillExecution.h"
#include "Core/Input/ImeInput.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Effects/ZzzEffect.h"
#include "Scenes/SceneCore.h"
#include "Engine/Pathing/ZzzPath.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"
#include "GameLogic/Events/MatchEvent.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/Quests/CSQuest.h"
#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Character/CSParts.h"
#include "UI/Legacy/UIMapName.h"  // rozy
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Events/Event.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "UI/Legacy/UIControls.h"
#include "GameLogic/Social/PartyManager.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "GameLogic/Items/ChangeRingManager.h"

// File-scope state still owned by ZzzInterface.cpp (no shared header yet).
extern void          SetPlayerBow(CHARACTER* c);
extern MovementSkill g_MovementSkill;
extern int           SelectedCharacter, SelectedNpc, SelectedItem, SelectedOperate;
extern int           Attacking, ActionTarget;
extern int           TargetX, TargetY, TargetType, TargetNpc;
extern float         TargetAngle;
extern bool          EnableFastInput;
extern int           MouseUpdateTime, MouseUpdateTimeMax;
extern int           g_iFollowCharacter;
extern int           StandTime;

namespace GameLogic::Combat
{
void UseSkillWizard(CHARACTER* c, OBJECT* o)
{
    auto Skill = CharacterAttribute->Skill[g_MovementSkill.m_iSkill];

    switch (Skill)
    {
        case AT_SKILL_IMPALE:
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
            return;
    }

    if (Skill == AT_SKILL_DEATH_CANNON)
    {
        if (Hero->Weapon[0].Type < MODEL_STAFF || Hero->Weapon[0].Type >= MODEL_STAFF + MAX_ITEM_INDEX)
            return;
    }

    if (g_MovementSkill.m_iTarget >= 0 && g_MovementSkill.m_iTarget < MAX_CHARACTERS_CLIENT)
    {
        VectorCopy(CharactersClient[g_MovementSkill.m_iTarget].Object.Position, c->TargetPosition);
        o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);
    }

    WORD TKey = 0xffff;
    if (g_MovementSkill.m_iTarget >= 0 && g_MovementSkill.m_iTarget < MAX_CHARACTERS_CLIENT)
    {
        TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
    }

    switch (Skill)
    {
        case AT_SKILL_POISON:
        case AT_SKILL_POISON_STR:
        case AT_SKILL_METEO:
        case AT_SKILL_LIGHTNING:
        case AT_SKILL_LIGHTNING_STR:
        case AT_SKILL_LIGHTNING_STR_MG:
        case AT_SKILL_ENERGYBALL:
        case AT_SKILL_POWERWAVE:
        case AT_SKILL_ICE:
        case AT_SKILL_ICE_STR:
        case AT_SKILL_ICE_STR_MG:
        case AT_SKILL_FIREBALL:
        case AT_SKILL_JAVELIN:
            SendRequestMagic(Skill, TKey);
            SetPlayerMagic(c);
            LetHeroStop();
            break;
        case AT_SKILL_DEATH_CANNON:
            SendRequestMagic(Skill, TKey);
            SetAction(o, PLAYER_ATTACK_DEATH_CANNON);
            SetAttackSpeed();
            LetHeroStop();
            break;
        case AT_SKILL_BLAST:
        case AT_SKILL_BLAST_STR:
        case AT_SKILL_BLAST_STR_MG: {
            SendRequestMagicContinue(Skill, (int)(c->TargetPosition[0] / 100.f), (int)(c->TargetPosition[1] / 100.f),
                                     (BYTE)(o->Angle[2] / 360.f * 256.f), 0, 0, TKey, 0);
        }
            SetPlayerMagic(c);
            LetHeroStop();
            break;
    }

    c->SkillSuccess = true;
}

void UseSkillElf(CHARACTER* c, OBJECT* o)
{
    LetHeroStop();
    int Skill = CharacterAttribute->Skill[g_MovementSkill.m_iSkill];

    if (g_MovementSkill.m_iTarget >= 0 && g_MovementSkill.m_iTarget < MAX_CHARACTERS_CLIENT)
    {
        VectorCopy(CharactersClient[g_MovementSkill.m_iTarget].Object.Position, c->TargetPosition);
        o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);
    }

    WORD TKey = 0xffff;
    if (g_MovementSkill.m_iTarget >= 0 && g_MovementSkill.m_iTarget < MAX_CHARACTERS_CLIENT)
    {
        TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
    }

    switch (Skill)
    {
        case AT_SKILL_HEALING:
        case AT_SKILL_HEALING_STR:
        case AT_SKILL_ATTACK:
        case AT_SKILL_ATTACK_STR:
        case AT_SKILL_RECOVER:
        case AT_SKILL_DEFENSE:
        case AT_SKILL_DEFENSE_STR:
        case AT_SKILL_DEFENSE_MASTERY:
            SendRequestMagic(Skill, TKey);
            SetPlayerMagic(c);
            break;

        case AT_SKILL_ICE_ARROW:
        case AT_SKILL_ICE_ARROW_STR: {
            WORD       Dexterity;
            const WORD notDexterity = 646;
            Dexterity               = CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity;
            if (Dexterity < notDexterity)
            {
                break;
            }
            if (!CheckArrow())
                break;
            SendRequestMagic(Skill, TKey);
            SetPlayerAttack(c);
        }
        break;

        case AT_SKILL_DEEPIMPACT:
            if (!CheckArrow())
                break;
            SendRequestMagic(Skill, TKey);
            SetPlayerHighBowAttack(c);
            break;
    }

    c->SkillSuccess = true;
}

namespace
{
int SummonMountedAction(int mount, int foot, int uniria, int dinorant, int fenrir)
{
    switch (mount)
    {
        case MODEL_HORN_OF_UNIRIA:
            return uniria;
        case MODEL_HORN_OF_DINORANT:
            return dinorant;
        case MODEL_HORN_OF_FENRIR:
            return fenrir;
        default:
            return foot;
    }
}

void SetSummonControlPose(const CHARACTER& actor, OBJECT* object)
{
    SetAction(object, SummonMountedAction(actor.Helper.Type, PLAYER_SKILL_SLEEP, PLAYER_SKILL_SLEEP_UNI,
                                         PLAYER_SKILL_SLEEP_DINO, PLAYER_SKILL_SLEEP_FENRIR));
}

void CastSummonChannel(CHARACTER* actor, OBJECT* object, int skill)
{
    LetHeroStop();
    const int mount = actor->Helper.Type;
    switch (skill)
    {
        case AT_SKILL_ALICE_DRAINLIFE:
        case AT_SKILL_ALICE_DRAINLIFE_STR:
            SetAction(object, SummonMountedAction(mount, PLAYER_SKILL_DRAIN_LIFE, PLAYER_SKILL_DRAIN_LIFE_UNI,
                                                 PLAYER_SKILL_DRAIN_LIFE_DINO, PLAYER_SKILL_DRAIN_LIFE_FENRIR));
            break;
        case AT_SKILL_ALICE_LIGHTNINGORB:
            SetAction(object, SummonMountedAction(mount, PLAYER_SKILL_LIGHTNING_ORB, PLAYER_SKILL_LIGHTNING_ORB_UNI,
                                                 PLAYER_SKILL_LIGHTNING_ORB_DINO, PLAYER_SKILL_LIGHTNING_ORB_FENRIR));
            break;
        case AT_SKILL_ALICE_CHAINLIGHTNING:
        case AT_SKILL_ALICE_CHAINLIGHTNING_STR:
            SetAction(object, SummonMountedAction(mount, PLAYER_SKILL_CHAIN_LIGHTNING,
                                                 PLAYER_SKILL_CHAIN_LIGHTNING_UNI,
                                                 PLAYER_SKILL_CHAIN_LIGHTNING_DINO,
                                                 PLAYER_SKILL_CHAIN_LIGHTNING_FENRIR));
            break;
    }
    const int target = g_MovementSkill.m_iTarget;
    if (target >= 0 && target < MAX_CHARACTERS_CLIENT)
        SendRequestMagicContinue(skill, static_cast<int>(actor->TargetPosition[0] / 100.f),
                                 static_cast<int>(actor->TargetPosition[1] / 100.f),
                                 static_cast<BYTE>(object->Angle[2] / 360.f * 256.f),
                                 0, 0, CharactersClient[target].Key, 0);
}

void CastSummonControl(CHARACTER* actor, OBJECT* object, int skill)
{
    LetHeroStop();
    const int index = g_MovementSkill.m_iTarget;
    if (index < 0 || index >= MAX_CHARACTERS_CLIENT)
        return;

    VectorCopy(CharactersClient[index].Object.Position, actor->TargetPosition);
    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    SendRequestMagic(skill, CharactersClient[g_MovementSkill.m_iTarget].Key);
}

bool IsEnhancedTripleShot(int skill)
{
    return skill == AT_SKILL_TRIPLE_SHOT_STR || skill == AT_SKILL_TRIPLE_SHOT_MASTERY;
}

WORD ElfWeaponSkillTarget(CHARACTER* actor)
{
    if (g_MovementSkill.m_iTarget == -1)
        return 0xffff;
    return getTargetCharacterKey(actor, g_MovementSkill.m_iTarget);
}

bool CastElfTripleShot(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    if (!CheckTile(actor, object, distance))
        return false;

    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    const WORD key = ElfWeaponSkillTarget(actor);
    SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY,
                             static_cast<BYTE>(object->Angle[2] / 360.f * 256.f), 0, 0, key, 0);
    SetPlayerAttack(actor);
    if (object->Type != MODEL_PLAYER && object->Kind != KIND_PLAYER)
        CreateArrows(actor, object, nullptr, FindHotKey(actor->Skill), 1);
    return true;
}

bool CastElfCrossbowBlast(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    if (!CheckTile(actor, object, distance))
        return false;

    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    const BYTE destination = GetDestValue(actor->PositionX, actor->PositionY, TargetX, TargetY);
    const BYTE angle = static_cast<BYTE>(((object->Angle[2] + 180.f) / 360.f) * 255.f);
    const WORD key = ElfWeaponSkillTarget(actor);
    SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY, (object->Angle[2] / 360.f) * 255,
                             destination, angle, key, 0);
    SetPlayerAttack(actor);
    if (object->Type != MODEL_PLAYER)
        CreateArrows(actor, object, nullptr, FindHotKey(actor->Skill), skill - AT_SKILL_BLAST_CROSSBOW4 + 2);
    return true;
}

enum class ElfWeaponCast { Ignored, Fired, NoArrows };

ElfWeaponCast TryElfWeaponCast(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    if (skill == AT_SKILL_TRIPLE_SHOT || IsEnhancedTripleShot(skill))
    {
        if (!CheckArrow())
            return ElfWeaponCast::NoArrows;
        return CastElfTripleShot(actor, object, skill, distance) ? ElfWeaponCast::Fired : ElfWeaponCast::Ignored;
    }
    if (skill == AT_SKILL_BLAST_CROSSBOW4)
    {
        if (!CheckArrow())
            return ElfWeaponCast::NoArrows;
        return CastElfCrossbowBlast(actor, object, skill, distance) ? ElfWeaponCast::Fired : ElfWeaponCast::Ignored;
    }
    return ElfWeaponCast::Ignored;
}

void RequestElfWeaponMana()
{
    const int index = g_pMyInventory->FindManaItemIndex();
    if (index != -1)
        SendRequestUse(index, 0);
}
}

void UseSkillSummon(CHARACTER* actor, OBJECT* object)
{
    const int skill = CharacterAttribute->Skill[g_MovementSkill.m_iSkill];
    switch (skill)
    {
        case AT_SKILL_ALICE_DRAINLIFE:
        case AT_SKILL_ALICE_DRAINLIFE_STR:
        case AT_SKILL_ALICE_LIGHTNINGORB:
        case AT_SKILL_ALICE_CHAINLIGHTNING:
        case AT_SKILL_ALICE_CHAINLIGHTNING_STR:
            CastSummonChannel(actor, object, skill);
            break;
        case AT_SKILL_ALICE_SLEEP:
        case AT_SKILL_ALICE_SLEEP_STR:
        case AT_SKILL_ALICE_BLIND:
        case AT_SKILL_ALICE_THORNS:
            CastSummonControl(actor, object, skill);
            break;
        case AT_SKILL_ALICE_BERSERKER:
        case AT_SKILL_ALICE_BERSERKER_STR:
            LetHeroStop();
            SetSummonControlPose(*actor, object);
            SendRequestMagic(skill, HeroKey);
            break;
        case AT_SKILL_ALICE_WEAKNESS:
        case AT_SKILL_ALICE_ENERVATION:
            LetHeroStop();
            SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY,
                                     static_cast<BYTE>(object->Angle[2] / 360.f * 256.f), 0, 0, 0xffff, 0);
            SetSummonControlPose(*actor, object);
            break;
        default:
            break;
    }
    actor->SkillSuccess = true;
}

bool SkillElf(CHARACTER* actor, ITEM* item)
{
    OBJECT* object = &actor->Object;
    bool fired = false;
    const auto currentSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
    for (int i = 0; i < item->SpecialNum; ++i)
    {
        int special = item->Special[i];
        if (special == AT_SKILL_TRIPLE_SHOT && IsEnhancedTripleShot(currentSkill))
            special = currentSkill;
        if (currentSkill != special)
            continue;

        int mana, skillMana;
        gSkillManager.GetSkillInformation(special, 1, nullptr, &mana, nullptr, &skillMana);
        if (g_isCharacterBuff(object, eBuff_InfinityArrow))
            mana += CharacterMachine->InfinityArrowAdditionalMana;

        if (CharacterAttribute->Mana <= mana)
        {
            RequestElfWeaponMana();
            continue;
        }
        if (skillMana > CharacterAttribute->SkillMana || !gSkillManager.CheckSkillDelay(Hero->CurrentSkill))
            return false;
        const float distance = gSkillManager.GetSkillDistance(special, actor);
        switch (TryElfWeaponCast(actor, object, special, distance))
        {
            case ElfWeaponCast::NoArrows:
                return fired;
            case ElfWeaponCast::Fired:
                fired = true;
                break;
            case ElfWeaponCast::Ignored:
                break;
        }
    }
    return fired;
}
}
