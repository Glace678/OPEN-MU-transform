// Purpose: Fixed-step 25 Hz character visual simulation, cloth/parts stepping, and emitter generation-scoped replay.
// Entry points: Engine::Characters::RunCharacterVisualStep (invoked from MoveCharactersClient after pose batching).
// Collaborators: EffectStep, weapon and buff auras, linked equipment, grade lights.
// Invariant: Character effects, cloth, and visual RNG advance on the 25 Hz update, never on redraw.
#include "stdafx.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Audio/DSPlaySound.h"
#include "Character/CSParts.h"
#include "Character/CharacterManager.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/Object/CharacterRenderPipeline.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Physics/PhysicsManager.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/Event.h"
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/BoneManager.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "World/MapInfra/w_MapHeaders.h"

namespace Engine::Characters
{
namespace
{
constexpr int kInvisibleHeroControlFlag = 0x04;
constexpr int kAlquamosStarBones[10] = {10, 18, 37, 38, 51, 52, 58, 59, 66, 24};

enum class SiegeCharacterTeam
{
    Unassigned,
    AttackOne,
    AttackTwo,
    AttackThree,
    Defense
};

SiegeCharacterTeam ResolveSiegeTeam(int mark) noexcept
{
    switch (mark)
    {
        case PARTS_ATTACK_KING_TEAM_MARK:
        case PARTS_ATTACK_TEAM_MARK:
            return SiegeCharacterTeam::AttackOne;
        case PARTS_ATTACK_KING_TEAM_MARK2:
        case PARTS_ATTACK_TEAM_MARK2:
            return SiegeCharacterTeam::AttackTwo;
        case PARTS_ATTACK_KING_TEAM_MARK3:
        case PARTS_ATTACK_TEAM_MARK3:
            return SiegeCharacterTeam::AttackThree;
        case PARTS_DEFENSE_KING_TEAM_MARK:
        case PARTS_DEFENSE_TEAM_MARK:
            return SiegeCharacterTeam::Defense;
    }
    return SiegeCharacterTeam::Unassigned;
}

bool StepSiegeCloakAndInvisibleHeroSlot(CHARACTER* character, int slot)
{
    if (Hero && character != Hero && battleCastle::IsBattleCastleStart() &&
        g_isCharacterBuff(&character->Object, eBuff_Cloaking))
    {
        const auto heroTeam = ResolveSiegeTeam(Hero->EtcPart);
        if (heroTeam != SiegeCharacterTeam::Unassigned && heroTeam != ResolveSiegeTeam(character->EtcPart))
        {
            if (Hero->TargetCharacter == slot)
                Hero->TargetCharacter = -1;
            return true;
        }
    }

    if (character == Hero && (Hero->CtlCode & kInvisibleHeroControlFlag) && SceneFlag == MAIN_SCENE)
    {
        auto& object = character->Object;
        object.OBB.StartPos[0] = 1000.f;
        object.OBB.XAxis[0] = object.OBB.YAxis[1] = object.OBB.ZAxis[2] = 1.f;
        return true;
    }
    return false;
}

struct ChristmasDisguiseBinding
{
    std::uint64_t disguiseGeneration{0};
    std::uint64_t ownerGeneration{0};
    int           ownerSlot{-1};
};

std::array<ChristmasDisguiseBinding, MAX_CHARACTERS_CLIENT> s_christmasDisguiseBindings{};

int ResolveOwnerSlot(const OBJECT* owner) noexcept
{
    if (!CharactersClient || owner == nullptr)
        return -1;

    const auto baseAddr = reinterpret_cast<std::uintptr_t>(&CharactersClient[0].Object);
    const auto lastAddr = reinterpret_cast<std::uintptr_t>(&CharactersClient[MAX_CHARACTERS_CLIENT - 1].Object);
    const auto objAddr  = reinterpret_cast<std::uintptr_t>(owner);
    if (objAddr < baseAddr || objAddr > lastAddr)
        return -1;

    const std::size_t delta = static_cast<std::size_t>(objAddr - baseAddr);
    if ((delta % sizeof(CHARACTER)) != 0)
        return -1;

    const int ownerSlot = static_cast<int>(delta / sizeof(CHARACTER));
    return (&CharactersClient[ownerSlot].Object == owner) ? ownerSlot : -1;
}

void ClearChristmasDisguiseBinding(int slot) noexcept
{
    if (slot >= 0 && slot < MAX_CHARACTERS_CLIENT)
        s_christmasDisguiseBindings[slot] = {};
}

const OBJECT* ValidateChristmasDisguiseOwner(const CHARACTER* c, const OBJECT* o, int slot) noexcept
{
    const int ownerSlot = ResolveOwnerSlot(o->Owner);
    if (ownerSlot < 0)
        return nullptr;

    const CHARACTER* ownerChar = &CharactersClient[ownerSlot];
    if (!ownerChar->Object.Live || ownerChar->m_iTempKey != c->Key || ownerChar->RosterGeneration == 0)
        return nullptr;

    if (slot >= 0 && slot < MAX_CHARACTERS_CLIENT)
    {
        auto& binding = s_christmasDisguiseBindings[slot];
        if (binding.disguiseGeneration == 0 || binding.disguiseGeneration != c->RosterGeneration)
        {
            binding = {c->RosterGeneration, ownerChar->RosterGeneration, ownerSlot};
        }
        else if (binding.ownerSlot != ownerSlot || binding.ownerGeneration != ownerChar->RosterGeneration)
        {
            return nullptr;
        }
    }
    return &ownerChar->Object;
}

bool StepChristmasCostumeOwnerAndExpiry(CHARACTER* c, OBJECT* o, int slot)
{
    const bool companionDisguise = o->Type == MODEL_PLAYER &&
                                   (o->SubType == MODEL_XMAS_EVENT_CHA_SSANTA ||
                                    o->SubType == MODEL_XMAS_EVENT_CHA_SNOWMAN ||
                                    o->SubType == MODEL_XMAS_EVENT_CHA_DEER);
    if (companionDisguise)
    {
        const OBJECT* owner = ValidateChristmasDisguiseOwner(c, o, slot);
        if (owner == nullptr)
        {
            ClearChristmasDisguiseBinding(slot);
            DeleteCharacter(c, o);
            return false;
        }
        VectorCopy(owner->Position, o->Position);
        VectorCopy(owner->Angle, o->Angle);
        o->PriorAction = owner->PriorAction;
        o->PriorAnimationFrame = owner->PriorAnimationFrame;
        o->CurrentAction = owner->CurrentAction;
        o->AnimationFrame = owner->AnimationFrame;
        if (GetMillisecondsTimestamp() - o->m_dwTime >= XMAS_EVENT_TIME.count())
        {
            ClearChristmasDisguiseBinding(slot);
            DeleteCharacter(c, o);
            return false;
        }
        return true;
    }

    const bool resetStopDisguise = o->Type == MODEL_PLAYER &&
                                   (o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL || o->SubType == MODEL_PANDA ||
                                    o->SubType == MODEL_SKELETON_CHANGED);
    if (resetStopDisguise && o->m_iAnimation >= 1)
    {
        o->m_iAnimation = 0;
        SetPlayerStop(c);
    }
    return true;
}

void StepBloodCastleCorpseClamp(CHARACTER* c, OBJECT* o)
{
    if (!gMapManager.InBloodCastle() || !o->m_bActionStart || c->Dead <= 0)
        return;

    const float height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (height < o->Position[2])
        o->Position[2] = height;
}

void StepDoppelgangerFadeAndAscension(CHARACTER* c, OBJECT* o)
{
    if (c->MonsterIndex < MONSTER_TERRIBLE_BUTCHER || c->MonsterIndex > MONSTER_DOPPELGANGER_SUM)
        return;

    if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
    {
        o->Alpha = 0.7f;
    }
    else if (o->CurrentAction != PLAYER_DIE1)
    {
        o->Alpha = 1.0f;
    }
    else
    {
        o->Alpha -= 0.07f * FPS_ANIMATION_FACTOR;
        const float clampedAlpha = o->Alpha < 0.f ? 0.f : o->Alpha;
        vec3_t fadeLight{clampedAlpha, 0.3f * clampedAlpha, 0.1f * clampedAlpha};
        const int numBones = Models[o->Type].NumBones;
        if (numBones > 0 && rand_fps_check(1))
        {
            vec3_t bonePos;
            Models[o->Type].TransformByObjectBone(bonePos, o, rand() % numBones);
            CreateParticle(BITMAP_TWINTAIL_WATER, bonePos, o->Angle, fadeLight, 2, 0.5f);
        }
    }

    if (g_isCharacterBuff(o, eBuff_Doppelganger_Ascension))
        o->Position[2] += 2.0f * FPS_ANIMATION_FACTOR;
}

void StepMagicSkeletonCloth(CHARACTER* c, OBJECT* o)
{
    if (c->MonsterIndex < MONSTER_MAGIC_SKELETON_1 && c->MonsterIndex != MONSTER_MAGIC_SKELETON_3)
        return;
    const bool isMagicSkeleton = (c->MonsterIndex >= MONSTER_MAGIC_SKELETON_1 &&
                                  c->MonsterIndex <= MONSTER_MAGIC_SKELETON_7 &&
                                  (c->MonsterIndex == MONSTER_MAGIC_SKELETON_1 ||
                                   c->MonsterIndex == MONSTER_MAGIC_SKELETON_2 ||
                                   c->MonsterIndex == MONSTER_MAGIC_SKELETON_3 ||
                                   c->MonsterIndex == MONSTER_MAGIC_SKELETON_4 ||
                                   c->MonsterIndex == MONSTER_MAGIC_SKELETON_5 ||
                                   c->MonsterIndex == MONSTER_MAGIC_SKELETON_6 ||
                                   c->MonsterIndex == MONSTER_MAGIC_SKELETON_7));
    if (!isMagicSkeleton)
        return;

    if (!o->m_pCloth)
    {
        auto* cloth = new CPhysicsClothMesh[1];
        cloth[0].Create(o, 2, 18, PCT_HEAVY);
        cloth[0].AddCollisionSphere(0.0f, 0.0f, 0.0f, 50.0f, 18);
        cloth[0].AddCollisionSphere(0.0f, -20.0f, 0.0f, 30.0f, 18);
        o->m_pCloth = static_cast<void*>(cloth);
        o->m_byNumCloth = 1;
    }
    auto* cloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
    if (cloth && !cloth[0].Move2(0.005f, 5))
        DeleteCloth(c, o);
}

void StepGoldenDragonAura(OBJECT* object, BMD* model)
{
    constexpr int kGlowBones[] = {0, 4, 57, 60, 87};
    constexpr int kFireBones[] = {57, 60, 66, 78, 91};
    const float effectScale = object->Scale * 1.6f;
    vec3_t zero{0.f, 0.f, 0.f};
    vec3_t light{1.0f, 0.6f, 0.1f};
    vec3_t position;

    for (int bone : kGlowBones)
    {
        model->TransformPosition(object->BoneTransform[bone], zero, position, true);
        CreateSprite(BITMAP_LIGHTMARKS, position, 2.5f, light, object);
    }

    Vector(1.0f, 0.8f, 0.1f, light);
    if (!rand_fps_check(1))
        return;
    for (int bone : kFireBones)
    {
        model->TransformPosition(object->BoneTransform[bone], zero, position, true);
        CreateEffect(MODEL_EFFECT_FIRE_HIK3_MONO, position, object->Angle, light, 1, nullptr, -1, 0, 0, 0, effectScale);
    }
}

void StepAlquamosAndQueenRainerEyes(CHARACTER* c, OBJECT* o, BMD* b, CharacterEffectScratch scratch)
{
    if (c->MonsterIndex == MONSTER_QUEEN_RAINER)
    {
        b->TransformPosition(o->BoneTransform[20], scratch.relative, scratch.worldPosition, true);
        CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);
        return;
    }
    const float lumi = static_cast<float>(rand() % 30 + 70) * 0.01f;
    Vector(lumi * 0.8f, lumi * 0.9f, lumi, scratch.light);
    for (int i = 0; i < 9; ++i)
    {
        b->TransformPosition(o->BoneTransform[kAlquamosStarBones[i]], scratch.relative, scratch.worldPosition, true);
        CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.6f, scratch.light, o);
    }
    Vector(lumi * 0.6f, lumi * 0.7f, lumi * 0.8f, scratch.light);
    if (!rand_fps_check(1) || b->NumBones <= 0)
        return;
    for (int i = 0; i < 3; ++i)
    {
        Vector(static_cast<float>(rand() % 20 - 10), static_cast<float>(rand() % 20 - 10),
               static_cast<float>(rand() % 20 - 10), scratch.relative);
        b->TransformPosition(o->BoneTransform[rand() % b->NumBones], scratch.relative, scratch.worldPosition, true);
        CreateParticle(BITMAP_SPARK + 1, scratch.worldPosition, o->Angle, scratch.light, 3);
    }
}

