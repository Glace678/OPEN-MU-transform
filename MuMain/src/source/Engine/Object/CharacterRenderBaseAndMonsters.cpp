// Purpose: Pure read-only base character mesh, monster reflective coat, attachment, and terrain shadow submission.
// Entry points: PrepareCharacterRenderBasePure and RenderCharacterMonsterOrFestivalMeshesPure.
// Collaborators: ZzzCharacter.cpp, CharacterRenderPipeline.h, PhysicsManager, ZzzBMD.
// Invariant: Zero persistent CHARACTER/OBJECT mutation, zero rand() calls, zero effect/particle/sound births.
#include "stdafx.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Engine/Object/CharacterRenderPipeline.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "World/MapInfra/MapManager.h"

namespace
{
using Engine::Characters::AvatarRenderScratch;

bool IsMagicSkeletonMonster(EMonsterType monster) noexcept
{
    return monster >= MONSTER_MAGIC_SKELETON_1 && monster <= MONSTER_MAGIC_SKELETON_7;
}

bool IsGoldenOrReflectiveMonster(EMonsterType monster) noexcept
{
    return monster == MONSTER_BALROG || monster == MONSTER_GOLDEN_BUDGE_DRAGON ||
           monster == MONSTER_SILVER_VALKYRIE || monster == MONSTER_ZAIKAN || monster == MONSTER_METAL_BALROG ||
           (78 <= monster && monster <= MONSTER_GOLDEN_WHEEL) ||
           (monster >= MONSTER_GOLDEN_DARK_KNIGHT && monster <= MONSTER_GOLDEN_RABBIT);
}

void ComputeShadowAdjustedPosition(const CHARACTER* c, const OBJECT* o, vec3_t outPos)
{
    VectorCopy(o->Position, outPos);
    if (gMapManager.InBloodCastle() && o->m_bActionStart && c->Dead > 0)
    {
        const float height = RequestTerrainHeight(outPos[0], outPos[1]);
        if (height < outPos[2])
            outPos[2] = height;
    }
}

BYTE RenderSkeletonOrSelectModePure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const int  Select    = scratch.select;
    const bool Translate = scratch.translate;

    if (!IsMagicSkeletonMonster(c->MonsterIndex))
        return (o->Type == MODEL_PLAYER) ? CHARACTER_ANIMATION : CHARACTER_RENDER_OBJ;

    const BOOL bRender = Calc_RenderObject(o, Translate, Select, 0);
    if (auto* pCloth = static_cast<CPhysicsCloth*>(o->m_pCloth))
        pCloth[0].Render();
    if (bRender)
        Draw_RenderObject(o, Translate, Select, 0);
    return CHARACTER_NONE;
}

const CHARACTER* ResolveOwnerCharacter(const OBJECT* owner) noexcept
{
    if (!CharactersClient || owner == nullptr)
        return nullptr;

    const auto baseAddr = reinterpret_cast<std::uintptr_t>(&CharactersClient[0].Object);
    const auto lastAddr = reinterpret_cast<std::uintptr_t>(&CharactersClient[MAX_CHARACTERS_CLIENT - 1].Object);
    const auto objAddr  = reinterpret_cast<std::uintptr_t>(owner);
    if (objAddr < baseAddr || objAddr > lastAddr)
        return nullptr;

    const std::size_t delta = static_cast<std::size_t>(objAddr - baseAddr);
    if ((delta % sizeof(CHARACTER)) != 0)
        return nullptr;

    const int ownerSlot = static_cast<int>(delta / sizeof(CHARACTER));
    return (&CharactersClient[ownerSlot].Object == owner) ? &CharactersClient[ownerSlot] : nullptr;
}

bool IsExpiredOrOrphanChristmasCostume(const CHARACTER* c, const OBJECT* o)
{
    if (c == nullptr || o == nullptr || o->Type != MODEL_PLAYER)
        return false;
    const bool companionSubType = (o->SubType == MODEL_XMAS_EVENT_CHA_SSANTA ||
                                   o->SubType == MODEL_XMAS_EVENT_CHA_SNOWMAN ||
                                   o->SubType == MODEL_XMAS_EVENT_CHA_DEER);
    if (!companionSubType)
        return false;

    const CHARACTER* ownerChar = ResolveOwnerCharacter(o->Owner);
    if (ownerChar == nullptr)
        return true;
    return !ownerChar->Object.Live || ownerChar->m_iTempKey != c->Key || ownerChar->RosterGeneration == 0;
}

