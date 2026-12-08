// Purpose: Fixed-step 25 Hz weapon ambient glows, cast auras, combat buffs/debuffs, and full-set emitters.
// Entry points: StepCriticalDamageWeaponAura, StepHeldWeaponAmbientGlow, StepCharacterModelBuffs.
// Collaborators: CharacterVisualStep.cpp, CharacterLinkedEquipment.cpp, SummonSystem, PartyManager, MapHeaders.
// Invariant: Invoked strictly during the 25 Hz character visual step; never invoked during RenderCharacter.
#include "stdafx.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Audio/DSPlaySound.h"
#include "Character/CharacterManager.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/Object/CharacterRenderPipeline.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzObject.h"
#include "Guild/UIGuildInfo.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Social/PartyManager.h"
#include "Render/Effects/ZzzEffect.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/w_MapHeaders.h"

void RenderProtectGuildMark(CHARACTER* c)
{
    if (c->GuildType != GT_ANGEL)
        return;

    if (c->ProtectGuildMarkWorldTime == 0 || WorldTime - c->ProtectGuildMarkWorldTime > 5000.0f)
    {
        OBJECT* o = &c->Object;
        CreateEffect(MODEL_PROTECTGUILD, o->Position, o->Angle, o->Light, 0, o);
        c->ProtectGuildMarkWorldTime = WorldTime;
    }
}

namespace Engine::Characters
{
void UpdateEquippedWeaponAnimationState(OBJECT* o, PART_t* w)
{
    const bool bowAction = (o->CurrentAction == PLAYER_ATTACK_BOW || o->CurrentAction == PLAYER_ATTACK_CROSSBOW ||
                            o->CurrentAction == PLAYER_ATTACK_FLY_BOW ||
                            o->CurrentAction == PLAYER_ATTACK_FLY_CROSSBOW);
    if (bowAction)
    {
        w->CurrentAction = (w->Type == MODEL_STINGER_BOW) ? 1 : 0;
        w->PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_ATTACK_BOW].PlaySpeed;
        return;
    }
    if (w->Type == MODEL_FLAIL)
    {
        const bool rightSwing = (o->CurrentAction >= PLAYER_ATTACK_SWORD_RIGHT1 &&
                                 o->CurrentAction <= PLAYER_ATTACK_SWORD_RIGHT2);
        w->CurrentAction = rightSwing ? 2 : 1;
        const int actionRef = rightSwing ? PLAYER_ATTACK_SWORD_RIGHT1 : PLAYER_STOP_MALE;
        w->PlaySpeed = Models[MODEL_PLAYER].Actions[actionRef].PlaySpeed;
        return;
    }
    if (w->Type == MODEL_CRYSTAL_SWORD)
    {
        w->CurrentAction = 0;
        w->PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed * 2.f;
        return;
    }
    if (w->Type == MODEL_STAFF_OF_RESURRECTION)
    {
        w->CurrentAction = 0;
        w->PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed * 15.f;
        return;
    }
    if (w->Type == MODEL_PHOENIX_SOUL_STAR)
    {
        if (w->AnimationFrame < 2.f)
        {
            w->CurrentAction = 0;
            w->PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_RAGEFIGHTER].PlaySpeed * 1.5f;
            PlayBuffer(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02);
        }
        else
        {
            w->AnimationFrame = 2.f;
        }
        return;
    }
    const bool animatedWeapon = (w->Type >= MODEL_SWORD && w->Type < MODEL_SWORD + MAX_ITEM_INDEX) ||
                                w->Type == MODEL_STINGER_BOW || w->Type == MODEL_FROST_MACE ||
                                w->Type == MODEL_ABSOLUTE_SCEPTER || w->Type == MODEL_RAVEN_STICK;
    if (animatedWeapon)
    {
        w->CurrentAction = 0;
        w->PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
        return;
    }
    w->CurrentAction = 0;
    w->PlaySpeed = 0.f;
    w->AnimationFrame = 0.001f;
    w->PriorAnimationFrame = 0.f;
}

void StepCriticalDamageWeaponAura(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    constexpr float kCritDamageEffectInterval = 1200.0f;
    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;
    if (!(g_isCharacterBuff(o, eBuff_AddCriticalDamage) && o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER &&
          c->LastCritDamageEffect < WorldTime - kCritDamageEffectInterval))
    {
        return;
    }

    c->LastCritDamageEffect = WorldTime;
    const bool renderSkillWave = (rand() % 20) != 0;
    short weaponType = -1;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 0.6f, 0.3f, Light);
    if (c->Weapon[0].Type != -1 && c->Weapon[0].Type != MODEL_ARROWS &&
        c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        if (c->Weapon[0].Type >= MODEL_BOW && c->Weapon[0].Type < MODEL_BOW + MAX_ITEM_INDEX)
            weaponType = 1;
        CreateEffect(BITMAP_FLARE_FORCE, Position, o->Angle, o->Light, 1, o, weaponType, c->Weapon[0].LinkBone);
        if (!renderSkillWave)
            CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
    }
    if (c->Weapon[1].Type != -1 && c->Weapon[1].Type != MODEL_BOLT &&
        c->Weapon[1].LinkBone >= 0 && c->Weapon[1].LinkBone < b->NumBones &&
        (c->Weapon[1].Type < MODEL_SHIELD || c->Weapon[1].Type >= MODEL_SHIELD + MAX_ITEM_INDEX))
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[1].LinkBone], p, Position, true);
        if (c->Weapon[1].Type >= MODEL_BOW && c->Weapon[1].Type < MODEL_BOW + MAX_ITEM_INDEX)
            weaponType = 1;
        CreateEffect(BITMAP_FLARE_FORCE, Position, o->Angle, o->Light, 1, o, weaponType, c->Weapon[1].LinkBone);
        if (!renderSkillWave)
            CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
    }
    PlayBuffer(SOUND_CRITICAL, o);
}

namespace
{
struct HeldSwordGlow
{
    int model;
    float length;
    float height;
};

constexpr HeldSwordGlow kHeldSwordGlows[] = {
    {MODEL_SWORD_OF_ASSASSIN, 110.f, 5.f},
    {MODEL_BLADE, 110.f, 5.f},
    {MODEL_DOUBLE_BLADE, 110.f, 5.f},
    {MODEL_SERPENT_SWORD, 110.f, -5.f},
    {MODEL_SWORD_OF_SALAMANDER, 110.f, -5.f},
    {MODEL_FALCHION, 110.f, 0.f},
    {MODEL_LIGHT_SABER, 110.f, 0.f},
    {MODEL_LIGHTING_SWORD, 150.f, 0.f},
    {MODEL_LEGENDARY_SWORD, 150.f, 0.f},
    {MODEL_HELIACAL_SWORD, 160.f, 0.f},
};

bool TryStepHeldSwordGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    static constexpr auto glowBySword = [] {
        std::array<const HeldSwordGlow*, MAX_ITEM_INDEX> indexed{};
        for (const auto& glow : kHeldSwordGlows)
            indexed[glow.model - MODEL_SWORD] = &glow;
        return indexed;
    }();
    const int modelIndex = w->Type - MODEL_SWORD;
    if (modelIndex < 0 || modelIndex >= MAX_ITEM_INDEX)
        return false;
    const auto* glow = glowBySword[modelIndex];
    if (!glow)
        return false;

