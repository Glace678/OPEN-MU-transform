// 职责：由坐骑动作发出烟尘、波纹和战斗特效。
// 不变量：模拟与显示位姿分开；物种规则和调用顺序保持 25 Hz 基准。
#include "stdafx.h"
#include "GOBoidInternal.h"
#include "Core/Time/FrameScaling.h"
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

#include <array>
#include <cstddef>
#include <cstdint>

namespace mu::boid
{
namespace
{
bool EvaluateLocalMountBones(OBJECT* mountObject, BMD* mountModel, int boneIndex,
                             vec34_t (&localBoneMatrices)[MAX_BONES])
{
    if (mountObject == nullptr || mountModel == nullptr)
        return false;
    if (boneIndex < 0 || boneIndex >= MAX_BONES || boneIndex >= mountModel->NumBones)
        return false;

    VectorCopy(mountObject->Position, mountModel->BodyOrigin);
    mountModel->BodyScale     = mountObject->Scale;
    mountModel->CurrentAction = mountObject->CurrentAction;
    mountModel->Animation(localBoneMatrices, mountObject->AnimationFrame, mountObject->PriorAnimationFrame,
                          mountObject->PriorAction, mountObject->Angle, mountObject->HeadAngle);
    return true;
}

bool TransformMountBonePoint(OBJECT* mountObject, BMD* mountModel, int boneIndex, vec3_t localOffsetUnits,
                             vec3_t worldPositionUnits)
{
    vec34_t localBoneMatrices[MAX_BONES];
    if (!EvaluateLocalMountBones(mountObject, mountModel, boneIndex, localBoneMatrices))
        return false;

    mountModel->TransformPosition(localBoneMatrices[boneIndex], localOffsetUnits, worldPositionUnits);
    return true;
}

int SelectHorseHeavenBoneIndex(float animationFrame)
{
    if (animationFrame > 1.f && animationFrame < 1.2f)
        return 19;
    if (animationFrame > 1.1f && animationFrame < 1.4f)
        return 25;
    if (animationFrame > 1.3f && animationFrame < 1.6f)
        return 32;
    if (animationFrame > 1.5f && animationFrame <= 1.8f)
        return 38;
    return -1;
}
}  // namespace

void EmitFenrirHeavenWave(OBJECT* o, BMD* b, vec3_t Light)
{
    if (o == nullptr || b == nullptr)
        return;

    vec3_t worldPositionUnits;
    bool   emitWave         = false;
    vec3_t localOffsetUnits = {120.f, 0.f, 32.f};

    if (o->AnimationFrame > 1.f && o->AnimationFrame < 1.2f)
    {
        if (TransformMountBonePoint(o, b, 22, localOffsetUnits, worldPositionUnits))  // R Hand
        {
            worldPositionUnits[0] += 40.f;
            emitWave = true;
        }
    }
    else if (o->AnimationFrame > 4.8f && o->AnimationFrame <= 5.0f)
    {
        if (TransformMountBonePoint(o, b, 44, localOffsetUnits, worldPositionUnits))  // R Foot
        {
            worldPositionUnits[0] += 40.f;
            worldPositionUnits[2] += 700.f;
            emitWave = true;
        }
    }

    if (!emitWave || !SimChance(1))
        return;

    vec3_t particlePosUnits;
    Vector(worldPositionUnits[0], worldPositionUnits[1], worldPositionUnits[2], particlePosUnits);
    CreateEffect(BITMAP_SHOCK_WAVE, particlePosUnits, o->Angle, Light, 1);

    for (int particleIndex = 0; particleIndex < SimRandom() % 5 + 5; ++particleIndex)
    {
        Vector(worldPositionUnits[0] + static_cast<float>(SimRandom() % 50 - 25),
               worldPositionUnits[1] + static_cast<float>(SimRandom() % 50 - 25),
               worldPositionUnits[2] + static_cast<float>(SimRandom() % 16 - 8) - 10.f, particlePosUnits);
        CreateParticle(BITMAP_SMOKE, particlePosUnits, o->Angle, Light);
    }
}

void EmitHorseHeavenWave(OBJECT* o, BMD* b, vec3_t Light)
{
    if (o == nullptr || b == nullptr)
        return;

    vec3_t    worldPositionUnits;
    vec3_t    localOffsetUnits = {120.f, 0.f, SimRandom() % 64 - 32.f};
    const int boneIndex        = SelectHorseHeavenBoneIndex(o->AnimationFrame);
    if (boneIndex < 0 || !TransformMountBonePoint(o, b, boneIndex, localOffsetUnits, worldPositionUnits))
        return;

    vec3_t particlePosUnits;
    Vector(worldPositionUnits[0] + static_cast<float>(SimRandom() % 16 - 8),
           worldPositionUnits[1] + static_cast<float>(SimRandom() % 16 - 8), worldPositionUnits[2], particlePosUnits);
    CreateEffect(BITMAP_SHOCK_WAVE, particlePosUnits, o->Angle, Light, 1);

    for (int particleIndex = 0; particleIndex < SimRandom() % 5 + 5; ++particleIndex)
    {
        Vector(worldPositionUnits[0] + static_cast<float>(SimRandom() % 50 - 25),
               worldPositionUnits[1] + static_cast<float>(SimRandom() % 50 - 25),
               worldPositionUnits[2] + static_cast<float>(SimRandom() % 16 - 8) - 10.f, particlePosUnits);
        CreateParticle(BITMAP_SMOKE, particlePosUnits, o->Angle, Light);
    }
}


void EmitMountDust(OBJECT* o, OBJECT* owner, DustSource source)
{
    vec3_t light = {1.f, 1.f, 1.f};
    vec3_t position;
    const auto world = gMapManager.WorldActive;
    if (source == DustSource::Pegasus)
    {
        if (!SimChance(2) || world == WD_10HEAVEN || g_Direction.m_CKanturu.IsMayaScene())
            return;
    }
    else if (!SimChance(source == DustSource::Fenrir ? 3 : 2) || gMapManager.InHellas())
        return;
    if (g_isCharacterBuff(owner, eBuff_Cloaking))
        return;

    Vector(o->Position[0] + static_cast<float>(SimRandom() % 64 - 32),
           o->Position[1] + static_cast<float>(SimRandom() % 64 - 32),
           o->Position[2] + static_cast<float>(SimRandom() % 32 - 16), position);
    if (world == WD_2DEVIAS)
        CreateParticle(BITMAP_SMOKE, position, o->Angle, light);
    else if (world != WD_10HEAVEN && !g_Direction.m_CKanturu.IsMayaScene())
        CreateParticle(BITMAP_SMOKE + 1, position, o->Angle, light);
}

void EmitFenrirFeet(OBJECT* o, OBJECT* owner, BMD* b)
{
    vec3_t light = {1.f, 1.f, 1.f};
    if (gMapManager.WorldActive == WD_10HEAVEN)
        EmitFenrirHeavenWave(o, b, light);
    else
        EmitMountDust(o, owner, DustSource::Fenrir);
}

void EmitHorseFeet(OBJECT* o, OBJECT* owner, BMD* b)
{
    vec3_t light = {1.f, 1.f, 1.f};
    if (gMapManager.WorldActive == WD_10HEAVEN || g_Direction.m_CKanturu.IsMayaScene())
        EmitHorseHeavenWave(o, b, light);
    else
        EmitMountDust(o, owner, DustSource::Horse);
}

void EmitHorseBreath(OBJECT* o, OBJECT* owner, BMD* b)
{
    if (o == nullptr || owner == nullptr || b == nullptr)
        return;
    if (g_isCharacterBuff(owner, eBuff_Cloaking) || !SimChance(3))
        return;

    vec3_t localOffsetUnits = {50.f, -4.f, 0.f};
    vec3_t worldPositionUnits;
    if (!TransformMountBonePoint(o, b, 27, localOffsetUnits, worldPositionUnits))
        return;

    const int world    = gMapManager.WorldActive;
    const int particle = world == WD_7ATLANSE || world == WD_67DOPPLEGANGER3 ? BITMAP_BUBBLE : BITMAP_SMOKE;
    CreateParticle(particle, worldPositionUnits, o->Angle, o->Light);
}

void EmitHorseAttack(OBJECT* o, BMD* b)
{
    if (o == nullptr || b == nullptr || o->CurrentAction != 3)
        return;

    vec34_t localBoneMatrices[MAX_BONES];
    if (EvaluateLocalMountBones(o, b, 9, localBoneMatrices))
    {
        vec3_t firstOffsetUnits  = {60.f, 0.f, 0.f};
        vec3_t secondOffsetUnits = {};
        vec3_t lightColor        = {1.f, 1.f, 1.f};
        vec3_t blurStartUnits;
        vec3_t blurEndUnits;
        b->TransformPosition(localBoneMatrices[9], firstOffsetUnits, blurStartUnits);
        b->TransformPosition(localBoneMatrices[9], secondOffsetUnits, blurEndUnits);
        CreateBlur(Hero, blurStartUnits, blurEndUnits, lightColor, 0);
    }
    RenderDarkHorseSkill(o, b);
}

void EmitHorseExtState(OBJECT* o, OBJECT* owner)
{
    if (owner->ExtState != 1)
    {
        owner->ExtState = 0;
        return;
    }

    vec3_t offset = {0.f, 50.f, 0.f};
    vec3_t angle = {};
    float matrix[3][4];
    for (int slot = 0; slot < 4; ++slot)
    {
        vec3_t position;
        angle[2] += 90.f;
        AngleMatrix(angle, matrix);
        VectorRotate(offset, matrix, position);
        VectorAdd(position, o->Position, position);
        for (int flare = 0; flare < 3; ++flare)
            CreateJoint(BITMAP_FLARE, position, position, angle, 0, o, 40, 2);
    }
    owner->ExtState = 0;
}

void EmitHelperSparks(OBJECT* o, OBJECT* owner)
{
    if (g_isCharacterBuff(owner, eBuff_Cloaking) || !SimChance(1))
        return;

    vec3_t light = {0.4f, 0.4f, 0.4f};
    for (int spark = 0; spark < 4; ++spark)
    {
        vec3_t position;
        Vector(static_cast<float>(SimRandom() % 16 - 8), static_cast<float>(SimRandom() % 16 - 8),
               static_cast<float>(SimRandom() % 16 - 8), position);
        VectorAdd(position, o->Position, position);
        CreateParticle(BITMAP_SPARK, position, o->Angle, light, 1);
    }
}
}