void RenderPlayerTerrainShadowPure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const bool Translate = scratch.translate;
    if (o->Alpha < 0.5f || c->HideShadow)
        return;

    const bool ridingSmallMount =
        (MODEL_HORN_OF_UNIRIA <= c->Helper.Type && c->Helper.Type <= MODEL_HORN_OF_DINORANT) && !c->SafeZone;
    if (gMapManager.WorldActive == WD_10HEAVEN || o->Type != MODEL_PLAYER || ridingSmallMount ||
        gMapManager.InHellas())
        return;

    vec3_t savedPos;
    VectorCopy(o->Position, savedPos);
    ComputeShadowAdjustedPosition(c, o, o->Position);
    o->EnableShadow = true;

    for (int i = MAX_BODYPART - 1; i >= 0; i--)
    {
        PART_t* p = &c->BodyPart[i];
        if (p->Type != -1)
            RenderPartObject(o, p->Type, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate);
        else
            RenderPartObject(o, MODEL_SHADOW_BODY, nullptr, c->Light, o->Alpha, 0, 0, 0, false, false, Translate);
    }

    for (int i = 0; i < 2; i++)
    {
        const PART_t* p = &c->Weapon[i];
        if (p->Type >= MODEL_SHORT_BOW && p->Type <= MODEL_BOW + 32)
            continue;
        if (p->Type != -1 && !c->SafeZone)
        {
            PART_t shadowPart = *p;
            RenderLinkObject(0.f, 0.f, 0.f, c, &shadowPart, p->Type, 0, 0, false, Translate);
        }
    }

    o->EnableShadow = false;
    VectorCopy(savedPos, o->Position);
}

bool UsesMonsterIndexRenderArg(EMonsterType m) noexcept
{
    return m == MONSTER_METAL_BALROG || m == MONSTER_ALPHA_CRUST || m == MONSTER_GREAT_DRAKAN ||
           m == MONSTER_WHITE_WIZARD || m == MONSTER_ORC_SOLDIER_OF_DOOM || m == MONSTER_ORC_ARCHER_OF_DOOM ||
           m == MONSTER_MUTANT_HERO || m == MONSTER_OMEGA_WING || m == MONSTER_AXE_HERO ||
           m == MONSTER_GIGAS_GOLEM || m == MONSTER_SCOUTHERO || m == MONSTER_WEREWOLFHERO ||
           m == MONSTER_VALAM || m == MONSTER_SOLAM || m == MONSTER_SCOUT || static_cast<int>(m) == 319;
}

void RenderCharacterNonPlayerBasePure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const int  Select    = scratch.select;
    const bool Translate = scratch.translate;

    if (UsesMonsterIndexRenderArg(c->MonsterIndex))
    {
        RenderObject(o, Translate, Select, c->MonsterIndex);
        return;
    }

    if (c->MonsterIndex == MONSTER_DREADFEAR && o->CurrentAction == MONSTER01_ATTACK2)
        RenderObject_AfterImage(o, Translate, Select, 0);
    else
        RenderObject(o, Translate, Select, 0);
}

bool ShouldSkipMonsterTerrainShadow(const CHARACTER* c, const OBJECT* o) noexcept
{
    if (o->Type == MODEL_PLAYER || o->Kind == KIND_TRAP || gMapManager.WorldActive == WD_10HEAVEN || o->Alpha < 0.3f)
        return true;

    return c->MonsterIndex == MONSTER_ICE_QUEEN || c->MonsterIndex == MONSTER_ICE_MONSTER ||
           c->MonsterIndex == MONSTER_RED_DRAGON || c->MonsterIndex == MONSTER_ELF_LALA ||
           c->MonsterIndex == MONSTER_ZAIKAN || c->MonsterIndex == MONSTER_DEATH_BEAM_KNIGHT ||
           c->MonsterIndex == MONSTER_GATE_TO_KALIMA_1;
}

void RenderMonsterTerrainShadowPure(AvatarRenderScratch& scratch)
{
    auto* c              = scratch.character;
    auto* o              = scratch.object;
    const bool Translate = scratch.translate;
    if (ShouldSkipMonsterTerrainShadow(c, o))
        return;

    vec3_t savedPos;
    VectorCopy(o->Position, savedPos);
    ComputeShadowAdjustedPosition(c, o, o->Position);

    const int savedHiddenMesh = o->HiddenMesh;
    const bool isArchangel =
        (c->MonsterIndex == MONSTER_ARCHANGEL || c->MonsterIndex == MONSTER_MESSENGER_OF_ARCH);
    if (isArchangel)
        o->HiddenMesh = 2;

    if (o->Type != MODEL_STATUE_OF_SAINT && o->Type != MODEL_CASTLE_GATE &&
        !(o->Type >= MODEL_FACE && o->Type <= MODEL_FACE + 6))
    {
        o->EnableShadow = true;
        RenderPartObject(o, o->Type, nullptr, c->Light, o->Alpha, 0, 0, 0, false, false, Translate);
        o->EnableShadow = false;
    }

    if (isArchangel)
    {
        EnableAlphaBlend();
        const float luminosity = sinf(static_cast<float>(WorldTime) * 0.0015f) * 0.3f + 0.8f;
        vec3_t light;
        Vector(luminosity * 0.5f, luminosity * 0.5f, luminosity, light);
        RenderTerrainAlphaBitmap(BITMAP_MAGIC + 1, o->Position[0], o->Position[1], 2.7f, 2.7f, light, -o->Angle[2]);
    }

    o->HiddenMesh = savedHiddenMesh;
    VectorCopy(savedPos, o->Position);
}