    auto* o = scratch.object;
    if (w->Type == MODEL_HELIACAL_SWORD)
        Vector(scratch.luminosity, scratch.luminosity, scratch.luminosity, scratch.light);
    Vector(0.f, -glow->length, glow->height, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
    CreateSprite(BITMAP_LIGHT, scratch.relative, 1.4f, scratch.light, o);
    return true;
}

void StepHeldDarkBreakerGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    const float scale = sinf(static_cast<float>(WorldTime) * 0.004f) * 10.f + 20.f;
    vec3_t pos1, pos2;

    Vector(0.f, -20.f, -40.f, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, pos1, true);
    Vector(0.f, -160.f, -10.f, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, pos2, true);
    CreateJoint(BITMAP_FLARE + 1, pos1, pos2, o->Angle, 4, o, scale);

    Vector(0.f, -10.f, 28.f, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, pos1, true);
    Vector(0.f, -145.f, 18.f, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, pos2, true);
    CreateJoint(BITMAP_FLARE + 1, pos1, pos2, o->Angle, 4, o, scale);
}

void StepHeldThunderBladeGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    Vector(0.f, -20.f, 15.f, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);

    float scale = sinf(static_cast<float>(WorldTime) * 0.004f) * 0.3f + 0.3f;
    Vector(scale * 0.2f, scale * 0.2f, scale, scratch.light);
    CreateSprite(BITMAP_SHINY + 1, scratch.relative, scale + 1.f, scratch.light, o, 0);

    Vector(0.f, -133.f, 7.f, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.position, true);

    scale = (scale * 20.f) + 20.f;
    for (int j = 0; j < 3; ++j)
        CreateJoint(BITMAP_JOINT_THUNDER, scratch.relative, scratch.position, o->Angle, 10, nullptr, scale);
}

void StepHeldDragonSoulStaffGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    const float lumi = scratch.luminosity;
    Vector(0.f, -120.f, 5.f, scratch.position);
    Vector(lumi * 0.6f, lumi * 0.6f, lumi * 2.f, scratch.light);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
    CreateSprite(BITMAP_SHINY + 1, scratch.relative, 1.5f, scratch.light, o);
    CreateSprite(BITMAP_LIGHT, scratch.relative, lumi + 1.f, scratch.light, o);

    Vector(0.f, 100.f, 10.f, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
    CreateSprite(BITMAP_LIGHT, scratch.relative, lumi + 1.f, scratch.light, o);
}

void StepHeldSimpleStaffOrShieldGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    const float lumi = scratch.luminosity;
    if (w->Type == MODEL_GORGON_STAFF)
    {
        Vector(0.f, -90.f, 0.f, scratch.position);
        Vector(lumi * 0.4f, lumi * 0.8f, lumi * 0.6f, scratch.light);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
        CreateSprite(BITMAP_SHINY + 1, scratch.relative, 2.f, scratch.light, o);
        return;
    }
    if (w->Type == MODEL_LEGENDARY_SHIELD)
    {
        Vector(20.f, 0.f, 0.f, scratch.position);
        Vector(lumi * 0.4f, lumi * 0.6f, lumi * 1.5f, scratch.light);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
        CreateSprite(BITMAP_SHINY + 1, scratch.relative, 1.5f, scratch.light, o);
        return;
    }
    Vector(0.f, -145.f, 0.f, scratch.position);
    Vector(lumi * 0.4f, lumi * 0.6f, lumi, scratch.light);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
    CreateSprite(BITMAP_SHINY + 1, scratch.relative, 1.5f, scratch.light, o);
    CreateSprite(BITMAP_LIGHTNING + 1, scratch.relative, 0.3f, scratch.light, o);
}

void StepHeldChaosLightningStaffGlow(AvatarRenderScratch& scratch)
{
    const float lumi = scratch.luminosity;
    Vector(lumi * 0.4f, lumi * 0.6f, lumi, scratch.light);
    RenderBrightEffect(scratch.model, BITMAP_SHINY + 1, 27, 2.f, scratch.light, scratch.object);
    for (int j = 28; j <= 37; ++j)
        RenderBrightEffect(scratch.model, BITMAP_LIGHT, j, 1.5f, scratch.light, scratch.object);
}

void StepHeldStaffOfResurrectionGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    const float lumi = scratch.luminosity;
    Vector(0.f, -145.f, 0.f, scratch.position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
    Vector(lumi, lumi * 0.6f, lumi * 0.4f, scratch.light);
    CreateSprite(BITMAP_SPARK, scratch.relative, 3.f, scratch.light, o);
    CreateSprite(BITMAP_SHINY + 2, scratch.relative, 1.5f, scratch.light, o);

    for (int j = 0; j < 4; ++j)
    {
        Vector(static_cast<float>(rand() % 20 - 10), static_cast<float>(rand() % 20 - 10) - 90.f,
               static_cast<float>(rand() % 20 - 10), scratch.position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
        if (rand_fps_check(1))
            CreateParticle(BITMAP_SPARK, scratch.relative, o->Angle, scratch.light, 1);
    }

    Vector(lumi, lumi * 0.2f, lumi * 0.1f, scratch.light);
    for (int j = 0; j < 10; ++j)
    {
        if (rand() % 4 < 3)
        {
            Vector(0.f, static_cast<float>(-j * 20) + 60.f, 0.f, scratch.position);
            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
            CreateSprite(BITMAP_LIGHT, scratch.relative, 1.f, scratch.light, o);
        }
    }
}

void StepHeldSummonerStickGlow(AvatarRenderScratch& scratch, int modelType)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    if (modelType == MODEL_VIOLENT_WIND_STICK)
    {
        Vector(scratch.luminosity * 0.2f, scratch.luminosity * 0.3f, scratch.luminosity * 1.4f, scratch.light);
        Vector(0.f, 0.f, 0.f, scratch.position);
        b->TransformPosition(BoneTransform[1], scratch.position, scratch.relative, true);
        CreateSprite(BITMAP_SHINY + 1, scratch.relative, 1.f, scratch.light, o, -static_cast<int>(WorldTime) * 0.1f);
        b->TransformPosition(BoneTransform[2], scratch.position, scratch.relative, true);
        CreateSprite(BITMAP_SHINY + 1, scratch.relative, 0.5f, scratch.light, o, static_cast<int>(WorldTime) * 0.1f);
        return;
    }
    if (modelType == MODEL_RED_WING_STICK)
    {
        Vector(scratch.luminosity, scratch.luminosity * 0.3f, scratch.luminosity * 0.4f, scratch.light);
        Vector(0.f, 0.f, 0.f, scratch.position);
        b->TransformPosition(BoneTransform[1], scratch.position, scratch.relative, true);
        CreateSprite(BITMAP_SHINY + 1, scratch.relative, 1.f, scratch.light, o, -static_cast<int>(WorldTime) * 0.1f);
        CreateSprite(BITMAP_SHINY + 1, scratch.relative, 1.f, scratch.light, o, -static_cast<int>(WorldTime) * 0.13f);
        return;
    }
    const float wave = absf(sinf(static_cast<float>(WorldTime) * 0.002f));
    const float scale = wave * 0.2f;
    scratch.luminosity = wave * 0.4f;
    Vector(0.5f + scratch.luminosity, 0.2f + scratch.luminosity, 0.9f + scratch.luminosity, scratch.light);
    if (modelType == MODEL_ANCIENT_STICK)
    {
        for (int j = 1; j <= 4; ++j)
            RenderBrightEffect(b, BITMAP_LIGHT, j, scale + 1.0f, scratch.light, o);
        return;
    }
    if (modelType == MODEL_DEMONIC_STICK)
    {
        for (int j = 1; j <= 2; ++j)
        {
            RenderBrightEffect(b, BITMAP_SHINY + 1, j, scale + 1.0f, scratch.light, o);
            RenderBrightEffect(b, BITMAP_LIGHT, j, scale + 1.0f, scratch.light, o);
        }
        Vector(0.8f + scratch.luminosity, 0.6f + scratch.luminosity, 0.3f + scratch.luminosity, scratch.light);
        RenderBrightEffect(b, BITMAP_LIGHT, 3, scale + 1.0f, scratch.light, o);
        return;
    }
    for (int j = 2; j <= 3; ++j)
        RenderBrightEffect(b, BITMAP_LIGHT, j, scale + 1.0f, scratch.light, o);
    Vector(0.8f + scratch.luminosity, 0.6f + scratch.luminosity, 0.3f + scratch.luminosity, scratch.light);
    RenderBrightEffect(b, BITMAP_SHINY + 2, 2, scale + 1.0f, scratch.light, o);
}

void StepHeldEternalWingStickGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    Vector(1.0f, 0.2f, 0.1f, scratch.light);
    Vector(0.f, 0.f, 0.f, scratch.position);
    b->TransformPosition(BoneTransform[2], scratch.position, scratch.relative, true);
    CreateSprite(BITMAP_EVENT_CLOUD, scratch.relative, 0.25f, scratch.light, o, -static_cast<int>(WorldTime) * 0.1f);
    CreateSprite(BITMAP_EVENT_CLOUD, scratch.relative, 0.25f, scratch.light, o, -static_cast<int>(WorldTime) * 0.2f);
    Vector(1.0f, 0.4f, 0.3f, scratch.light);
    RenderBrightEffect(b, BITMAP_SHINY + 1, 2, 1.0f, scratch.light, o);
    Vector(1.0f, 0.2f, 0.0f, scratch.light);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_SPARK + 1, scratch.relative, o->Angle, scratch.light, 16, 1.0f);
        CreateParticle(BITMAP_SPARK + 1, scratch.relative, o->Angle, scratch.light, 23, 1.0f);
    }
#ifdef ASG_ADD_ETERNALWING_STICK_EFFECT
    if (rand_fps_check(20))
        CreateParticle(BITMAP_SPARK + 1, scratch.relative, o->Angle, scratch.light, 20, 1.0f);
    Vector(1.0f, 0.0f, 0.0f, scratch.light);
    RenderBrightEffect(b, BITMAP_LIGHT, 2, 3.0f, scratch.light, o);
#endif
}

void StepHeldCrossbowOrAxeGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    const float lumi = scratch.luminosity;
    if (w->Type == MODEL_SAINT_CROSSBOW)
    {
        Vector(lumi * 0.4f, lumi * 0.6f, lumi, scratch.light);
        for (int j = 0; j < 6; ++j)
        {
            Vector(0.f, -10.f, static_cast<float>(-j * 20), scratch.position);
            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
            CreateSprite(BITMAP_LIGHT, scratch.relative, 2.f, scratch.light, o);
        }
        return;
    }
    if (w->Type == MODEL_CRYSTAL_SWORD)
    {
        Vector(lumi, lumi * 0.6f, lumi * 0.4f, scratch.light);
        for (int j = 0; j < 8; ++j)
        {
            if (rand() % 4 < 3)
            {
                Vector(0.f, static_cast<float>(-j * 20) - 30.f, 0.f, scratch.position);
                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative,
                                                  true);
                CreateSprite(BITMAP_LIGHT, scratch.relative, 1.f, scratch.light, o);
            }
        }
        return;
    }
    if (w->Type == MODEL_CHAOS_DRAGON_AXE)
    {
        Vector(0.f, -84.f, 0.f, scratch.position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
        const float scale = sinf(static_cast<float>(WorldTime) * 0.004f) * 0.3f + 0.7f;
        Vector(scale, scale * 0.2f, scale * 0.1f, scratch.light);
        CreateSprite(BITMAP_SHINY + 1, scratch.relative, scale + 1.5f, scratch.light, o);
        for (int j = 0; j < 5; ++j)
        {
            Vector(0.f, static_cast<float>(-j * 20) - 10.f, 0.f, scratch.position);
            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
            CreateSprite(BITMAP_SHINY + 1, scratch.relative, 1.f, scratch.light, o);
        }
        Vector(scale * 0.5f, scale * 0.1f, scale * 0.05f, scratch.light);
        RenderBrightEffect(scratch.model, BITMAP_SHINY + 1, 2, 1.f, scratch.light, o);
        RenderBrightEffect(scratch.model, BITMAP_SHINY + 1, 6, 1.f, scratch.light, o);
        return;
    }
    if (w->Type == MODEL_BLUEWING_CROSSBOW)
    {
        Vector(lumi * 0.2f, lumi * 0.4f, lumi * 0.6f, scratch.light);
    }
    else
    {
        Vector(lumi * 0.6f, lumi * 0.4f, lumi * 0.2f, scratch.light);
    }
    for (int j = 0; j < 6; ++j)
    {
        Vector(0.f, -20.f, static_cast<float>(-j * 20), scratch.position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], scratch.position, scratch.relative, true);
        CreateSprite(BITMAP_LIGHT, scratch.relative, 2.f, scratch.light, o);
    }
}
}

void StepHeldWeaponAmbientGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    if (TryStepHeldSwordGlow(scratch, w))
        return;

    switch (w->Type)
    {
        case MODEL_DARK_BREAKER:
            StepHeldDarkBreakerGlow(scratch, w);
            break;
        case MODEL_THUNDER_BLADE:
            StepHeldThunderBladeGlow(scratch, w);
            break;
        case MODEL_DRAGON_SOUL_STAFF:
            StepHeldDragonSoulStaffGlow(scratch, w);
            break;
        case MODEL_GORGON_STAFF:
        case MODEL_LEGENDARY_SHIELD:
        case MODEL_LEGENDARY_STAFF:
            StepHeldSimpleStaffOrShieldGlow(scratch, w);
            break;
        case MODEL_CHAOS_LIGHTNING_STAFF:
            StepHeldChaosLightningStaffGlow(scratch);
            break;
        case MODEL_STAFF_OF_RESURRECTION:
            StepHeldStaffOfResurrectionGlow(scratch, w);
            break;
        case MODEL_VIOLENT_WIND_STICK:
        case MODEL_RED_WING_STICK:
        case MODEL_ANCIENT_STICK:
        case MODEL_DEMONIC_STICK:
        case MODEL_STORM_BLITZ_STICK:
            StepHeldSummonerStickGlow(scratch, w->Type);
            break;
        case MODEL_ETERNAL_WING_STICK:
            StepHeldEternalWingStickGlow(scratch);
            break;
        case MODEL_SAINT_CROSSBOW:
        case MODEL_CRYSTAL_SWORD:
        case MODEL_CHAOS_DRAGON_AXE:
        case MODEL_BLUEWING_CROSSBOW:
        case MODEL_AQUAGOLD_CROSSBOW:
            StepHeldCrossbowOrAxeGlow(scratch, w);
            break;
    }
}

void StepBackImpVisuals(CHARACTER* c, OBJECT* o)
{
    if (c->Helper.Type != MODEL_IMP)
        return;

    const int armorType = c->BodyPart[BODYPART_ARMOR].Type;
    const bool largeMonkArmor = gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER &&
                                (armorType == MODEL_SACRED_ARMOR || armorType == MODEL_STORM_HARD_ARMOR ||
                                 armorType == MODEL_PIERCING_ARMOR || armorType == MODEL_PHOENIX_SOUL_ARMOR);
    vec3_t relativePos;
    Vector(20.f, largeMonkArmor ? -5.f : 0.f, largeMonkArmor ? 35.f : 15.f, relativePos);

    vec3_t worldPos;
    Models[o->Type].TransformPosition(o->BoneTransform[34], relativePos, worldPos, true);

    const float luminosity = static_cast<float>(rand() % 30 + 70) * 0.01f;
    vec3_t light;
    Vector(luminosity * 0.5f, 0.f, 0.f, light);
    CreateSprite(BITMAP_LIGHT, worldPos, 1.5f, light, o);
}

namespace
{
bool StepFlashPartyLinks(CHARACTER* caster, OBJECT* object, vec3_t position)
{
    if (PartyNumber <= 0)
        return true;
    if (!g_pPartyManager->IsPartyMemberChar(caster))
        return false;

    for (int i = 0; i < PartyNumber; ++i)
    {
        const int targetIndex = Party[i].index;
        if (targetIndex < 0 || targetIndex >= MAX_CHARACTERS_CLIENT)
            continue;
        CHARACTER* target = &CharactersClient[targetIndex];
        if (target == caster)
            continue;

        VectorCopy(target->Object.Position, position);
        position[2] += 150.f;
        CreateJoint(BITMAP_JOINT_ENERGY, position, position, object->Angle, 12, object, 20.f);
        CreateJoint(BITMAP_JOINT_ENERGY, position, position, object->Angle, 13, object, 20.f);
    }
    return true;
}

bool StepFlashCastAura(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    const bool darkLordFlash = (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD ||
                                o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
                                o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH);
    if (!darkLordFlash)
    {
        if (g_isCharacterBuff(o, eBuff_Cloaking) && c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
        {
            b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], scratch.relative, scratch.position, true);
            Vector(0.1f, 0.1f, 1.f, scratch.light);
            const float scale = o->AnimationFrame * 0.1f;
            CreateSprite(BITMAP_LIGHTNING + 1, scratch.position, scale * 0.3f, scratch.light, o);
            CreateSprite(BITMAP_LIGHTNING + 1, scratch.position, scale, o->Light, o,
                         -static_cast<int>(WorldTime) * 0.1f);
            CreateSprite(BITMAP_LIGHTNING + 1, scratch.position, scale * 2.5f, o->Light, o,
                         static_cast<int>(WorldTime) * 0.1f);
        }
        return true;
    }

    if (o->AnimationFrame >= 1.2f && o->AnimationFrame < 1.6f)
    {
        CreateEffect(BITMAP_GATHERING, o->Position, o->Angle, o->Light, 2, o);
        PlayBuffer(SOUND_ELEC_STRIKE_READY);
    }
    if (o->AnimationFrame < 2.f && !StepFlashPartyLinks(c, o, scratch.position))
        return false;

    if (o->AnimationFrame >= 7.f && o->AnimationFrame < 8.f)
    {
        if (c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
            b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], scratch.relative, scratch.position, true);
        else
            VectorCopy(o->Position, scratch.position);

        vec3_t angle, light;
        Vector(0.8f, 0.5f, 1.f, light);
        Vector(180.f, 45.f, 0.f, angle);
        CreateEffect(MODEL_DARKLORD_SKILL, scratch.position, angle, light, 2);
        Vector(0.f, 0.f, o->Angle[2], angle);
        CreateEffect(MODEL_DARKLORD_SKILL, scratch.position, angle, light, 2);
    }
    return true;
}

void StepLightningOrbCastAura(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    vec3_t relativePos{0.f, 0.f, 0.f};
    vec3_t worldPos{0.f, 0.f, 0.f};
    vec3_t light{0.2f, 0.2f, 1.0f};
    scratch.model->TransformPosition(o->BoneTransform[27], relativePos, worldPos, true);
    CreateEffect(MODEL_FENRIR_THUNDER, worldPos, o->Angle, light, 2, o);
    CreateEffect(MODEL_FENRIR_THUNDER, worldPos, o->Angle, light, 2, o);
}

struct SummonerCastColors
{
    int skill;
    vec3_t shiny;
    vec3_t pin;
    vec3_t particles;
    bool blind = false;
};

