// Purpose: Pure read-only rendering of stowed back weapons, wings, quest items, helpers, and held weapons.
// Entry points: IsBackItem, RenderCharacterBackItem, and Engine::Characters::RenderCharacterBackAndHandEquipmentPure.
// Collaborators: CharacterLinkedEquipment.cpp, WorldObjectGradeLights.cpp, CSParts.cpp, MonkSystem.
// Invariant: Zero persistent writes to CHARACTER/OBJECT/PART_t, zero PRNG calls, and zero effect/sound births.
#include "stdafx.h"

#include "Character/CSParts.h"
#include "Character/CharacterManager.h"
#include "Engine/Object/CharacterRenderPipeline.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Social/MonkSystem.h"
#include "World/MapInfra/w_MapHeaders.h"

bool IsBackItem(CHARACTER* c, int iType)
{
    if (gCharacterManager.GetEquipedBowType(c) != BOWTYPE_NONE)
        return true;

    if (iType >= MODEL_SWORD && iType < MODEL_SHIELD + MAX_ITEM_INDEX &&
        !(iType >= MODEL_BOOK_OF_SAHAMUTT && iType <= MODEL_STAFF + 29))
    {
        return true;
    }

    return false;
}

namespace Engine::Characters
{
bool ShouldBindBackWeaponForCharacter(CHARACTER* c, OBJECT* o)
{
    bool bindBack = false;
    if (c->SafeZone)
        bindBack = true;
    if (o->CurrentAction >= PLAYER_GREETING1 && o->CurrentAction <= PLAYER_SALUTE1)
        bindBack = true;
    const bool swimMap = (gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
                          gMapManager.WorldActive == WD_67DOPPLEGANGER3);
    if (swimMap && (o->CurrentAction == PLAYER_WALK_SWIM || o->CurrentAction == PLAYER_RUN_SWIM))
        bindBack = true;
    if (gMapManager.InBloodCastle() || gMapManager.InChaosCastle())
        bindBack = false;
    return bindBack;
}

namespace
{
float WingCarryPlaySpeed(const OBJECT* o) noexcept
{
    return (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW) ? 1.f : 0.25f;
}

void RenderStowedWeaponPure(CHARACTER* c, OBJECT* o, int handIdx, int iType, int iLevel, int iOption1, bool bTranslate)
{
    if (iType == MODEL_STINGER_BOW)
    {
        PART_t stingerPart = c->Weapon[1];
        stingerPart.CurrentAction = 2;
        stingerPart.PlaySpeed = 0.25f;
        stingerPart.LinkBone = 47;
        RenderLinkObject(0.f, 0.f, 15.f, c, &stingerPart, iType, iLevel, iOption1, true, bTranslate);
        return;
    }

    if (g_CMonkSystem.IsSwordformGloves(iType))
    {
        g_CMonkSystem.RenderSwordformGloves(c, iType, handIdx, o->Alpha, bTranslate);
        return;
    }

    PART_t stowedPart = c->Wing;
    stowedPart.LinkBone = 47;
    stowedPart.PlaySpeed = WingCarryPlaySpeed(o);
    if (iType >= MODEL_SWORD && iType < MODEL_SHIELD + MAX_ITEM_INDEX)
    {
        stowedPart.CurrentAction = 0;
        stowedPart.AnimationFrame = 0.f;
        stowedPart.PlaySpeed = 0.f;
        stowedPart.PriorAction = 0;
        stowedPart.PriorAnimationFrame = 0.f;
    }
    const bool rightHandItem = (handIdx == 0);
    RenderLinkObject(0.f, 0.f, 15.f, c, &stowedPart, iType, iLevel, iOption1, true, bTranslate, 0, rightHandItem);
}

void RenderStowedWeaponsPure(CHARACTER* c, OBJECT* o, bool bindBack, bool bTranslate)
{
    bool carryOnBack = false;
    const bool lorenciaSkeletonGuard = (o->Kind == KIND_NPC && gMapManager.WorldActive == WD_0LORENCIA &&
                                        o->Type == MODEL_PLAYER &&
                                        o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3);

    for (int i = 0; i < 2; ++i)
    {
        int iType = c->Weapon[i].Type;
        int iLevel = c->Weapon[i].Level;
        const int iOption1 = c->Weapon[i].ExcellentFlags;
        if (iType < 0)
            continue;

        if (lorenciaSkeletonGuard && i == 0)
        {
            carryOnBack = true;
            iType = MODEL_GOLDEN_CROSSBOW;
            iLevel = 8;
        }

        if (IsBackItem(c, iType))
            carryOnBack = true;

        if (iType == MODEL_BOLT || iType == MODEL_ARROWS)
            carryOnBack = true;
        else if (!bindBack)
            carryOnBack = false;

        if (carryOnBack && iType != -1)
            RenderStowedWeaponPure(c, o, i, iType, iLevel, iOption1, bTranslate);
    }
}

void RenderBackQuestItemPure(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    if (!gMapManager.InBloodCastle() || c->EtcPart < 1 || c->EtcPart > 3)
        return;

    int iType = 0;
    if (c->EtcPart == 1)
        iType = MODEL_DIVINE_STAFF_OF_ARCHANGEL;
    else if (c->EtcPart == 2)
        iType = MODEL_DIVINE_SWORD_OF_ARCHANGEL;
    else if (c->EtcPart == 3)
        iType = MODEL_DIVINE_CB_OF_ARCHANGEL;

    if (iType == 0)
        return;

    PART_t questPart = c->Wing;
    questPart.LinkBone = 47;
    questPart.PlaySpeed = WingCarryPlaySpeed(o);
    RenderLinkObject(0.f, 0.f, 15.f, c, &questPart, iType, 0, 0, true, bTranslate);
}

void RenderAvatarWingPure(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    if (c->Wing.Type == -1)
        return;

    PART_t wingPart = c->Wing;
    wingPart.LinkBone = 47;
    if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
        wingPart.PlaySpeed = (wingPart.Type == MODEL_WING_OF_STORM) ? 0.5f : 1.f;
    else
        wingPart.PlaySpeed = 0.25f;

    const bool isEmperorCape = (wingPart.Type == MODEL_CAPE_OF_EMPEROR || wingPart.Type == MODEL_CAPE_OF_OVERRULE);
    if (isEmperorCape)
        wingPart.LinkBone = 19;

    RenderLinkObject(0.f, 0.f, 15.f, c, &wingPart, wingPart.Type, wingPart.Level, wingPart.ExcellentFlags,
                     isEmperorCape, bTranslate);
}

void RenderBackImpPure(CHARACTER* c, bool bTranslate)
{
    if (c->Helper.Type != MODEL_IMP)
        return;

    PART_t helperPart = c->Helper;
    helperPart.LinkBone = 34;
    helperPart.PlaySpeed = 0.5f;
    const int armorType = c->BodyPart[BODYPART_ARMOR].Type;
    const bool largeMonkArmor = gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER &&
                                (armorType == MODEL_SACRED_ARMOR || armorType == MODEL_STORM_HARD_ARMOR ||
                                 armorType == MODEL_PIERCING_ARMOR || armorType == MODEL_PHOENIX_SOUL_ARMOR);
    const float offsetY = largeMonkArmor ? -5.f : 0.f;
    const float offsetZ = largeMonkArmor ? 20.f : 0.f;
    RenderLinkObject(20.f, offsetY, offsetZ, c, &helperPart, helperPart.Type, helperPart.Level,
                     helperPart.ExcellentFlags, false, bTranslate);
}

PART_t BuildHandWeaponDrawPartPure(const OBJECT* o, const PART_t& src)
{
    PART_t w = src;
    const bool bowAction = (o->CurrentAction == PLAYER_ATTACK_BOW || o->CurrentAction == PLAYER_ATTACK_CROSSBOW ||
                            o->CurrentAction == PLAYER_ATTACK_FLY_BOW ||
                            o->CurrentAction == PLAYER_ATTACK_FLY_CROSSBOW);
    if (bowAction)
    {
        w.CurrentAction = (w.Type == MODEL_STINGER_BOW) ? 1 : 0;
        w.PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_ATTACK_BOW].PlaySpeed;
        return w;
    }
    if (w.Type == MODEL_FLAIL)
    {
        const bool rightSwing = (o->CurrentAction >= PLAYER_ATTACK_SWORD_RIGHT1 &&
                                 o->CurrentAction <= PLAYER_ATTACK_SWORD_RIGHT2);
        w.CurrentAction = rightSwing ? 2 : 1;
        const int actionRef = rightSwing ? PLAYER_ATTACK_SWORD_RIGHT1 : PLAYER_STOP_MALE;
        w.PlaySpeed = Models[MODEL_PLAYER].Actions[actionRef].PlaySpeed;
        return w;
    }
    if (w.Type == MODEL_CRYSTAL_SWORD)
    {
        w.CurrentAction = 0;
        w.PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed * 2.f;
        return w;
    }
    if (w.Type == MODEL_STAFF_OF_RESURRECTION)
    {
        w.CurrentAction = 0;
        w.PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed * 15.f;
        return w;
    }
    if (w.Type == MODEL_PHOENIX_SOUL_STAR)
    {
        if (w.AnimationFrame < 2.f)
        {
            w.CurrentAction = 0;
            w.PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_RAGEFIGHTER].PlaySpeed * 1.5f;
        }
        else
        {
            w.AnimationFrame = 2.f;
        }
        return w;
    }
    const bool animatedWeapon = (w.Type >= MODEL_SWORD && w.Type < MODEL_SWORD + MAX_ITEM_INDEX) ||
                                w.Type == MODEL_STINGER_BOW || w.Type == MODEL_FROST_MACE ||
                                w.Type == MODEL_ABSOLUTE_SCEPTER || w.Type == MODEL_RAVEN_STICK;
    if (animatedWeapon)
    {
        w.CurrentAction = 0;
        w.PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
        return w;
    }
    w.CurrentAction = 0;
    w.PlaySpeed = 0.f;
    w.AnimationFrame = 0.001f;
    w.PriorAnimationFrame = 0.f;
    return w;
}