void RenderMonsterReflectiveCoatPure(CHARACTER* c, OBJECT* o)
{
    vec3_t backupBodyLight{};
    const float bright = (c->MonsterIndex == MONSTER_ZAIKAN) ? 0.5f : 1.f;
    const bool isGoldenFamily =
        c->MonsterIndex == MONSTER_GOLDEN_BUDGE_DRAGON ||
        (78 <= c->MonsterIndex && c->MonsterIndex <= MONSTER_GOLDEN_WHEEL) ||
        (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT && c->MonsterIndex <= MONSTER_GOLDEN_RABBIT);

    if (isGoldenFamily)
    {
        if (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT)
        {
            VectorCopy(Models[o->Type].BodyLight, backupBodyLight);
            Vector(1.f, 0.6f, 0.3f, Models[o->Type].BodyLight);
        }
        if (c->MonsterIndex == MONSTER_GOLDEN_GREAT_DRAGON)
            Vector(1.f, 0.0f, 0.0f, Models[o->Type].BodyLight);

        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_METAL | RENDER_BRIGHT, bright);
    }

    const int chromeFlags = (c->MonsterIndex == MONSTER_METAL_BALROG)
                                ? (RENDER_CHROME | RENDER_BRIGHT | RENDER_EXTRA)
                                : (RENDER_CHROME | RENDER_BRIGHT);
    RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, chromeFlags, bright);

    if (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT && c->MonsterIndex <= MONSTER_GOLDEN_RABBIT)
        VectorCopy(backupBodyLight, Models[o->Type].BodyLight);
}

void RenderDrakanCoatPure(CHARACTER* c, OBJECT* o)
{
    const int extraFlag = (c->MonsterIndex == MONSTER_DRAKAN) ? 0 : RENDER_EXTRA;
    RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_CHROME | RENDER_BRIGHT | extraFlag, 1.f);
    if (c->MonsterIndex == MONSTER_DRAKAN)
    {
        RenderPartObjectBodyColor2(&Models[o->Type], o, o->Type, o->Alpha,
                                   RENDER_CHROME2 | RENDER_LIGHTMAP | RENDER_BRIGHT, 1.f);
    }
}

void RenderDarkPhoenixPure(CHARACTER* c, OBJECT* o, bool Translate, int Select)
{
    const float savedBlendLight = o->BlendMeshLight;
    const int   savedBlendMesh  = o->BlendMesh;
    const short savedType       = o->Type;

    float fSin = 0.5f * (1.0f + sinf(static_cast<float>(static_cast<int>(WorldTime) % 10000) * 0.001f));
    RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_CHROME | RENDER_BRIGHT,
                              0.3f + fSin * 0.7f);
    o->BlendMeshLight = 0.3f * (1.0f - fSin) + 0.3f;
    o->BlendMesh      = 0;
    RenderObject(o, Translate, 2, 0);
    RenderObject(o, Translate, 3, 0);
    o->BlendMesh = -1;

    if (o->BoneTransform)
        std::memcpy(g_fBoneSave[2], o->BoneTransform[24], 3 * 4 * sizeof(float));
    o->Type = static_cast<short>(savedType + 1);
    RenderObject(o, Translate, Select, 0);
    if (o->BoneTransform)
    {
        std::memcpy(g_fBoneSave[0], o->BoneTransform[23], 3 * 4 * sizeof(float));
        std::memcpy(g_fBoneSave[1], o->BoneTransform[14], 3 * 4 * sizeof(float));
    }

    if (auto* pCloth = static_cast<CPhysicsCloth*>(c->Object.m_pCloth))
        pCloth[0].Render();

    o->Type           = savedType;
    o->BlendMesh      = savedBlendMesh;
    o->BlendMeshLight = savedBlendLight;
}