void StepCrustAndDarkPhoenixMonsterCloth(CHARACTER* c, OBJECT* o)
{
    if (c->MonsterIndex == MONSTER_DARK_PHOENIX)
    {
        std::memcpy(g_fBoneSave[2], o->BoneTransform[24], 3 * 4 * sizeof(float));
        std::memcpy(g_fBoneSave[0], o->BoneTransform[23], 3 * 4 * sizeof(float));
        std::memcpy(g_fBoneSave[1], o->BoneTransform[14], 3 * 4 * sizeof(float));
        if (!o->m_pCloth)
        {
            auto* cloth = new CPhysicsCloth[1];
            const short savedType = o->Type;
            o->Type++;
            cloth[0].Create(o, 10, 0.0f, -10.0f, 0.0f, 5, 12, 15.0f, 240.0f, BITMAP_PHO_R_HAIR, BITMAP_PHO_R_HAIR,
                            PCT_RUBBER | PCT_MASK_ALPHA);
            cloth[0].AddCollisionSphere(0.0f, 0.0f, 40.0f, 30.0f, 10);
            o->Type = savedType;
            o->m_pCloth = static_cast<void*>(cloth);
            o->m_byNumCloth = 1;
        }
        auto* cloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
        if (cloth && !cloth[0].Move2(0.005f, 5))
            DeleteCloth(c, o);
        return;
    }

    if (!o->m_pCloth)
    {
        const int tex = (c->MonsterIndex == MONSTER_MEGA_CRUST) ? BITMAP_ROBE + 3 : BITMAP_ROBE + 5;
        auto* cloth = new CPhysicsCloth[1];
        cloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 5, 15, 30.0f, 300.0f, tex, tex, PCT_RUBBER | PCT_MASK_ALPHA);
        o->m_pCloth = static_cast<void*>(cloth);
        o->m_byNumCloth = 1;
    }
    auto* cloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
    if (cloth && !cloth[0].Move2(0.005f, 5))
        DeleteCloth(c, o);
}