constexpr float HorseEffectInterval = 10 * (1000.f / 25.f);  // every 10 frames on a 25fps basis (400 ms)

void RenderDarkHorseSkill(OBJECT* o, BMD* b)
{
    if (o == NULL)
        return;
    if (b == NULL)
        return;

    // The weapon level is misused here to count how many frames have been rendered
    // for this effect...
    o->WeaponLevel++;

    if (o->LastHorseWaveEffect < WorldTime - HorseEffectInterval)
    {
        CreateEffect(BITMAP_SHOCK_WAVE, o->Position, o->Angle, o->Light);
        o->LastHorseWaveEffect = WorldTime;
    }

    if (o->AnimationFrame >= 8.f && o->AnimationFrame <= 9.5f)
    {
        if (mu::boid::SimChance(2))
        {
            float  Matrix[3][4];
            vec3_t Angle, p, Position;
            Vector(0.f, 150.f * (o->WeaponLevel / 2) * FPS_ANIMATION_FACTOR, 0.f, p);
            Vector(0.f, 0.f, (float)(mu::boid::SimRandom() % 360), Angle);
            for (int i = 0; i < 6; ++i)
            {
                Angle[2] += 60.f;
                AngleMatrix(Angle, Matrix);
                VectorRotate(p, Matrix, Position);
                VectorAdd(o->Position, Position, Position);

                CreateEffect(MODEL_GROUND_STONE + mu::boid::SimRandom() % 2, Position, o->Angle, o->Light);
            }
        }
        EarthQuake = (mu::boid::SimRandom() % 3 - 3) * 0.7f;
    }
    else if (o->WeaponLevel == (BYTE)(19.f / FPS_ANIMATION_FACTOR))
    {
        CreateEffect(MODEL_SKILL_FURY_STRIKE, o->Position, o->Angle, o->Light, 0, o, -1, 0, 2);
        o->WeaponLevel = 0;
    }
}