constexpr SummonerCastColors kSummonerCastColors[] = {
    {AT_SKILL_ALICE_SLEEP, {0.5f, 0.2f, 0.8f}, {0.7f, 0.0f, 0.8f}, {0.6f, 0.1f, 0.8f}},
    {AT_SKILL_ALICE_SLEEP_STR, {0.5f, 0.2f, 0.8f}, {0.7f, 0.0f, 0.8f}, {0.6f, 0.1f, 0.8f}},
    {AT_SKILL_ALICE_BLIND, {1.f, 1.f, 1.f}, {1.f, 1.f, 1.f}, {1.f, 1.f, 1.f}, true},
    {AT_SKILL_ALICE_THORNS, {0.8f, 0.5f, 0.2f}, {0.8f, 0.5f, 0.2f}, {0.8f, 0.5f, 0.2f}},
    {AT_SKILL_ALICE_BERSERKER, {1.f, 0.1f, 0.2f}, {1.f, 0.1f, 0.2f}, {1.f, 0.1f, 0.2f}},
    {AT_SKILL_ALICE_BERSERKER_STR, {1.f, 0.1f, 0.2f}, {1.f, 0.1f, 0.2f}, {1.f, 0.1f, 0.2f}},
    {AT_SKILL_ALICE_WEAKNESS, {0.8f, 0.1f, 0.1f}, {0.8f, 0.1f, 0.1f}, {0.8f, 0.1f, 0.1f}},
    {AT_SKILL_ALICE_ENERVATION, {0.25f, 1.f, 0.7f}, {0.25f, 1.f, 0.7f}, {0.25f, 1.f, 0.7f}},
};

void StepSummonerCastAura(AvatarRenderScratch& scratch)
{
    if (!Hero || !CharacterAttribute)
        return;
    auto* o = scratch.object;
    const int skillType = CharacterAttribute->Skill[Hero->CurrentSkill];
    vec3_t relativePos{0.f, 0.f, 0.f};
    vec3_t worldPos{0.f, 0.f, 0.f};
    vec3_t light{1.f, 1.f, 1.f};
    scratch.model->TransformPosition(o->BoneTransform[37], relativePos, worldPos, true);
    const float rot = static_cast<float>(WorldTime * 0.0006) * 360.0f;

    const auto* colors = std::ranges::find(kSummonerCastColors, skillType, &SummonerCastColors::skill);
    if (colors != std::end(kSummonerCastColors))
    {
        const int spriteKind = colors->blind ? 1 : 0;
        VectorCopy(colors->shiny, light);
        CreateSprite(BITMAP_SHINY + 5, worldPos, 1.0f, light, o, rot, spriteKind);
        CreateSprite(BITMAP_SHINY + 5, worldPos, 0.7f, light, o, -rot, spriteKind);
        VectorCopy(colors->pin, light);
        CreateSprite(BITMAP_PIN_LIGHT, worldPos, 1.7f, light, o, static_cast<float>(rand() % 360), spriteKind);
        CreateSprite(BITMAP_PIN_LIGHT, worldPos, 1.5f, light, o, static_cast<float>(rand() % 360), spriteKind);
    }
    if (rand_fps_check(1) && colors != std::end(kSummonerCastColors))
    {
        VectorCopy(colors->particles, light);
        CreateParticle(BITMAP_LIGHT + 2, worldPos, o->Angle, light, colors->blind ? 4 : 0, 1.0f);
        CreateParticle(BITMAP_CLUD64, worldPos, o->Angle, light, colors->blind ? 5 : 3, 0.5f);
    }
}

void StepChainLightningCastAura(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    vec3_t relativePos{0.f, 0.f, 0.f};
    vec3_t worldPos{0.f, 0.f, 0.f};
    vec3_t light{0.4f, 0.4f, 0.8f};

    for (int bone : {37, 28})
    {
        scratch.model->TransformPosition(o->BoneTransform[bone], relativePos, worldPos, true);
        if (rand_fps_check(1))
        {
            CreateEffect(MODEL_FENRIR_THUNDER, worldPos, o->Angle, light, 2, o);
            CreateEffect(MODEL_FENRIR_THUNDER, worldPos, o->Angle, light, 2, o);
        }
        CreateSprite(BITMAP_LIGHT, worldPos, 1.5f, light, o, 0.f);
    }
}

void StepCombatPowerBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    const bool hasAttackBuff = g_isCharacterBuff(o, eBuff_Attack) || g_isCharacterBuff(o, eBuff_HelpNpc);
    if ((!hasAttackBuff && !g_isCharacterBuff(o, eBuff_Defense)) || g_isCharacterBuff(o, eBuff_Cloaking))
        return;

    if (hasAttackBuff)
    {
        for (int i = 0; i < 2; ++i)
        {
            if (c->Weapon[i].Type == -1 || c->Weapon[i].LinkBone < 7 || c->Weapon[i].LinkBone >= b->NumBones)
                continue;
            const float lumi = static_cast<float>(rand() % 30 + 70) * 0.01f;
            Vector(lumi, lumi * 0.3f, lumi * 0.2f, scratch.light);
            for (int delta : {0, -6, -7})
            {
                b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone + delta], scratch.relative,
                                     scratch.position, true);
                CreateSprite(BITMAP_SHINY + 1, scratch.position, 1.5f, scratch.light, o);
            }
        }
    }
    if (SearchJoint(MODEL_SPEARSKILL, o, 4) || SearchJoint(MODEL_SPEARSKILL, o, 9))
        return;
    for (int i = 0; i < 5; ++i)
        CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 4, o, 20.0f, -1, 0, 0, c->TargetCharacter);
}

void StepSealAndStaffBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const bool hasSeal = g_isCharacterBuff(o, eBuff_PcRoomSeal1) || g_isCharacterBuff(o, eBuff_PcRoomSeal2) ||
                         g_isCharacterBuff(o, eBuff_PcRoomSeal3) || g_isCharacterBuff(o, eBuff_Seal1) ||
                         g_isCharacterBuff(o, eBuff_Seal2) || g_isCharacterBuff(o, eBuff_Seal3) ||
                         g_isCharacterBuff(o, eBuff_Seal4);
    if (hasSeal)
    {
        if (!SearchJoint(MODEL_SPEARSKILL, o, 10) && !SearchJoint(MODEL_SPEARSKILL, o, 11))
        {
            for (int i = 0; i < 3; ++i)
                CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 10, o, 12.0f, -1, 0, 0, c->Key);
        }
    }
    else
    {
        DeleteJoint(MODEL_SPEARSKILL, o, 10);
        DeleteJoint(MODEL_SPEARSKILL, o, 11);
    }

    if (g_isCharacterBuff(o, eBuff_Thorns))
    {
        if (!SearchJoint(BITMAP_FLARE, o, 43))
        {
            vec3_t light{0.9f, 0.6f, 0.1f};
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 43, o, 50.f, 0, 0, 0, 0, light);
        }
    }
    else
    {
        DeleteJoint(BITMAP_FLARE, o, 43);
    }

    if (!g_isCharacterBuff(o, eBuff_Berserker))
    {
        for (int i = 0; i < 4; ++i)
        {
            DeleteEffect(BITMAP_ORORA, o, i);
            if (i == 2 || i == 3)
                DeleteEffect(BITMAP_SPARK + 2, o, i);
        }
        DeleteEffect(BITMAP_LIGHT_MARKS, o);
        return;
    }

    if (!SearchEffect(BITMAP_ORORA, o, 0))
    {
        vec3_t redLight{0.9f, 0.0f, 0.1f};
        vec3_t whiteLight{1.0f, 1.0f, 1.0f};
        for (int i = 0; i < 4; ++i)
        {
            CreateEffect(BITMAP_ORORA, o->Position, o->Angle, redLight, i, o);
            if (i == 2 || i == 3)
                CreateEffect(BITMAP_SPARK + 2, o->Position, o->Angle, whiteLight, i, o);
        }
        CreateEffect(BITMAP_LIGHT_MARKS, o->Position, o->Angle, redLight, 0, o);
    }
}

