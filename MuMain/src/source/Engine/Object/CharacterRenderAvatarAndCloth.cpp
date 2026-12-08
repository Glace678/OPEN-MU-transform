// Purpose: Pure read-only avatar armor, costume disguises, cape tinting, and cloth mesh rendering.
// Entry points: ChooseCharacterCapeColorPure, RenderAvatarBodyAndCostumePure, RenderCharacterCapeAndClassMarkPure.
// Collaborators: ZzzCharacter.cpp, CharacterRenderPipeline.h, CharacterLuminosity.h, PhysicsManager, MonkSystem.
// Invariant: Never allocates or steps CPhysicsCloth (Move2), never spawns sprites/particles, never calls rand().
#include "stdafx.h"

#include <cmath>

#include "Character/CSParts.h"
#include "Character/CharacterManager.h"
#include "Engine/Object/CharacterLuminosity.h"
#include "Engine/Object/CharacterRenderPipeline.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Physics/PhysicsManager.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Guild/GuildCache.h"
#include "Network/Server/WSclient.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Scenes/SceneCore.h"
#include "World/MapInfra/MapManager.h"

namespace
{
using Engine::Characters::AvatarRenderScratch;
using Engine::Characters::DeterministicLuminositySample;

void ChooseSoccerTeamCapeColorPure(AvatarRenderScratch& scratch)
{
    auto* c          = scratch.character;
    auto& CloakLight = scratch.cloakLight;
    auto& bCloak     = scratch.cloak;
    if (c->GuildMarkIndex == -1)
        return;

    if (EnableSoccer && Hero && Hero->GuildMarkIndex >= 0)
    {
        if (wcscmp(GuildMark[Hero->GuildMarkIndex].GuildName, GuildMark[c->GuildMarkIndex].GuildName) == 0)
        {
            bCloak = true;
            if (HeroSoccerTeam == 0)
            {
                Vector(1.f, 0.2f, 0.f, CloakLight);
            }
            else
            {
                Vector(0.f, 0.2f, 1.f, CloakLight);
            }
        }
        if (wcscmp(GuildWarName, GuildMark[c->GuildMarkIndex].GuildName) == 0)
        {
            bCloak = true;
            if (HeroSoccerTeam == 0)
            {
                Vector(0.f, 0.2f, 1.f, CloakLight);
            }
            else
            {
                Vector(1.f, 0.2f, 0.f, CloakLight);
            }
        }
    }

    if (SoccerObserver)
    {
        if (wcscmp(SoccerTeamName[0], GuildMark[c->GuildMarkIndex].GuildName) == 0)
        {
            bCloak = true;
            Vector(1.f, 0.2f, 0.f, CloakLight);
        }
        if (wcscmp(SoccerTeamName[1], GuildMark[c->GuildMarkIndex].GuildName) == 0)
        {
            bCloak = true;
            Vector(0.f, 0.2f, 1.f, CloakLight);
        }
    }
}

int SelectBodyPartModelPure(AvatarRenderScratch& scratch, PART_t* p, int partIdx)
{
    auto* c  = scratch.character;
    auto* o  = scratch.object;
    int Type = p->Type;
    const auto baseClass = gCharacterManager.GetBaseClass(c->Class);

    if (baseClass == CLASS_SUMMONER)
    {
        const int nItemType    = (Type - MODEL_ITEM) / MAX_ITEM_INDEX;
        const int nItemSubType = (Type - MODEL_ITEM) % MAX_ITEM_INDEX;
        if (nItemType >= 7 && nItemType <= 11 && (nItemSubType == 10 || nItemSubType == 11))
            Type = MODEL_HELM2 + (nItemType - 7) * MODEL_ITEM_COMMON_NUM + nItemSubType - 10;
    }
    else if (baseClass == CLASS_RAGEFIGHTER)
    {
        Type = g_CMonkSystem.ModifyTypeCommonItemMonk(Type);
    }

    BMD* b = &Models[Type];
    if (baseClass == CLASS_RAGEFIGHTER)
        b->Skin = baseClass * 2 + gCharacterManager.IsThirdClass(c->Class);
    else
        b->Skin = baseClass * 2 + gCharacterManager.IsSecondClass(c->Class);

    if (baseClass == CLASS_DARK_LORD && partIdx == BODYPART_HELM)
    {
        o->BlendMeshLight = sinf(static_cast<float>(WorldTime) * 0.001f) * 0.1f + 0.7f;
        const int index   = Type - MODEL_HELM;
        if (index == 0 || index == 5 || index == 6 || index == 8 || index == 9)
        {
            Type              = MODEL_MASK_HELM + index;
            Models[Type].Skin = b->Skin;
        }
    }
    return Type;
}

void RenderEquippedBodyPartPure(AvatarRenderScratch& scratch, PART_t* p, int partIdx)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const int  Select    = scratch.select;
    const bool Translate = scratch.translate;
    const int  Type      = SelectBodyPartModelPure(scratch, p, partIdx);