void RenderRedDragonAttachmentsPure(CHARACTER* c, OBJECT* o, bool Translate)
{
    PART_t headPart        = c->Wing;
    headPart.Type          = MODEL_BOSS_HEAD;
    headPart.LinkBone      = 9;
    headPart.CurrentAction = 1;
    headPart.PriorAction   = 1;
    headPart.PlaySpeed     = 0.2f;
    RenderLinkObject(0.f, 0.f, -40.f, c, &headPart, headPart.Type, 0, 0, false, Translate);

    PART_t princessPart   = headPart;
    princessPart.Type     = MODEL_PRINCESS;
    princessPart.LinkBone = 61;

    const float savedScale = o->Scale;
    vec3_t savedLight;
    VectorCopy(c->Light, savedLight);
    Vector(1.f, 1.f, 1.f, c->Light);
    o->Scale = 0.9f;
    RenderLinkObject(0.f, -40.f, 45.f, c, &princessPart, princessPart.Type, 0, 0, false, Translate);
    VectorCopy(savedLight, c->Light);
    o->Scale = savedScale;
}

void RenderSaintStatueAttachmentsPure(CHARACTER* c, OBJECT* o)
{
    PART_t relicPart        = c->Wing;
    relicPart.LinkBone      = 1;
    relicPart.CurrentAction = 1;
    relicPart.PriorAction   = 1;
    relicPart.PlaySpeed     = 0.2f;

    const float savedScale = o->Scale;
    o->Scale               = 0.7f;
    if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_1)
        relicPart.Type = MODEL_DIVINE_STAFF_OF_ARCHANGEL;
    else if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_2)
        relicPart.Type = MODEL_DIVINE_SWORD_OF_ARCHANGEL;
    else if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_3)
    {
        relicPart.Type = MODEL_DIVINE_CB_OF_ARCHANGEL;
        o->Scale       = 0.9f;
    }

    RenderLinkObject(0.f, 0.f, 0.f, c, &relicPart, relicPart.Type, 0, 0, true, true);
    o->Scale = savedScale;
}

void RenderMonsterAttachmentsPure(CHARACTER* c, OBJECT* o, bool Translate)
{
    if (c->MonsterIndex == MONSTER_GOLDEN_TITAN || c->MonsterIndex == MONSTER_GOLDEN_SOLDIER)
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_METAL | RENDER_BRIGHT, 1.f,
                                  BITMAP_SHINY + 1);
    }

    if (c->MonsterIndex == MONSTER_RED_DRAGON)
        RenderRedDragonAttachmentsPure(c, o, Translate);
    else if (c->MonsterIndex >= MONSTER_STATUE_OF_SAINT_1 && c->MonsterIndex <= MONSTER_STATUE_OF_SAINT_3)
        RenderSaintStatueAttachmentsPure(c, o);
    else if (c->MonsterIndex == MONSTER_WHITE_WIZARD)
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_BRIGHT | RENDER_EXTRA, 1.0f);
}
}  // namespace

namespace Engine::Characters
{
bool PrepareCharacterRenderBasePure(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    if (IsExpiredOrOrphanChristmasCostume(scratch.character, o))
        return false;

    const BYTE mode = RenderSkeletonOrSelectModePure(scratch);
    if (mode == CHARACTER_ANIMATION)
        Calc_ObjectAnimation(o, scratch.translate, scratch.select);

    RenderPlayerTerrainShadowPure(scratch);
    if (mode == CHARACTER_RENDER_OBJ)
        RenderCharacterNonPlayerBasePure(scratch);
    RenderMonsterTerrainShadowPure(scratch);
    return true;
}

void RenderCharacterMonsterOrFestivalMeshesPure(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (IsGoldenOrReflectiveMonster(c->MonsterIndex))
    {
        RenderMonsterReflectiveCoatPure(c, o);
    }
    else if (c->MonsterIndex == MONSTER_MEGA_CRUST || c->MonsterIndex == MONSTER_ALPHA_CRUST ||
             c->MonsterIndex == MONSTER_OMEGA_WING)
    {
        if (auto* pCloth = static_cast<CPhysicsCloth*>(o->m_pCloth))
            pCloth[0].Render();
    }
    else if (c->MonsterIndex == MONSTER_DRAKAN || c->MonsterIndex == MONSTER_GREAT_DRAKAN)
    {
        RenderDrakanCoatPure(c, o);
    }
    else if (c->MonsterIndex == MONSTER_DARK_PHOENIX)
    {
        RenderDarkPhoenixPure(c, o, scratch.translate, scratch.select);
    }

    RenderMonsterAttachmentsPure(c, o, scratch.translate);
    if (o->Type == MODEL_NPC_CHERRYBLOSSOM)
    {
        const float luminosity = absf(sinf(static_cast<float>(WorldTime) * 0.002f)) * 0.4f;
        Vector(0.5f + luminosity, luminosity, luminosity, scratch.light);
    }
}
}