void StepSummonerControlDebuffs(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    if (g_isCharacterBuff(o, eDeBuff_Blind))
    {
        if (!SearchEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 3))
        {
            vec3_t light{1.0f, 1.0f, 1.0f};
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, light, 3, o);
        }
    }
    else
    {
        DeleteEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 3);
    }

    if (g_isCharacterBuff(o, eDeBuff_Sleep))
    {
        if (!SearchEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 4))
        {
            vec3_t light{0.8f, 0.3f, 0.9f};
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, light, 4, o);
        }
    }
    else
    {
        DeleteEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 4);
    }

    if (g_isCharacterBuff(o, eDeBuff_AttackDown))
    {
        if (!SearchEffect(BITMAP_SHINY + 6, o, 1))
        {
            vec3_t light{1.4f, 0.2f, 0.2f};
            CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, light, 1, o, -1, 0, 0, 0, 0.5f);
            CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, light, 1, o, -1, 0, 0, 0, 1.f);
        }
    }
    else
    {
        DeleteEffect(BITMAP_SHINY + 6, o, 1);
        DeleteEffect(BITMAP_PIN_LIGHT, o, 1);
    }

    if (g_isCharacterBuff(o, eDeBuff_DefenseDown))
    {
        if (!SearchEffect(BITMAP_SHINY + 6, o, 2))
        {
            vec3_t light{0.25f, 1.0f, 0.7f};
            CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, light, 2, o, -1, 0, 0, 0, 0.5f);
            CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, light, 2, o, -1, 0, 0, 0, 1.f);
        }
    }
    else
    {
        DeleteEffect(BITMAP_SHINY + 6, o, 2);
        DeleteEffect(BITMAP_PIN_LIGHT, o, 2);
    }
}

void StepSummonedDamageAndMagicBuff(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    if (g_isCharacterBuff(o, eDeBuff_SahamuttDOT))
        g_SummonSystem.CreateDamageOfTimeEffect(AT_SKILL_SUMMON_EXPLOSION, o);
    else
        g_SummonSystem.RemoveDamageOfTimeEffect(AT_SKILL_SUMMON_EXPLOSION, o);

    if (g_isCharacterBuff(o, eDeBuff_NeilDOT))
        g_SummonSystem.CreateDamageOfTimeEffect(AT_SKILL_SUMMON_REQUIEM, o);
    else
        g_SummonSystem.RemoveDamageOfTimeEffect(AT_SKILL_SUMMON_REQUIEM, o);

    if (!g_isCharacterBuff(o, eBuff_SwellOfMagicPower))
    {
        DeleteEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o, 0);
        return;
    }
    if (!g_isCharacterBuff(o, eBuff_Cloaking) && !SearchEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o, 0))
    {
        vec3_t light{0.7f, 0.2f, 0.9f};
        CreateEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o->Position, o->Angle, light, 0, o);
    }
}

void StepExtendedStateSparkle(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (!c->ExtendState)
        return;

    const bool idlePose = (o->CurrentAction < PLAYER_WALK_MALE || o->CurrentAction == PLAYER_DARKLORD_STAND ||
                           o->CurrentAction == PLAYER_STOP_RIDE_HORSE ||
                           o->CurrentAction == PLAYER_STOP_TWO_HAND_SWORD_TWO);
    if (idlePose && c->ExtendStateTime >= 100.f)
    {
        Vector(0.2f, 0.7f, 0.9f, scratch.light);
        CreateEffect(BITMAP_LIGHT, o->Position, o->Angle, scratch.light, 3, o);
        c->ExtendStateTime = 0;
    }
    c->ExtendStateTime += FPS_ANIMATION_FACTOR;
}

void StepFullSetBoneGlows(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;

    for (int i = 0; i < 2; ++i)
    {
        if (c->Weapon[i].Type == -1 || c->Weapon[i].LinkBone < 7 || c->Weapon[i].LinkBone >= b->NumBones)
            continue;
        for (int delta : {0, -6, -7})
        {
            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone + delta], scratch.relative, scratch.position,
                                 true);
            CreateSprite(BITMAP_LIGHT, scratch.position, 1.3f, scratch.light, o);
        }
    }
}

void StepFullSetBootAura(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int boots = c->BodyPart[BODYPART_BOOTS].Type;
    const bool auraBoots = (boots >= MODEL_DRAGON_KNIGHT_BOOTS && boots <= MODEL_SUNLIGHT_BOOTS) ||
                           boots == MODEL_AURA_BOOTS;
    if (EquipmentLevelSet <= 9 || !auraBoots || EquipmentLevelSet > 15)
        return;

    vec3_t bootColor{0.f, 0.f, 0.f};
    switch (boots)
    {
        case MODEL_DRAGON_KNIGHT_BOOTS: Vector(0.65f, 0.3f, 0.1f, bootColor); break;
        case MODEL_VENOM_MIST_BOOTS: Vector(0.1f, 0.1f, 0.9f, bootColor); break;
        case MODEL_SYLPHID_RAY_BOOTS: Vector(0.0f, 0.32f, 0.24f, bootColor); break;
        case MODEL_VOLCANO_BOOTS: Vector(0.5f, 0.24f, 0.8f, bootColor); break;
        case MODEL_SUNLIGHT_BOOTS: Vector(0.6f, 0.4f, 0.0f, bootColor); break;
        case MODEL_AURA_BOOTS: Vector(0.6f, 0.3f, 0.4f, bootColor); break;
    }

    const int cadence = EquipmentLevelSet < 13 ? 14 - EquipmentLevelSet : 1;
    if (!rand_fps_check(cadence))
        return;

    const float offset = EquipmentLevelSet < 13 ? 18.f : 20.f;
    for (float y : {-offset, 0.f, offset})
    {
        Vector(0.f, y, y == 0.f ? 70.f : 50.f, scratch.relative);
        scratch.model->TransformPosition(o->BoneTransform[0], scratch.relative, scratch.position, true);
        CreateParticle(BITMAP_WATERFALL_2, scratch.position, o->Angle, bootColor, 3);
    }
}