void StepDrakanEmbers(CHARACTER* c, OBJECT* o, BMD* b, CharacterEffectScratch scratch)
{
    if (c->MonsterIndex == MONSTER_GREAT_DRAKAN)
    {
        Vector(1.f, 1.f, 1.f, scratch.light);
        if (rand_fps_check(1))
        {
            Vector(0.f, 0.f, 0.f, scratch.relative);
            b->TransformPosition(o->BoneTransform[18], scratch.relative, scratch.worldPosition, true);
            CreateParticle(BITMAP_FIRE, scratch.worldPosition, o->Angle, scratch.light, 0, 0.3f);
        }
        return;
    }
    vec3_t pos1{0.f, 0.f, 0.f};
    vec3_t pos2{0.f, 0.f, 0.f};
    Vector(0.1f, 0.1f, 1.f, scratch.light);
    for (int i = 13; i < 27; ++i)
    {
        b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.worldPosition, true);
        CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);
        VectorCopy(scratch.worldPosition, pos2);
        if (((i >= 14 && i <= 16) || i == 23) && rand_fps_check(1))
            CreateJoint(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, nullptr, 20.f);
        VectorCopy(scratch.worldPosition, pos1);
    }
    for (int i = 52; i < 59; ++i)
    {
        b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.worldPosition, true);
        CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);
    }
}

void StepMonsterAttachmentVisuals(CHARACTER* c, OBJECT* o)
{
    if (c->MonsterIndex == MONSTER_RED_DRAGON)
    {
        PART_t* w = &c->Wing;
        w->Type = MODEL_BOSS_HEAD;
        w->LinkBone = 9;
        w->CurrentAction = 1;
        w->PriorAction = 1;
        w->PlaySpeed = 0.2f;
        StepLinkObjectVisuals(0.f, 0.f, -40.f, c, w, w->Type, 0, 0, false, true);

        w->Type = MODEL_PRINCESS;
        w->LinkBone = 61;
        StepLinkObjectVisuals(0.f, -40.f, 45.f, c, w, w->Type, 0, 0, false, true);
        return;
    }
    if (c->MonsterIndex >= MONSTER_STATUE_OF_SAINT_1 && c->MonsterIndex <= MONSTER_STATUE_OF_SAINT_3)
    {
        PART_t* w = &c->Wing;
        w->LinkBone = 1;
        w->CurrentAction = 1;
        w->PriorAction = 1;
        w->PlaySpeed = 0.2f;
        if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_1)
            w->Type = MODEL_DIVINE_STAFF_OF_ARCHANGEL;
        else if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_2)
            w->Type = MODEL_DIVINE_SWORD_OF_ARCHANGEL;
        else
            w->Type = MODEL_DIVINE_CB_OF_ARCHANGEL;
        StepLinkObjectVisuals(0.f, 0.f, 0.f, c, w, w->Type, 0, 0, true, true);
    }
}

void ScatterLunarRabbitHarvest(OBJECT* o, vec3_t vPos, vec3_t vLight)
{
    if (o->SubType == 0)
    {
        for (int i = 0; i < 10; ++i)
            CreateEffect(MODEL_MOONHARVEST_GAM, vPos, o->Angle, vLight);
    }
    else if (o->SubType == 1)
    {
        for (int i = 0; i < 5; ++i)
        {
            CreateEffect(MODEL_MOONHARVEST_SONGPUEN1, vPos, o->Angle, vLight);
            CreateEffect(MODEL_MOONHARVEST_SONGPUEN2, vPos, o->Angle, vLight);
        }
    }
    else if (o->SubType == 2)
    {
        for (int i = 0; i < 10; ++i)
            CreateEffect(MODEL_NEWYEARSDAY_EVENT_BEKSULKI, vPos, o->Angle, vLight);
    }
}