    if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        int flags = RENDER_DOPPELGANGER | RENDER_TEXTURE;
        if (gMapManager.WorldActive != WD_65DOPPLEGANGER1)
            flags |= RENDER_BRIGHT;
        RenderPartObject(o, Type, p, c->Light, o->Alpha, p->Level, p->ExcellentFlags, p->AncientDiscriminator, false,
                         false, Translate, Select, flags);
        return;
    }

    const auto baseClass = gCharacterManager.GetBaseClass(c->Class);
    if (o->CurrentAction == PLAYER_SKILL_DRAGONKICK && baseClass == CLASS_RAGEFIGHTER)
    {
        RenderCharacter_AfterImage(c, p, Translate, Select, 2.5f, 1.0f);
        return;
    }
    if (o->CurrentAction == PLAYER_SKILL_DARKSIDE_READY && baseClass == CLASS_RAGEFIGHTER &&
        !(o->m_sTargetIndex < 0 || c->JumpTime > 0))
    {
        g_CMonkSystem.DarksideRendering(c, p, Translate, Select);
        return;
    }
    RenderPartObject(o, Type, p, c->Light, o->Alpha, p->Level, p->ExcellentFlags, p->AncientDiscriminator, false,
                     false, Translate, Select);
}

void RenderArmorGuildCrestPure(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (gMapManager.InChaosCastle())
        return;
    if (!(c->GuildMarkIndex >= 0 && o->Type == MODEL_PLAYER && o->Alpha != 0.0f &&
          (c->GuildMarkIndex == MARK_EDIT || !g_isCharacterBuff(o, eBuff_Cloaking))))
        return;

    CreateGuildMark(c->GuildMarkIndex);
    if (gCharacterManager.GetBaseClass(c->Class) != CLASS_RAGEFIGHTER)
    {
        RenderGuild(o, c->BodyPart[BODYPART_ARMOR].Type);
        return;
    }

    vec3_t vPos;
    const int armorType = c->BodyPart[BODYPART_ARMOR].Type;
    const bool largeChestArmor = (armorType == MODEL_SACRED_ARMOR || armorType == MODEL_STORM_HARD_ARMOR ||
                                  armorType == MODEL_PIERCING_ARMOR || armorType == MODEL_PHOENIX_SOUL_ARMOR);
    Vector(5.0f, 0.0f, largeChestArmor ? -35.0f : -21.0f, vPos);
    RenderGuild(o, armorType, vPos);
}