void StepFullSetFlares(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    if (!rand_fps_check(20))
        return;

    vec3_t white{1.f, 1.f, 1.f};
    if (EquipmentLevelSet == 10)
    {
        CreateParticle(BITMAP_FLARE, o->Position, o->Angle, white, 0, 0.19f, o);
        return;
    }
    if (EquipmentLevelSet == 11)
    {
        if (rand_fps_check(8))
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o);
        else
            CreateParticle(BITMAP_FLARE, o->Position, o->Angle, white, 0, 0.19f, o);
        return;
    }
    if (EquipmentLevelSet == 12)
    {
        if (rand_fps_check(6))
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 0);
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 1);
        }
        else if (rand_fps_check(3))
        {
            CreateParticle(BITMAP_FLARE, o->Position, o->Angle, white, 0, 0.19f, o);
        }
        return;
    }
    if (EquipmentLevelSet >= 13 && EquipmentLevelSet <= 15)
    {
        if (rand_fps_check(6))
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 0);
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 1);
        }
        if (rand_fps_check(4))
        {
            CreateParticle(BITMAP_FLARE, o->Position, o->Angle, white, 0, 0.19f, o);
            CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 7, o, 20, 40, 1);
        }
    }
}

void StepFullSetEyeGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    if (EquipmentLevelSet != 15 || !g_pOption || g_pOption->GetRenderLevel() < 4 || !rand_fps_check(1))
        return;

    const float rad = sinf(static_cast<float>(WorldTime) * 0.002f);
    vec3_t jointColor{0.09f, 0.09f, 0.8f};
    vec3_t shinyColor{0.2f, 0.4f, 0.8f};
    vec3_t pinColor{0.1f, 0.15f, 1.0f};

    Vector(13.0f, 10.0f, 3.0f, scratch.relative);
    scratch.model->TransformPosition(o->BoneTransform[20], scratch.relative, scratch.position, true);
    VectorCopy(scratch.position, o->EyeLeft);
    CreateJoint(BITMAP_JOINT_ENERGY, scratch.position, o->Position, o->Angle, 55, o, 6.0f, -1, 0, 0, -1, jointColor);
    CreateSprite(BITMAP_SHINY + 6, scratch.position, 0.5f * rad, shinyColor, o);
    CreateSprite(BITMAP_PIN_LIGHT, scratch.position, 1.3f * rad + 0.5f, pinColor, o, 100.0f);

    Vector(13.0f, 10.0f, -3.0f, scratch.relative);
    scratch.model->TransformPosition(o->BoneTransform[20], scratch.relative, scratch.position, true);
    VectorCopy(scratch.position, o->EyeRight);
    CreateJoint(BITMAP_JOINT_ENERGY, scratch.position, o->Position, o->Angle, 56, o, 6.0f, -1, 0, 0, -1, jointColor);
    CreateSprite(BITMAP_SHINY + 6, scratch.position, 0.5f * rad, shinyColor, o);
    CreateSprite(BITMAP_PIN_LIGHT, scratch.position, 1.3f * rad + 0.5f, pinColor, o, 80.0f);
}

void StepPlayerModelAuras(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    Vector(0.f, 0.f, 0.f, scratch.relative);

    const bool isFlash = (o->CurrentAction == PLAYER_SKILL_FLASH ||
                          o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
                          o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH);
    const bool isOrb = (o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB ||
                        o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_UNI ||
                        o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_DINO ||
                        o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_FENRIR);
    if (isFlash)
    {
        if (!StepFlashCastAura(scratch))
            return;
    }
    else if (isOrb)
    {
        StepLightningOrbCastAura(scratch);
    }
    else if (o->CurrentAction >= PLAYER_SKILL_SLEEP && o->CurrentAction <= PLAYER_SKILL_SLEEP_FENRIR)
    {
        StepSummonerCastAura(scratch);
    }
    else if (o->CurrentAction == PLAYER_SKILL_CHAIN_LIGHTNING)
    {
        StepChainLightningCastAura(scratch);
    }

    StepCombatPowerBuffs(scratch);
    StepSealAndStaffBuffs(scratch);
    StepSummonerControlDebuffs(scratch);
    StepSummonedDamageAndMagicBuff(scratch);
    if (gMapManager.InChaosCastle())
        return;

    StepExtendedStateSparkle(scratch);
    if (!scratch.fullset || !g_pOption || g_pOption->GetRenderLevel() < 2)
        return;

    PartObjectColor(c->BodyPart[5].Type, o->Alpha, 0.5f, scratch.light);
    StepFullSetBoneGlows(scratch);
    StepFullSetBootAura(scratch);
    if (EquipmentLevelSet > 9)
    {
        StepFullSetFlares(scratch);
        StepFullSetEyeGlow(scratch);
    }
}

void StepDevilSquareNpcGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    const float lumi = sinf(static_cast<float>(WorldTime) * 0.002f) * 0.35f + 0.65f;
    Vector(lumi, lumi, lumi, scratch.light);
    Vector(3.5f, -12.f, 10.f, scratch.relative);
    scratch.model->TransformPosition(o->BoneTransform[20], scratch.relative, scratch.position, 1);
    CreateSprite(BITMAP_LIGHTNING + 1, scratch.position, 0.3f, scratch.light, o, static_cast<float>(WorldTime / 50.0));
    CreateSprite(BITMAP_LIGHTNING + 1, scratch.position, 0.3f, scratch.light, o,
                 static_cast<float>(-WorldTime / 50.0));

    if (rand_fps_check(30))
    {
        scratch.relative[0] = scratch.position[0] + static_cast<float>(rand() % 100 - 50);
        scratch.relative[1] = scratch.position[1] + static_cast<float>(rand() % 100 - 50);
        scratch.relative[2] = scratch.position[2] + static_cast<float>(rand() % 100 - 50);
        CreateJoint(BITMAP_JOINT_ENERGY, scratch.relative, scratch.position, o->Angle, 6, nullptr, 20.f);
    }
}

void StepCastleGateNpcGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    const float lumi = (sinf(static_cast<float>(WorldTime) * 0.002f) + 2.0f) * 0.5f;
    const float scale = lumi * 0.5f;
    Vector(lumi, lumi * 0.5f, lumi * 0.3f, scratch.light);

    vec3_t pos, rel;
    Vector(4.0f, 3.0f, -4.0f, rel);
    scratch.model->TransformPosition(o->BoneTransform[2], rel, pos, true);
    CreateSprite(BITMAP_LIGHT, pos, scale, scratch.light, o);
    CreateSprite(BITMAP_KANTURU_2ND_EFFECT1, pos, scale, scratch.light, o);

    Vector(5.0f, 3.0f, 2.0f, rel);
    scratch.model->TransformPosition(o->BoneTransform[4], rel, pos, true);
    CreateSprite(BITMAP_LIGHT, pos, scale, scratch.light, o);
    CreateSprite(BITMAP_KANTURU_2ND_EFFECT1, pos, scale, scratch.light, o);

    if (rand_fps_check(4))
    {
        Vector(-20.0f, 10.0f, 0.0f, rel);
        scratch.model->TransformPosition(o->BoneTransform[3], rel, pos, true);
        vec3_t angle;
        VectorCopy(o->Angle, angle);
        angle[0] += 120.0f;
        angle[2] -= 60.0f;
        Vector(1.0f, 1.0f, 1.0f, scratch.light);
        CreateParticle(BITMAP_FLAME, pos, angle, scratch.light, 10, o->Scale * 0.5f);
    }
}