void StepLunarRabbitDeathBurst(OBJECT* o)
{
    vec3_t pos, light;
    BoneManager::GetBonePosition(o, L"Rabbit_1", pos);
    Vector(0.7f, 1.0f, 0.6f, light);
    vec3_t moonPos;
    VectorCopy(pos, moonPos);
    moonPos[2] += 28.f;
    CreateEffect(MODEL_MOONHARVEST_MOON, moonPos, o->Angle, light, 0, nullptr, -1, 0, 0, 0, 0.5f);

    Vector(0.4f, 0.4f, 0.8f, light);
    CreateParticle(BITMAP_EXPLOTION_MONO, pos, o->Angle, light, 10, 1.0f);

    Vector(1.0f, 1.0f, 1.0f, light);
    for (int i = 0; i < 200; ++i)
        CreateParticle(BITMAP_SPARK + 1, pos, o->Angle, light, 21);
    for (int i = 0; i < 150; ++i)
        CreateParticle(BITMAP_SPARK + 1, pos, o->Angle, light, 22);

    ScatterLunarRabbitHarvest(o, pos, light);
    o->SubType = -1;
    if (o->AnimationFrame <= 10.f)
    {
        Vector(1.0f, 0.0f, 0.0f, light);
        CreateSprite(BITMAP_LIGHT, pos, 8.0f, light, o);
    }
}

void StepLunarRabbitEffects(OBJECT* o)
{
    if (o->Type != MODEL_LUNAR_RABBIT)
        return;

    if (o->CurrentAction == MONSTER01_WALK)
    {
        o->m_iAnimation++;
        if (rand_fps_check(20))
            PlayBuffer(SOUND_MOONRABBIT_WALK);
    }
    if (o->CurrentAction == MONSTER01_SHOCK && o->AnimationFrame > 2.f && o->AnimationFrame <= 3.f && rand_fps_check(1))
        PlayBuffer(SOUND_MOONRABBIT_DAMAGE);

    if (o->CurrentAction == MONSTER01_DIE)
    {
        if (o->AnimationFrame > 1.f && o->AnimationFrame <= 2.f && rand_fps_check(1))
            PlayBuffer(SOUND_MOONRABBIT_DEAD);
        if (o->AnimationFrame > 9.f && o->SubType != -1)
            StepLunarRabbitDeathBurst(o);
        return;
    }

    vec3_t pos;
    vec3_t light{0.4f, 0.4f, 0.9f};
    BoneManager::GetBonePosition(o, L"Rabbit_1", pos);
    CreateSprite(BITMAP_LIGHT, pos, 3.0f, light, o);
    BoneManager::GetBonePosition(o, L"Rabbit_2", pos);
    CreateSprite(BITMAP_LIGHT, pos, 2.0f, light, o);
    BoneManager::GetBonePosition(o, L"Rabbit_4", pos);
    CreateSprite(BITMAP_LIGHT, pos, 1.0f, light, o);
}

void StepCherryBlossomVisuals(OBJECT* o)
{
    if (o->Type != MODEL_NPC_CHERRYBLOSSOM)
        return;

    BMD* b = &Models[MODEL_NPC_CHERRYBLOSSOM];
    vec3_t zero{0.f, 0.f, 0.f};
    vec3_t worldPos;
    vec3_t pink{1.f, 0.6f, 0.8f};
    vec3_t dim{0.3f, 0.3f, 0.3f};
    vec3_t white{1.f, 1.f, 1.f};
    const float scale = absf(sinf(static_cast<float>(WorldTime) * 0.002f)) * 0.2f;

    VectorCopy(o->Position, b->BodyOrigin);
    b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
    b->TransformPosition(BoneTransform[43], zero, worldPos, false);
    worldPos[2] += 20.f;

    if (rand_fps_check(2))
        CreateParticle(BITMAP_CHERRYBLOSSOM_EVENT_PETAL, worldPos, o->Angle, rand_fps_check(3) ? pink : dim, 1, 0.3f);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_SPARK + 1, worldPos, o->Angle, rand_fps_check(3) ? white : dim, 25, scale + 0.2f);
        CreateParticle(BITMAP_SPARK + 1, worldPos, o->Angle, rand_fps_check(2) ? white : dim, 25, scale + 0.3f);
    }

    vec3_t warm{0.7f, 0.5f, 0.2f};
    CreateSprite(BITMAP_LIGHT, worldPos, 2.f, warm, o, 0.f);
    vec3_t trunk{0.7f, 0.2f, 0.6f};
    b->TransformPosition(BoneTransform[3], zero, worldPos, false);
    CreateSprite(BITMAP_LIGHT, worldPos, 5.f, trunk, o, 0.f);

    constexpr int kRedFlareBones[4] = {53, 56, 59, 62};
    for (int bone : kRedFlareBones)
    {
        vec3_t flare{0.9f, 0.4f, 0.8f};
        b->TransformPosition(BoneTransform[bone], zero, worldPos, false);
        CreateSprite(BITMAP_LIGHT, worldPos, 1.5f, flare, o, 0.f);
        if (rand_fps_check(3))
        {
            const float delta = static_cast<float>(rand() % 30 + 5);
            worldPos[0] += rand_fps_check(2) ? delta : -delta;
            vec3_t gold{1.f, 0.8f, 0.4f};
            CreateParticle(BITMAP_SPARK + 1, worldPos, o->Angle, gold, 15, scale + 0.4f);
        }
    }
}

void StepMonsterAndFestivalVisuals(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    StepMagicSkeletonCloth(c, o);

    if (c->MonsterIndex == MONSTER_GOLDEN_GREAT_DRAGON)
        StepGoldenDragonAura(o, b);
    else if (c->MonsterIndex == MONSTER_ALQUAMOS || c->MonsterIndex == MONSTER_QUEEN_RAINER)
        StepAlquamosAndQueenRainerEyes(c, o, b, {scratch.relative, scratch.position, scratch.light});
    else if (c->MonsterIndex == MONSTER_MEGA_CRUST || c->MonsterIndex == MONSTER_ALPHA_CRUST ||
             c->MonsterIndex == MONSTER_OMEGA_WING || c->MonsterIndex == MONSTER_DARK_PHOENIX)
        StepCrustAndDarkPhoenixMonsterCloth(c, o);
    else if (c->MonsterIndex == MONSTER_DRAKAN || c->MonsterIndex == MONSTER_GREAT_DRAKAN)
        StepDrakanEmbers(c, o, b, {scratch.relative, scratch.position, scratch.light});

    StepMonsterAttachmentVisuals(c, o);
    StepLunarRabbitEffects(o);
    StepCherryBlossomVisuals(o);
}