#ifndef GUILD_WAR_EVENT
void RenderChaosCastleAngelArmorPure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const int  Select    = scratch.select;
    const bool Translate = scratch.translate;
    int renderType       = RENDER_TEXTURE;
    if (c == Hero)
        renderType |= RENDER_CHROME;

    PART_t* p            = &c->BodyPart[BODYPART_HEAD];
    const auto baseClass = gCharacterManager.GetBaseClass(c->Class);
    if (o->CurrentAction == PLAYER_SKILL_DRAGONKICK && baseClass == CLASS_RAGEFIGHTER)
    {
        PART_t angelPart = *p;
        angelPart.Type   = MODEL_ANGEL;
        RenderCharacter_AfterImage(c, &angelPart, Translate, Select, 2.5f, 1.0f);
        return;
    }
    if (baseClass == CLASS_RAGEFIGHTER && o->m_sTargetIndex >= 0 && c->JumpTime <= 0)
    {
        PART_t angelPart = *p;
        angelPart.Type   = MODEL_ANGEL;
        g_CMonkSystem.DarksideRendering(c, &angelPart, Translate, Select);
        return;
    }
    RenderPartObject(o, MODEL_ANGEL, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select, renderType);
}
#endif

void RenderEquippedAvatarArmorPure(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
#ifndef GUILD_WAR_EVENT
    if (o->Kind == KIND_PLAYER && gMapManager.InChaosCastle())
    {
        RenderChaosCastleAngelArmorPure(scratch);
        RenderArmorGuildCrestPure(scratch);
        return;
    }
#endif
    for (int i = MAX_BODYPART - 1; i >= 0; --i)
    {
        PART_t* part = &c->BodyPart[i];
        if (part->Type != -1)
            RenderEquippedBodyPartPure(scratch, part, i);
    }
    RenderArmorGuildCrestPure(scratch);
}