void StepShadowModelGlow(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    Vector(0.f, 0.f, 0.f, scratch.relative);
    if (c->Level == 0)
    {
        Vector(1.f, 1.f, 1.f, scratch.light);
    }
    else
    {
        Vector(0.2f, 0.7f, 0.1f, scratch.light);
    }

    for (int i = 0; i < b->NumBones; ++i)
    {
        if (b->Bones[i].Dummy || (i >= 15 && i <= 20) || (i >= 27 && i <= 32))
            continue;
        b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.position, true);
        if (c->Level == 0)
            CreateSprite(BITMAP_SHINY + 1, scratch.position, 2.5f, scratch.light, o, 0.f, 1);
        else
            CreateSprite(BITMAP_MAGIC + 1, scratch.position, 0.8f, scratch.light, o, 0.f);
        if (rand_fps_check(4) && o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
            CreateParticle(BITMAP_ENERGY, scratch.position, o->Angle, scratch.light);
    }
}

void StepSeedNpcFlare(AvatarRenderScratch& scratch, bool investigator)
{
    const float lumi = (sinf(static_cast<float>(WorldTime) * 0.001f) + 1.0f) * 0.3f + 0.4f;
    Vector(lumi * 0.5f, lumi * 0.5f, lumi * 0.5f, scratch.light);
    if (!investigator)
    {
        scratch.model->TransformByObjectBone(scratch.position, scratch.object, 39);
        CreateSprite(BITMAP_FLARE, scratch.position, 2.0f, scratch.light, scratch.object);
        return;
    }
    for (int bone = 69; bone <= 70; ++bone)
    {
        scratch.model->TransformByObjectBone(scratch.position, scratch.object, bone);
        CreateSprite(BITMAP_FLARE_BLUE, scratch.position, 1.0f, scratch.light, scratch.object);
    }
}

void TryStepMapMonsterAura(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    if (RenderHellasMonsterVisual(c, o, b) || battleCastle::RenderBattleCastleMonsterVisual(c, o, b))
        return;
    if (M31HuntingGround::RenderHuntingGroundMonsterVisual(c, o, b) ||
        M34CryingWolf2nd::RenderCryingWolf2ndMonsterVisual(c, o, b))
        return;
    if (M34CryWolf1st::RenderCryWolf1stMonsterVisual(c, o, b) || M33Aida::RenderAidaMonsterVisual(c, o, b))
        return;
    if (M37Kanturu1st::RenderKanturu1stMonsterVisual(c, o, b) ||
        M38Kanturu2nd::Render_Kanturu2nd_MonsterVisual(c, o, b) ||
        M39Kanturu3rd::RenderKanturu3rdMonsterVisual(c, o, b))
        return;
    if (SEASON3A::CGM3rdChangeUp::Instance().RenderBalgasBarrackMonsterVisual(c, o, b))
        return;
    if ((g_CursedTemple && g_CursedTemple->RenderMonsterVisual(c, o, b)) ||
        SEASON3B::GMNewTown::RenderMonsterVisual(c, o, b) ||
        SEASON3C::GMSwampOfQuiet::RenderMonsterVisual(c, o, b))
        return;
    TheMapProcess().RenderMonsterVisual(c, o, b);
}

void StepMonsterBoneLights(OBJECT* o)
{
    if (o->Type == MODEL_HYDRA)
    {
        RenderLight(o, BITMAP_LIGHTNING + 1, 1.f, 63, 0.f, 0.f, 20.f);
        RenderLight(o, BITMAP_SHINY + 2, 4.f, 63, 0.f, 0.f, 20.f);
        return;
    }
    if (o->Type == MODEL_VEPAR)
    {
        for (int bone : {30, 39})
        {
            RenderLight(o, BITMAP_LIGHTNING + 1, 0.5f, bone, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SPARK, 4.f, bone, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SHINY + 2, 2.f, bone, 0.f, 0.f, -5.f);
        }
        return;
    }
    RenderEye(o, 42, 43);
    for (int bone : {26, 31, 36, 41})
    {
        RenderLight(o, BITMAP_SPARK, 2.f, bone, 0.f, 0.f, 0.f);
        RenderLight(o, BITMAP_SHINY + 2, 1.f, bone, 0.f, 0.f, 0.f);
    }
}
}

void StepCharacterModelBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    switch (o->Type)
    {
        case MODEL_PLAYER:
            StepPlayerModelAuras(scratch);
            break;
        case MODEL_BULL_FIGHTER:
        case MODEL_DEATH_COW:
            if ((o->Type == MODEL_BULL_FIGHTER && c->Level == 1) || o->Type == MODEL_DEATH_COW)
                RenderEye(o, 22, 23);
            break;
        case MODEL_CRUST:
            RenderEye(o, 26, 27, 2.0f);
            break;
        case MODEL_HYDRA:
        case MODEL_VEPAR:
        case MODEL_LIZARD:
            StepMonsterBoneLights(o);
            break;
        case MODEL_BAHAMUT:
            RenderLight(o, BITMAP_SPARK, 4.f, 9, 0.f, 0.f, 5.f);
            RenderLight(o, BITMAP_SHINY + 2, 3.f, 9, 0.f, 0.f, 5.f);
            break;
        case MODEL_MIX_NPC:
            RenderLight(o, BITMAP_LIGHT, 1.5f, 32, 0.f, 0.f, 0.f);
            break;
        case MODEL_NPC_SEVINA:
            RenderLight(o, BITMAP_LIGHT, 2.5f, 6, 0.f, 0.f, 0.f);
            break;
        case MODEL_NPC_DEVILSQUARE:
            StepDevilSquareNpcGlow(scratch);
            break;
        case MODEL_NPC_CASTEL_GATE:
            StepCastleGateNpcGlow(scratch);
            break;
        case MODEL_SHADOW:
            StepShadowModelGlow(scratch);
            break;
        case MODEL_SEED_MASTER:
            StepSeedNpcFlare(scratch, false);
            break;
        case MODEL_SEED_INVESTIGATOR:
            StepSeedNpcFlare(scratch, true);
            break;
        default:
            TryStepMapMonsterAura(scratch);
            break;
    }
}
}