void StepAvatarDisguiseClothAndTempParts(CHARACTER* c, OBJECT* o)
{
    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
    {
        if (c->m_pTempParts == nullptr)
        {
            auto* tempPart = new CSParts(MODEL_XMAS_EVENT_EARRING, 20);
            c->m_pTempParts = static_cast<CSIPartsMDL*>(tempPart);
            OBJECT* partObj = tempPart->GetObject();
            partObj->Velocity = 0.25f;
            partObj->Owner = o;
        }
        return;
    }

    if (!(o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_GM_CHARACTER))
        return;
    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;

    vec3_t pos, light{0.4f, 0.6f, 0.8f};
    VectorCopy(o->Position, pos);
    pos[2] += 100.f;
    CreateSprite(BITMAP_LIGHT, pos, 6.0f, light, o, 0.5f);
    const float lumi = sinf(static_cast<float>(WorldTime) * 0.05f) * 0.4f + 0.9f;
    Vector(lumi * 0.3f, lumi * 0.5f, lumi * 0.8f, light);
    CreateSprite(BITMAP_LIGHT, pos, 2.0f, light, o);

    if (o->m_pCloth == nullptr)
    {
        auto* cloth = new CPhysicsCloth[2];
        cloth[0].Create(o, 20, 0.0f, 5.0f, 10.0f, 6, 5, 30.0f, 70.0f, BITMAP_GM_HAIR_1, BITMAP_GM_HAIR_1,
                        PCT_COTTON | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
        cloth[0].SetWindMinMax(10, 20);
        cloth[0].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
        cloth[0].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

        cloth[1].Create(o, 20, 0.0f, 5.0f, 25.0f, 4, 4, 30.0f, 40.0f, BITMAP_GM_HAIR_3, BITMAP_GM_HAIR_3,
                        PCT_COTTON | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
        cloth[1].SetWindMinMax(8, 15);
        cloth[1].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
        cloth[1].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);
        o->m_pCloth = static_cast<void*>(cloth);
        o->m_byNumCloth = 2;
    }

    auto* cloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
    for (int i = 0; i < o->m_byNumCloth; ++i)
    {
        if (!cloth[i].Move2(0.005f, 5))
        {
            DeleteCloth(c, o);
            break;
        }
    }
}

void AttachDarkLordCapeSegments(CHARACTER* c, OBJECT* o, CPhysicsCloth* pCloth, int& numCloth)
{
    const bool emperor = (c->Wing.Type == MODEL_CAPE_OF_EMPEROR);
    const bool smallCape = (c->Wing.Type == MODEL_WING + 130);
    const int robeTex = emperor ? (BITMAP_ROBE + 9) : (BITMAP_ROBE + 7);
    const float extent = smallCape ? 100.0f : 180.0f;
    const int robeFlags = PCT_CURVED | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA | (emperor ? PCT_HEAVY : 0);

    pCloth[2].Create(o, 19, 0.0f, 8.0f, 10.0f, 10, 10, extent, extent, robeTex, robeTex, robeFlags);
    pCloth[2].AddCollisionSphere(-10.f, -10.0f, -10.0f, 25.0f, 17);
    pCloth[2].AddCollisionSphere(10.f, -10.0f, -10.0f, 25.0f, 17);
    pCloth[2].AddCollisionSphere(-10.f, -10.0f, 20.0f, 27.0f, 17);
    pCloth[2].AddCollisionSphere(10.f, -10.0f, 20.0f, 27.0f, 17);
    numCloth = emperor ? 6 : 3;

    const int armorType = c->BodyPart[BODYPART_ARMOR].Type;
    int skirtTex = 0;
    if (armorType == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD)
        skirtTex = BITMAP_DARK_LOAD_SKIRT;
    else if (armorType == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR)
        skirtTex = BITMAP_DARKLOAD_SKIRT_3RD;

    if (skirtTex != 0)
    {
        pCloth[3].Create(o, 18, 0.0f, 10.0f, -5.0f, 5, 5, 50.0f, 90.0f, skirtTex, skirtTex,
                         PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_SHORT_SHOULDER);
        pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
        if (numCloth == 3)
            numCloth = 4;
    }

    if (emperor)
    {
        pCloth[4].Create(o, 19, 30.0f, 15.0f, 10.0f, 2, 5, 12.0f, 200.0f, BITMAP_ROBE + 10, BITMAP_ROBE + 10,
                         PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_MASK_ALPHA);
        pCloth[4].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
        pCloth[4].AddCollisionSphere(0.f, 0.0f, 0.0f, 35.0f, 17);

        pCloth[5].Create(o, 19, -30.0f, 20.0f, 10.0f, 2, 5, 12.0f, 200.0f, BITMAP_ROBE + 10, BITMAP_ROBE + 10,
                         PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_MASK_ALPHA);
        pCloth[5].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
        pCloth[5].AddCollisionSphere(0.f, 0.0f, 0.0f, 35.0f, 17);
    }
}

void InstallDarkLordCloth(CHARACTER* c, OBJECT* o)
{
    int numCloth = (c->Wing.Type == MODEL_CAPE_OF_EMPEROR) ? 6 : 4;
    auto* pCloth = new CPhysicsCloth[numCloth];
    const int hairBaseFlags = PCT_CURVED | PCT_RUBBER2 | PLS_STRICTDISTANCE | PCT_SHORT_SHOULDER |
                              PCT_NORMAL_THICKNESS | PCT_OPT_HAIR;
    pCloth[0].Create(o, 20, 0.0f, 0.0f, 20.0f, 6, 5, 30.0f, 70.0f, BITMAP_ROBE + 6, BITMAP_ROBE + 6,
                     hairBaseFlags | PCT_MASK_LIGHT);
    pCloth[0].SetWindMinMax(10, 50);
    pCloth[0].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
    pCloth[0].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

    pCloth[1].Create(o, 20, 0.0f, 5.0f, 18.0f, 5, 5, 30.0f, 70.0f, BITMAP_ROBE + 6, BITMAP_ROBE + 6,
                     hairBaseFlags | PCT_MASK_BLEND);
    pCloth[1].SetWindMinMax(8, 40);
    pCloth[1].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
    pCloth[1].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

    AttachDarkLordCapeSegments(c, o, pCloth, numCloth);
    o->m_pCloth = static_cast<void*>(pCloth);
    o->m_byNumCloth = static_cast<BYTE>(numCloth);
}

void RefreshDarkLordSkirtCloth(CHARACTER* c, OBJECT* o)
{
    if (!o || !o->m_pCloth)
        return;
    const int armorType = c->BodyPart[BODYPART_ARMOR].Type;
    int skirtBitmap = 0;
    if (armorType == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD)
        skirtBitmap = BITMAP_DARK_LOAD_SKIRT;
    else if (armorType == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR)
        skirtBitmap = BITMAP_DARKLOAD_SKIRT_3RD;

    auto* cloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
    if (skirtBitmap == 0)
    {
        if (o->m_byNumCloth == 4)
        {
            cloth[3].Destroy();
            o->m_byNumCloth = 3;
        }
        else if (o->m_byNumCloth == 6 && cloth[3].GetOwner() != nullptr)
        {
            cloth[3].Destroy();
        }
        return;
    }

    const bool addFourth = (o->m_byNumCloth == 3);
    if (!addFourth && !(o->m_byNumCloth == 6 && cloth[3].GetOwner() == nullptr))
        return;
    cloth[3].Create(o, 18, 0.0f, 8.0f, -5.0f, 5, 5, 50.0f, 90.0f, skirtBitmap, skirtBitmap,
                    PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_CURVED | PCT_SHORT_SHOULDER);
    cloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
    if (addFourth)
        o->m_byNumCloth = 4;
}

void InstallRageFighterOrMonsterCloth(CHARACTER* c, OBJECT* o)
{
    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
    {
        const bool overrule = (c->Wing.Type == MODEL_CAPE_OF_OVERRULE);
        const bool smallCape = (c->Wing.Type == MODEL_WING + 135);
        const int numCloth = overrule ? 3 : 1;
        auto* pCloth = new CPhysicsCloth[numCloth];
        const int capeTex = overrule ? BITMAP_MANTOE : BITMAP_NCCAPE;
        const float width = smallCape ? 150.0f : 180.0f;
        const float height = smallCape ? 130.0f : 170.0f;
        pCloth[0].Create(o, 19, 0.0f, 15.0f, 5.0f, 10, 10, width, height, capeTex, capeTex,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, 20.0f, 37.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, 20.0f, 37.0f, 17);
        if (overrule)
        {
            pCloth[1].Create(o, 19, 25.0f, 15.0f, 2.0f, 2, 5, 12.0f, 180.0f, BITMAP_MANTO01, BITMAP_MANTO01,
                             PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_ELASTIC_RAGE_L | PCT_MASK_ALPHA);
            pCloth[1].AddCollisionSphere(0.0f, -15.0f, -20.0f, 35.0f, 2);
            pCloth[1].AddCollisionSphere(0.0f, 0.0f, 0.0f, 45.0f, 17);
            pCloth[2].Create(o, 19, -25.0f, 15.0f, 2.0f, 2, 5, 12.0f, 180.0f, BITMAP_MANTO01, BITMAP_MANTO01,
                             PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_ELASTIC_RAGE_R | PCT_MASK_ALPHA);
            pCloth[2].AddCollisionSphere(0.0f, -15.0f, -20.0f, 35.0f, 2);
            pCloth[2].AddCollisionSphere(0.0f, 0.0f, 0.0f, 50.0f, 17);
        }
        o->m_pCloth = static_cast<void*>(pCloth);
        o->m_byNumCloth = static_cast<BYTE>(numCloth);
        return;
    }

    auto* pCloth = new CPhysicsCloth[1];
    if (c->MonsterIndex == MONSTER_DEATH_KING)
    {
        pCloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 10, 10, 55.0f, 140.0f, BITMAP_ROBE + 2, BITMAP_ROBE + 2,
                         PCT_CURVED | PCT_MASK_ALPHA);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(0.f, -10.0f, -40.0f, 50.0f, 19);
    }
    else if (c->MonsterIndex == MONSTER_NIGHTMARE)
    {
        pCloth[0].Create(o, 2, 0.0f, 0.0f, 0.0f, 6, 6, 180.0f, 100.0f, BITMAP_NIGHTMARE_ROBE, BITMAP_NIGHTMARE_ROBE,
                         PCT_CYLINDER | PCT_MASK_ALPHA);
    }
    else if (c->Wing.Type == MODEL_WING_OF_RUIN)
    {
        pCloth[0].Create(o, 19, 0.0f, 15.0f, 0.0f, 10, 10, 120.0f, 120.0f, BITMAP_ROBE + 8, BITMAP_ROBE + 8,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
    }
    else
    {
        pCloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 10, 10, 75.0f, 120.0f, BITMAP_ROBE, BITMAP_ROBE + 1,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY);
    }
    o->m_pCloth = static_cast<void*>(pCloth);
    o->m_byNumCloth = 1;
}