void RenderRageFighterEventDisguisePure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const int  Select    = scratch.select;
    const bool Translate = scratch.translate;
    PART_t tempPart      = c->BodyPart[BODYPART_ARMOR];

    if (o->CurrentAction == PLAYER_SKILL_DRAGONKICK)
    {
        tempPart.Type = o->SubType;
        RenderCharacter_AfterImage(c, &tempPart, Translate, Select, 2.5f, 1.0f);
    }
    else if (o->CurrentAction == PLAYER_SKILL_DARKSIDE_READY || o->CurrentAction == PLAYER_SKILL_DARKSIDE_ATTACK)
    {
        if (o->m_sTargetIndex < 0 || c->JumpTime > 0)
        {
            RenderPartObject(o, o->SubType, &tempPart, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
        }
        else
        {
            tempPart.Type = o->SubType;
            g_CMonkSystem.DarksideRendering(c, &tempPart, Translate, Select);
        }
    }
    else
    {
        RenderPartObject(o, o->SubType, nullptr, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }

    if (o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL && c->m_pTempParts != nullptr)
        RenderParts(c);
}

void RenderAdministratorDisguisePure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const int  Select    = scratch.select;
    const bool Translate = scratch.translate;
    RenderPartObject(o, o->SubType, nullptr, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;

    vec3_t vLight;
    Vector(0.3f, 0.2f, 1.f, vLight);
    RenderAurora(BITMAP_MAGIC + 1, RENDER_BRIGHT, o->Position[0], o->Position[1], 2.5f, 2.5f, vLight);

    const float fLumi = sinf(static_cast<float>(WorldTime) * 0.0015f) * 0.3f + 0.5f;
    EnableAlphaBlend();
    Vector(fLumi, fLumi, fLumi, vLight);
    RenderTerrainAlphaBitmap(BITMAP_GM_AURORA, o->Position[0], o->Position[1], 1.5f, 1.5f, vLight,
                             static_cast<float>(WorldTime) * 0.01f);
    RenderTerrainAlphaBitmap(BITMAP_GM_AURORA, o->Position[0], o->Position[1], 1.f, 1.f, vLight,
                             -static_cast<float>(WorldTime) * 0.01f);

    if (auto* pCloth = static_cast<CPhysicsCloth*>(o->m_pCloth))
    {
        vec3_t whiteLight{1.f, 1.f, 1.f};
        for (int i = 0; i < o->m_byNumCloth; ++i)
        {
            if (pCloth[i].GetOwner() != nullptr)
                pCloth[i].Render(&whiteLight);
        }
    }
    DisableAlphaBlend();
}

void RenderChristmasCreatureDisguisePure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const int  Select    = scratch.select;
    const bool Translate = scratch.translate;
    vec3_t originPos;
    VectorCopy(o->Position, originPos);

    constexpr float kOffsets[3][2] = {{50.f, 50.f}, {-50.f, -50.f}, {50.f, -50.f}};
    for (const auto& offset : kOffsets)
    {
        VectorCopy(originPos, o->Position);
        o->Position[0] += offset[0];
        o->Position[1] += offset[1];
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
        RenderPartObject(o, o->SubType, nullptr, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    VectorCopy(originPos, o->Position);
}

bool IsSimplePlayerDisguiseSubType(int subType) noexcept
{
    return subType == MODEL_SKELETON_PCBANG || subType == MODEL_HALLOWEEN ||
           subType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER || subType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER ||
           subType == MODEL_PANDA || subType == MODEL_SKELETON_CHANGED;
}

bool ShouldRenderClothSegmentPure(AvatarRenderScratch& scratch, int segment)
{
    auto* c              = scratch.character;
    const auto& cloakRgb = scratch.cloakLight;
    const bool defaultCloakColor = (cloakRgb[0] == 1.f && cloakRgb[1] == 1.f && cloakRgb[2] == 1.f);
    const auto baseClass = gCharacterManager.GetBaseClass(c->Class);

    if (baseClass == CLASS_DARK_LORD)
    {
        const bool hasLordCape = (c->Wing.Type == MODEL_CAPE_OF_LORD || c->Wing.Type == MODEL_CAPE_OF_EMPEROR ||
                                  c->Wing.Type == MODEL_WING + 130);
        if (segment == 2 && !hasLordCape && defaultCloakColor)
            return false;
        if ((segment == 0 || segment == 1 || segment == 3) && g_ChangeRingMgr->CheckDarkLordHair(c->Object.SubType))
            return false;
    }

    if (baseClass == CLASS_RAGEFIGHTER)
    {
        const bool hasFighterCape = (c->Wing.Type == MODEL_CAPE_OF_FIGHTER || c->Wing.Type == MODEL_CAPE_OF_OVERRULE ||
                                     c->Wing.Type == MODEL_WING + 135);
        if (segment == 0 && !hasFighterCape && defaultCloakColor)
            return false;
    }

    if (segment == 0 && g_ChangeRingMgr->CheckDarkCloak(c->Class, c->Object.SubType))
        return false;

    return c->Object.SubType != MODEL_CURSEDTEMPLE_ALLIED_PLAYER &&
           c->Object.SubType != MODEL_CURSEDTEMPLE_ILLUSION_PLAYER;
}

bool IsBloodCastleRedTintSkeleton(EMonsterType m) noexcept
{
    return (m >= MONSTER_DARK_SKULL_SOLDIER_1 && m <= MONSTER_MAGIC_SKELETON_1) ||
           (m >= MONSTER_DARK_SKULL_SOLDIER_2 && m <= MONSTER_MAGIC_SKELETON_2) ||
           (m == MONSTER_GIANT_OGRE_3 || m == MONSTER_RED_SKELETON_KNIGHT_3 || m == MONSTER_MAGIC_SKELETON_3) ||
           (m >= MONSTER_DARK_SKULL_SOLDIER_4 && m <= MONSTER_MAGIC_SKELETON_4) ||
           (m >= MONSTER_DARK_SKULL_SOLDIER_5 && m <= MONSTER_MAGIC_SKELETON_5) ||
           (m >= MONSTER_DARK_SKULL_SOLDIER_6 && m <= MONSTER_MAGIC_SKELETON_6) ||
           (m >= MONSTER_CHIEF_SKELETON_WARRIOR_7 && m <= MONSTER_MAGIC_SKELETON_7);
}
}  // namespace

namespace Engine::Characters
{
void ChooseCharacterCapeColorPure(AvatarRenderScratch& scratch)
{
    auto* c       = scratch.character;
    auto* o       = scratch.object;
    scratch.fullset = (o->Type == MODEL_PLAYER && !c->HideShadow) ? CheckFullSet(c) : false;
    scratch.cloak   = false;

    const auto baseClass = gCharacterManager.GetBaseClass(c->Class);
    if ((c->Class == CLASS_DARK || baseClass == CLASS_DARK_LORD || baseClass == CLASS_RAGEFIGHTER) &&
        o->Type == MODEL_PLAYER && (!c->Change || o->Type == MODEL_PLAYER))
    {
        scratch.cloak = true;
    }

    if (c->MonsterIndex == MONSTER_DEATH_KING || c->MonsterIndex == MONSTER_NIGHTMARE)
        scratch.cloak = true;
    if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
        scratch.cloak = false;
    if (gMapManager.InChaosCastle())
        scratch.cloak = false;

    Vector(1.f, 1.f, 1.f, scratch.cloakLight);
    ChooseSoccerTeamCapeColorPure(scratch);

    if (g_DuelMgr.IsDuelEnabled())
    {
        if (g_DuelMgr.IsDuelPlayer(c, DUEL_ENEMY, FALSE))
        {
            scratch.cloak = true;
            Vector(1.f, 0.2f, 0.f, scratch.cloakLight);
        }
        else if (g_DuelMgr.IsDuelPlayer(c, DUEL_HERO, FALSE))
        {
            scratch.cloak = true;
            Vector(0.f, 0.2f, 1.f, scratch.cloakLight);
        }
    }
}

void SetCharacterLightingPure(AvatarRenderScratch& scratch)
{
    auto* c     = scratch.character;
    auto* o     = scratch.object;
    auto& Light = scratch.light;
    if (SceneFlag == CHARACTER_SCENE)
    {
        Vector(0.4f, 0.4f, 0.4f, Light);
    }
    else
    {
        RequestTerrainLight(o->Position[0], o->Position[1], Light);
    }

    VectorAdd(Light, o->Light, c->Light);
}

void ApplyCharacterSpecialModelShadingPure(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (o->Type == MODEL_DARK_PHEONIX_SHIELD)
    {
        Vector(0.6f, 0.6f, 0.6f, c->Light);
        return;
    }

    if (c->MonsterIndex < MONSTER_TERRIBLE_BUTCHER || c->MonsterIndex > MONSTER_DOPPELGANGER_SUM)
        return;

    c->HideShadow = true;
    o->BlendMesh  = -1;
    if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
    {
        Vector(0.5f, 0.7f, 1.0f, c->Light);
        o->Alpha = 0.7f;
        return;
    }

    const float clampedAlpha = o->Alpha < 0.f ? 0.f : o->Alpha;
    if (o->CurrentAction == PLAYER_DIE1)
    {
        Vector(1.0f * clampedAlpha, 0.3f * clampedAlpha, 0.1f * clampedAlpha, c->Light);
    }
    else
    {
        Vector(1.0f, 0.3f, 0.1f, c->Light);
    }
}

void ApplyHeroEquipmentBuffTintPure(AvatarRenderScratch& scratch)
{
    auto* c     = scratch.character;
    auto* o     = scratch.object;
    auto& Light = scratch.light;
    if (c != Hero || !CharacterAttribute)
        return;

    vec3_t abilityLight = {1.f, 1.f, 1.f};
    const BYTE ability  = CharacterAttribute->Ability;
    if (ability & ABILITY_FAST_ATTACK_SPEED)
    {
        abilityLight[0] *= 0.9f;
        abilityLight[1] *= 0.5f;
        abilityLight[2] *= 0.5f;
    }
    if (ability & ABILITY_PLUS_DAMAGE)
    {
        abilityLight[0] *= 0.5f;
        abilityLight[1] *= 0.9f;
        abilityLight[2] *= 0.5f;
    }
    if (ability & ABILITY_FAST_ATTACK_RING)
    {
        abilityLight[0] *= 0.9f;
        abilityLight[1] *= 0.5f;
        abilityLight[2] *= 0.5f;
    }
    if (ability & ABILITY_FAST_ATTACK_SPEED2)
    {
        abilityLight[0] *= 0.9f;
        abilityLight[1] *= 0.5f;
        abilityLight[2] *= 0.5f;
    }

    if (SceneFlag == CHARACTER_SCENE)
    {
        Vector(0.5f, 0.5f, 0.5f, Light);
        VectorAdd(Light, o->Light, c->Light);
    }
    else
    {
        VectorCopy(abilityLight, c->Light);
    }
}

void RenderAvatarBodyAndCostumePure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const int  Select    = scratch.select;
    const bool Translate = scratch.translate;

    if (o->Kind == KIND_NPC && gMapManager.WorldActive == WD_0LORENCIA && o->Type == MODEL_PLAYER &&
        (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        RenderPartObject(o, o->SubType, nullptr, c->Light, o->Alpha, c->Level, 0, 0, false, false, Translate, Select);
        return;
    }

    const bool isRageFighter = (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER);
    const bool isRfDisguise  = (o->SubType == MODEL_SKELETON_PCBANG || o->SubType == MODEL_HALLOWEEN ||
                                o->SubType == MODEL_PANDA || o->SubType == MODEL_SKELETON_CHANGED ||
                                o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL || o->SubType == MODEL_SKELETON1);
    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && isRageFighter && isRfDisguise)
    {
        RenderRageFighterEventDisguisePure(scratch);
        return;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && IsSimplePlayerDisguiseSubType(o->SubType))
    {
        RenderPartObject(o, o->SubType, nullptr, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
        return;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
    {
        RenderPartObject(o, o->SubType, nullptr, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
        if (c->m_pTempParts != nullptr)
            RenderParts(c);
        return;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_GM_CHARACTER)
    {
        RenderAdministratorDisguisePure(scratch);
        return;
    }

    if (o->Type == MODEL_PLAYER && (o->SubType == MODEL_XMAS_EVENT_CHA_SSANTA ||
                                    o->SubType == MODEL_XMAS_EVENT_CHA_SNOWMAN ||
                                    o->SubType == MODEL_XMAS_EVENT_CHA_DEER))
    {
        RenderChristmasCreatureDisguisePure(scratch);
        return;
    }

    if (o->Type == MODEL_PLAYER && (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        RenderPartObject(o, o->SubType, nullptr, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
        return;
    }

    if (!c->Change)
        RenderEquippedAvatarArmorPure(scratch);
}

void RenderCharacterCapeAndClassMarkPure(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (!scratch.cloak || !o->m_pCloth || g_isCharacterBuff(o, eBuff_Cloaking))
        return;

    auto* pCloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
    for (int i = 0; i < o->m_byNumCloth; ++i)
    {
        if (!ShouldRenderClothSegmentPure(scratch, i) || pCloth[i].GetOwner() == nullptr)
            continue;
        pCloth[i].Render(&scratch.cloakLight);
    }
}

void ApplyCharacterBloodCastleAndMurdererTintPure(AvatarRenderScratch& scratch)
{
    auto* c            = scratch.character;
    auto* o            = scratch.object;
    scratch.luminosity = DeterministicLuminositySample(WorldTime, c->Key, 0x101u);

    if (c->PK >= PVP_MURDERER2)
    {
        Vector(1.f, 0.1f, 0.1f, c->Light);
        return;
    }

    VectorAdd(scratch.light, o->Light, c->Light);
    const int nCastle = BLOODCASTLE_NUM + (gMapManager.WorldActive - WD_11BLOODCASTLE_END);
    if (nCastle > 0 && nCastle <= BLOODCASTLE_NUM && IsBloodCastleRedTintSkeleton(c->MonsterIndex))
    {
        const int level = nCastle / 3;
        if (level > 0)
            Vector(static_cast<float>(level) * 0.5f, 0.1f, 0.1f, c->Light);
    }
}
}