void RenderWeaponsInHandPure(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;

    for (int i = 0; i < 2; ++i)
    {
        if (i == 0)
        {
            if (o->CurrentAction == PLAYER_ATTACK_SKILL_FURY_STRIKE && o->AnimationFrame <= 4.f)
                continue;
            if (c->PostMoveProcess_IsProcessing())
                continue;
        }

        const PART_t& weapon = c->Weapon[i];
        if (weapon.Type == -1 || weapon.Type == MODEL_BOLT || weapon.Type == MODEL_ARROWS ||
            weapon.Type == MODEL_DARK_RAVEN_ITEM)
        {
            continue;
        }

        PART_t drawPart = BuildHandWeaponDrawPartPure(o, weapon);
        if (g_CMonkSystem.IsSwordformGloves(drawPart.Type))
            g_CMonkSystem.RenderSwordformGloves(c, drawPart.Type, i, o->Alpha, Translate, Select);
        else
            RenderLinkObject(0.f, 0.f, 0.f, c, &drawPart, drawPart.Type, drawPart.Level, drawPart.ExcellentFlags,
                             false, Translate);
    }
}
}
}

bool RenderCharacterBackItem(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    const bool bindOnBack = Engine::Characters::ShouldBindBackWeaponForCharacter(c, o);
    if (o->Type != MODEL_PLAYER)
        return bindOnBack;

    Engine::Characters::RenderStowedWeaponsPure(c, o, bindOnBack, bTranslate);
    Engine::Characters::RenderBackQuestItemPure(c, o, bTranslate);
    RenderParts(c);

    if (!gMapManager.InChaosCastle())
    {
        Engine::Characters::RenderAvatarWingPure(c, o, bTranslate);
        Engine::Characters::RenderBackImpPure(c, bTranslate);
    }
    return bindOnBack;
}

namespace Engine::Characters
{
void RenderCharacterBackAndHandEquipmentPure(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const bool Translate = scratch.translate;
    if (!gMapManager.InChaosCastle() && !(gMapManager.IsCursedTemple() && !c->SafeZone))
        NextGradeObjectRender(c);

    for (int i = 0; i < 2; ++i)
    {
        if (g_CMonkSystem.EqualItemModelType(c->Weapon[i].Type) == MODEL_PHOENIX_SOUL_STAR)
        {
            const BYTE savedBone = c->Weapon[i].LinkBone;
            g_CMonkSystem.RenderPhoenixGloves(c, static_cast<BYTE>(i));
            c->Weapon[i].LinkBone = savedBone;
        }
    }

    if (!RenderCharacterBackItem(c, o, Translate))
        RenderWeaponsInHandPure(scratch);
}
}