bool ShouldStepCapeClothSegment(AvatarRenderScratch& scratch, int segment)
{
    auto* c = scratch.character;
    const auto& cloakLight = scratch.cloakLight;
    const bool defaultCloakTint = (cloakLight[0] == 1.f && cloakLight[1] == 1.f && cloakLight[2] == 1.f);
    const int baseClass = gCharacterManager.GetBaseClass(c->Class);

    if (baseClass == CLASS_DARK_LORD)
    {
        if (segment == 2 && defaultCloakTint && c->Wing.Type != MODEL_CAPE_OF_LORD &&
            c->Wing.Type != MODEL_CAPE_OF_EMPEROR && c->Wing.Type != MODEL_WING + 130)
        {
            return false;
        }
        if ((segment == 0 || segment == 1 || segment == 3) && g_ChangeRingMgr &&
            g_ChangeRingMgr->CheckDarkLordHair(c->Object.SubType))
        {
            return false;
        }
    }
    if (baseClass == CLASS_RAGEFIGHTER && segment == 0 && defaultCloakTint &&
        c->Wing.Type != MODEL_CAPE_OF_FIGHTER && c->Wing.Type != MODEL_CAPE_OF_OVERRULE &&
        c->Wing.Type != MODEL_WING + 135)
    {
        return false;
    }
    if (segment == 0 && g_ChangeRingMgr && g_ChangeRingMgr->CheckDarkCloak(c->Class, c->Object.SubType))
        return false;
    return c->Object.SubType != MODEL_CURSEDTEMPLE_ALLIED_PLAYER &&
           c->Object.SubType != MODEL_CURSEDTEMPLE_ILLUSION_PLAYER;
}