namespace
{
constexpr std::size_t kEarthQuakeSlotCount = 16;

struct EarthQuakeCadenceSlot
{
    const OBJECT*                        owner = nullptr;
    Core::Time::ReferenceTickAccumulator accumulator;
    BYTE                                 lastWeaponLevel = 0;
    int                                  ownerType       = -1;
    double                               lastWorldTimeMs = 0.0;
};

constexpr double kEarthQuakeSlotStaleMs = 2000.0;

std::array<EarthQuakeCadenceSlot, kEarthQuakeSlotCount> g_earthQuakeSlots{};
std::size_t                                             g_nextEarthQuakeEvictionSlot = 0;

bool IsInCharactersClientPool(const OBJECT* candidate)
{
    if (candidate == nullptr || CharactersClient == nullptr)
        return false;
    const auto baseAddr  = reinterpret_cast<std::uintptr_t>(CharactersClient);
    const auto candAddr  = reinterpret_cast<std::uintptr_t>(candidate);
    const auto objOffset = offsetof(CHARACTER, Object);
    if (candAddr < baseAddr + objOffset)
        return false;
    const std::uintptr_t rel  = candAddr - (baseAddr + objOffset);
    const std::uintptr_t span = static_cast<std::uintptr_t>(MAX_CHARACTERS_CLIENT) * sizeof(CHARACTER);
    return rel < span && (rel % sizeof(CHARACTER)) == 0;
}

bool IsEarthQuakeSlotStale(const EarthQuakeCadenceSlot& slot)
{
    if (slot.owner == nullptr)
        return false;
    if (WorldTime < slot.lastWorldTimeMs || (WorldTime - slot.lastWorldTimeMs) > kEarthQuakeSlotStaleMs)
        return true;
    return IsInCharactersClientPool(slot.owner) && !slot.owner->Live;
}

void ResetEarthQuakeSlot(EarthQuakeCadenceSlot& slot)
{
    slot.owner = nullptr;
    slot.accumulator.Reset();
    slot.lastWeaponLevel = 0;
    slot.ownerType       = -1;
    slot.lastWorldTimeMs = 0.0;
}

void ReleaseEarthQuakeSlot(const OBJECT* owner)
{
    for (auto& slot : g_earthQuakeSlots)
    {
        if (slot.owner == owner)
            ResetEarthQuakeSlot(slot);
    }
}

EarthQuakeCadenceSlot& AcquireEarthQuakeSlot(const OBJECT* owner)
{
    EarthQuakeCadenceSlot* freeSlot = nullptr;
    for (auto& slot : g_earthQuakeSlots)
    {
        if (slot.owner == owner)
        {
            if (slot.ownerType != owner->Type || IsEarthQuakeSlotStale(slot))
            {
                ResetEarthQuakeSlot(slot);
                slot.owner     = owner;
                slot.ownerType = owner->Type;
            }
            slot.lastWorldTimeMs = WorldTime;
            return slot;
        }
        if (IsEarthQuakeSlotStale(slot))
            ResetEarthQuakeSlot(slot);
        if (freeSlot == nullptr && slot.owner == nullptr)
            freeSlot = &slot;
    }

    if (freeSlot == nullptr)
    {
        freeSlot                     = &g_earthQuakeSlots[g_nextEarthQuakeEvictionSlot];
        g_nextEarthQuakeEvictionSlot = (g_nextEarthQuakeEvictionSlot + 1) % kEarthQuakeSlotCount;
        ResetEarthQuakeSlot(*freeSlot);
    }

    freeSlot->owner           = owner;
    freeSlot->ownerType       = owner->Type;
    freeSlot->lastWorldTimeMs = WorldTime;
    return *freeSlot;
}

void EmitEarthQuakeStones(OBJECT& targetObject, BYTE weaponLevelTicks)
{
    float  rotationMatrix[3][4];
    vec3_t stoneAngleDeg;
    vec3_t radialOffsetUnits;
    vec3_t stoneWorldUnits;
    const float radiusUnits = 40.f * static_cast<float>(weaponLevelTicks / 2);

    Vector(0.f, radiusUnits, 0.f, radialOffsetUnits);
    Vector(0.f, 0.f, static_cast<float>(mu::boid::SimRandom() % 360), stoneAngleDeg);
    for (int stoneIndex = 0; stoneIndex < 6; ++stoneIndex)
    {
        stoneAngleDeg[2] += 60.f;
        AngleMatrix(stoneAngleDeg, rotationMatrix);
        VectorRotate(radialOffsetUnits, rotationMatrix, stoneWorldUnits);
        VectorAdd(targetObject.Position, stoneWorldUnits, stoneWorldUnits);
        CreateEffect(MODEL_GROUND_STONE + 1, stoneWorldUnits, targetObject.Angle, targetObject.Light);
    }
}

void StepEarthQuakeTick(OBJECT* casterObject, OBJECT& targetObject, int maxSkillTicks)
{
    casterObject->WeaponLevel++;

    const int currentTick = static_cast<int>(casterObject->WeaponLevel);
    if (currentTick == maxSkillTicks - 2 || currentTick == maxSkillTicks - 1 || currentTick == maxSkillTicks)
        EmitEarthQuakeStones(targetObject, casterObject->WeaponLevel);

    if (currentTick == maxSkillTicks - 1)
    {
        EarthQuake = (mu::boid::SimRandom() % 3 - 3) * 0.7f;
        CreateEffect(MODEL_SKILL_FURY_STRIKE, targetObject.Position, targetObject.Angle, targetObject.Light, 0,
                     casterObject, -1, 0, 2);
    }

    if (currentTick > maxSkillTicks)
        casterObject->WeaponLevel = 0;
}
}  // namespace

void RenderSkillEarthQuake(CHARACTER* c, OBJECT* o, BMD* b, int iMaxSkill)
{
    if (c == NULL || o == NULL || b == NULL)
        return;
    if (!o->Live)
    {
        ReleaseEarthQuakeSlot(o);
        return;
    }
    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
        return;

    EarthQuakeCadenceSlot& slot = AcquireEarthQuakeSlot(o);
    if (o->WeaponLevel == 0 && slot.lastWeaponLevel != 0)
    {
        slot.accumulator.Reset();
        slot.lastWeaponLevel = 0;
    }

    const int referenceTickCount = slot.accumulator.Advance(FPS_ANIMATION_FACTOR);
    if (referenceTickCount <= 0)
        return;

    OBJECT& targetObject = CharactersClient[c->TargetCharacter].Object;
    for (int tickIndex = 0; tickIndex < referenceTickCount; ++tickIndex)
        StepEarthQuakeTick(o, targetObject, iMaxSkill);

    slot.lastWeaponLevel = o->WeaponLevel;
}