void StepCharacterCapeCloth(AvatarRenderScratch& scratch)
{
    if (!scratch.cloak)
        return;
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (!o->m_pCloth)
    {
        if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
            InstallDarkLordCloth(c, o);
        else
            InstallRageFighterOrMonsterCloth(c, o);
    }
    else if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
    {
        RefreshDarkLordSkirtCloth(c, o);
    }

    if (g_isCharacterBuff(o, eBuff_Cloaking) || !o->m_pCloth)
        return;

    auto* pCloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
    const float stepFlag = (g_isCharacterBuff(o, eDeBuff_Stun) || g_isCharacterBuff(o, eDeBuff_Sleep)) ? 0.0f : 0.005f;
    for (int i = 0; i < o->m_byNumCloth; ++i)
    {
        if (!ShouldStepCapeClothSegment(scratch, i) || pCloth[i].GetOwner() == nullptr)
            continue;
        if (!pCloth[i].Move2(stepFlag, 5))
        {
            DeleteCloth(c, o);
            break;
        }
    }
}

void ChooseWeaponLightForStep(AvatarRenderScratch& scratch, const PART_t* w)
{
    const float lumi = scratch.luminosity;
    if (w->Level >= 7)
    {
        Vector(lumi * 0.5f, lumi * 0.4f, lumi * 0.3f, scratch.light);
    }
    else if (w->Level >= 5)
    {
        Vector(lumi * 0.3f, lumi * 0.3f, lumi * 0.5f, scratch.light);
    }
    else if (w->Level >= 3)
    {
        Vector(lumi * 0.5f, lumi * 0.3f, lumi * 0.3f, scratch.light);
    }
    else
    {
        Vector(lumi * 0.3f, lumi * 0.3f, lumi * 0.3f, scratch.light);
    }
}

void ResetHolsteredPhoenixSoulStar(CHARACTER* c)
{
    for (int i = 0; i < 2; ++i)
    {
        if (c->Weapon[i].Type == MODEL_PHOENIX_SOUL_STAR && c->Weapon[i].AnimationFrame > 0.f)
        {
            PlayBuffer(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02);
            c->Weapon[i].CurrentAction = 0;
            c->Weapon[i].AnimationFrame = 0.f;
            c->Weapon[i].PriorAnimationFrame = 0.f;
            c->Weapon[i].PlaySpeed = 0.f;
        }
    }
}

void StepStowedAndBackAttachmentVisuals(CHARACTER* c, OBJECT* o, bool bindBack)
{
    const float wingSpeed = (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW) ? 1.f : 0.25f;
    bool carryOnBack = false;
    const bool lorenciaSkeleton = (o->Kind == KIND_NPC && gMapManager.WorldActive == WD_0LORENCIA &&
                                   o->Type == MODEL_PLAYER && o->SubType >= MODEL_SKELETON1 &&
                                   o->SubType <= MODEL_SKELETON3);
    for (int i = 0; i < 2; ++i)
    {
        int iType = c->Weapon[i].Type;
        int iLevel = c->Weapon[i].Level;
        const int iOption1 = c->Weapon[i].ExcellentFlags;
        if (iType < 0)
            continue;
        if (lorenciaSkeleton && i == 0)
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

        if (!carryOnBack || iType == -1 || g_CMonkSystem.IsSwordformGloves(iType))
            continue;
        if (iType == MODEL_STINGER_BOW)
        {
            PART_t* w1 = &c->Weapon[1];
            const BYTE savedBone = w1->LinkBone;
            w1->CurrentAction = 2;
            w1->PlaySpeed = 0.25f;
            w1->LinkBone = 47;
            StepLinkObjectVisuals(0.f, 0.f, 15.f, c, w1, iType, iLevel, iOption1, true, true);
            w1->LinkBone = savedBone;
            continue;
        }
        PART_t stowed = c->Wing;
        stowed.LinkBone = 47;
        stowed.PlaySpeed = (iType >= MODEL_SWORD && iType < MODEL_SHIELD + MAX_ITEM_INDEX) ? 0.f : wingSpeed;
        StepLinkObjectVisuals(0.f, 0.f, 15.f, c, &stowed, iType, iLevel, iOption1, true, true, i == 0);
    }

}

void StepBackQuestWingAndHelperVisuals(CHARACTER* c, OBJECT* o, float wingSpeed)
{
    if (gMapManager.InBloodCastle() && c->EtcPart >= 1 && c->EtcPart <= 3)
    {
        const int questModels[3] = {MODEL_DIVINE_STAFF_OF_ARCHANGEL, MODEL_DIVINE_SWORD_OF_ARCHANGEL,
                                    MODEL_DIVINE_CB_OF_ARCHANGEL};
        c->Wing.LinkBone = 47;
        c->Wing.PlaySpeed = wingSpeed;
        StepLinkObjectVisuals(0.f, 0.f, 15.f, c, &c->Wing, questModels[c->EtcPart - 1], 0, 0, true, true);
    }

    CreatePartsFactory(c);
    StepParts(c);

    if (gMapManager.InChaosCastle())
        return;

    if (c->Wing.Type != -1)
    {
        PART_t* wing = &c->Wing;
        const bool isCape = (wing->Type == MODEL_CAPE_OF_EMPEROR || wing->Type == MODEL_CAPE_OF_OVERRULE);
        wing->LinkBone = isCape ? 19 : 47;
        if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
            wing->PlaySpeed = (wing->Type == MODEL_WING_OF_STORM) ? 0.5f : 1.f;
        else
            wing->PlaySpeed = 0.25f;
        StepLinkObjectVisuals(0.f, 0.f, 15.f, c, wing, wing->Type, wing->Level, wing->ExcellentFlags, isCape, true);
    }

    if (c->Helper.Type == MODEL_IMP)
    {
        c->Helper.LinkBone = 34;
        c->Helper.PlaySpeed = 0.5f;
        StepLinkObjectVisuals(20.f, 0.f, 0.f, c, &c->Helper, MODEL_IMP, c->Helper.Level, c->Helper.ExcellentFlags,
                              false, true);
        StepBackImpVisuals(c, o);
    }
}

void StepWeaponsInHandVisuals(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    StepCriticalDamageWeaponAura(scratch);
    c->PostMoveProcess_Process();

    for (int i = 0; i < 2; ++i)
    {
        if (i == 0)
        {
            if (o->CurrentAction == PLAYER_ATTACK_SKILL_FURY_STRIKE && o->AnimationFrame <= 4.f)
                continue;
            if (c->PostMoveProcess_IsProcessing())
            {
                c->Skill = 0;
                continue;
            }
        }
        PART_t* w = &c->Weapon[i];
        if (w->Type == -1 || w->Type == MODEL_BOLT || w->Type == MODEL_ARROWS || w->Type == MODEL_DARK_RAVEN_ITEM)
            continue;
        UpdateEquippedWeaponAnimationState(o, w);
        if (!g_CMonkSystem.IsSwordformGloves(w->Type))
            StepLinkObjectVisuals(0.f, 0.f, 0.f, c, w, w->Type, w->Level, w->ExcellentFlags, false, true);

        ChooseWeaponLightForStep(scratch, w);
        if (c->PK < PVP_MURDERER2 && c->Level != 4)
            StepHeldWeaponAmbientGlow(scratch, w);
    }
}

void StepSingleCharacterVisuals(CHARACTER* c, int slot)
{
    OBJECT* o = &c->Object;
    if (!StepChristmasCostumeOwnerAndExpiry(c, o, slot))
        return;
    if (!o->Live || !o->Visible || g_isCharacterBuff(o, eBuff_CrywolfNPCHide))
        return;
    if (o->Type < 0 || o->Type >= MAX_MODELS || Models[o->Type].NumActions == 0)
        return;

    EnsureCharacterPoseEvaluated(o, slot);
    StepBloodCastleCorpseClamp(c, o);
    StepDoppelgangerFadeAndAscension(c, o);

    vec3_t rel{0.f, 0.f, 0.f};
    vec3_t pos{0.f, 0.f, 0.f};
    vec3_t light{1.f, 1.f, 1.f};
    AvatarRenderScratch scratch{c, o, &Models[o->Type], 0, true, rel, pos, light, {}};
    scratch.luminosity = static_cast<float>(rand() % 30 + 70) * 0.01f;

    StepMonsterAndFestivalVisuals(scratch);
    // CheckFullSet also applies a Chaos Castle disguise and updates equipment globals. It is simulation.
    scratch.fullset = o->Type == MODEL_PLAYER && !c->HideShadow && CheckFullSet(c);
    ChooseCharacterCapeColorPure(scratch);
    SetCharacterLightingPure(scratch);
    StepAvatarDisguiseClothAndTempParts(c, o);
    StepCharacterCapeCloth(scratch);

    if (!gMapManager.InChaosCastle() && !(gMapManager.IsCursedTemple() && !c->SafeZone))
        StepGradeObjectVisuals(c);

    for (int i = 0; i < 2; ++i)
    {
        if (g_CMonkSystem.EqualItemModelType(c->Weapon[i].Type) == MODEL_PHOENIX_SOUL_STAR)
        {
            c->Weapon[i].LinkBone = i ? 37 : 28;
            StepLinkObjectVisuals(i ? 100.f : 80.f, 10.f, -75.f, c, &c->Weapon[i], MODEL_SWORD_35_WING, 0, 0, true,
                                  true, true);
        }
    }

    const bool bindOnBack = ShouldBindBackWeaponForCharacter(c, o);
    if (o->Type == MODEL_PLAYER)
    {
        const bool isFlying = (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW);
        const float wingSpeed = isFlying ? 1.f : 0.25f;
        StepStowedAndBackAttachmentVisuals(c, o, bindOnBack);
        StepBackQuestWingAndHelperVisuals(c, o, wingSpeed);
    }
    else if (c->m_pTempParts != nullptr)
        StepParts(c);

    if (bindOnBack)
        ResetHolsteredPhoenixSoulStar(c);
    else
        StepWeaponsInHandVisuals(scratch);

    StepCharacterModelBuffs(scratch);

    if (SceneFlag == MAIN_SCENE && o->Kind == KIND_PLAYER && !gMapManager.InBloodCastle() &&
        !gMapManager.InChaosCastle() && !gMapManager.InBattleCastle())
    {
        RenderProtectGuildMark(c);
    }
    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_SUMMONER)
    {
        PART_t* book = &c->Weapon[1];
        g_SummonSystem.MoveEquipEffect(c, book->Type, book->Level, book->ExcellentFlags);
    }
    if (o->Type == MODEL_PLAYER)
        battleCastle::CreateBattleCastleCharacter_Visual(c, o);
}

void StepVisualSlot(CHARACTER& c, int slot)
{
    if (StepSiegeCloakAndInvisibleHeroSlot(&c, slot) || !c.Object.Live)
        return;
    const Render::Effects::Step::Source emitterScope({&c.Object.Live, &c.RosterGeneration, c.RosterGeneration});
    StepSingleCharacterVisuals(&c, slot);
}

void TickAllCharactersVisuals()
{
    if (!CharactersClient)
        return;
    const bool needsVacantSlots =
        battleCastle::IsBattleCastleStart() ||
        (Hero && !Hero->Object.Live && (Hero->CtlCode & kInvisibleHeroControlFlag) && SceneFlag == MAIN_SCENE);
    if (needsVacantSlots)
    {
        for (int slot = 0; slot < MAX_CHARACTERS_CLIENT; ++slot)
            StepVisualSlot(CharactersClient[slot], slot);
    }
    else
        VisitCharacterVisualSlots(StepVisualSlot);

    if (gMapManager.InBattleCastle() || gMapManager.WorldActive == WD_31HUNTING_GROUND)
        battleCastle::InitEtcSetting();
}
}

void RunCharacterVisualStep()
{
    static Render::Effects::Step::Pass s_characterVisualPass;
    Render::Effects::Step::Run(s_characterVisualPass, FPS_ANIMATION_FACTOR, WorldTime, gMapManager.WorldActive,
                               SceneFlag, TickAllCharactersVisuals);
}
}
