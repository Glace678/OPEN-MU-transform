// 职责：验证坐骑特效防回绕、25 Hz 地震节拍与半径以及本地栈骨骼求值。
// 不变量：零热路径堆分配，不污染全局 BoneTransform[]，保留原有随机序列语义。
#include "stdafx.h"
#include "Engine/AI/GOBoidInternal.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Effects/EffectLimits.h"
#include "Render/Effects/EffectPreferences.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "World/MapInfra/MapManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

std::size_t BoidCountedAllocations();
void        BoidBeginAllocationCount();
void        BoidEndAllocationCount();

extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    static SEASON3B::CNewUIOptionWindow optionWindow;
    optionWindow.SetRenderAllEffects(true);
    return &optionWindow;
}

namespace
{
constexpr int   kSyntheticBoneCount      = 45;
constexpr int   kSyntheticActionCount    = 4;
constexpr float kSentinelTranslationX    = 9999.f;
constexpr float kSentinelTranslationY    = -8888.f;
constexpr float kSentinelTranslationZ    = 7777.f;
constexpr float kMountWorldOriginX       = 1200.f;
constexpr float kMountWorldOriginY       = 2400.f;
constexpr float kMountWorldOriginZ       = 150.f;
constexpr float kBoneLocalTranslationX   = 10.f;
constexpr float kBoneLocalTranslationY   = 20.f;
constexpr float kBoneLocalTranslationZ   = 30.f;

struct SyntheticMountRig
{
    BMD                                                     model;
    std::array<Bone_t, kSyntheticBoneCount>                 bones{};
    std::array<Action_t, kSyntheticActionCount>             actions{};
    std::array<BoneMatrix_t, kSyntheticBoneCount * kSyntheticActionCount> matrices{};
    vec3_t                                                  bonePosition{
        kBoneLocalTranslationX, kBoneLocalTranslationY, kBoneLocalTranslationZ};
    vec3_t                                                  boneRotation{0.f, 0.f, 0.f};
    vec4_t                                                  boneQuaternion{0.f, 0.f, 0.f, 1.f};

    SyntheticMountRig()
    {
        model.NumBones   = kSyntheticBoneCount;
        model.NumActions = kSyntheticActionCount;
        model.Bones      = bones.data();
        model.Actions    = actions.data();

        for (int actionIndex = 0; actionIndex < kSyntheticActionCount; ++actionIndex)
        {
            actions[actionIndex].Loop             = true;
            actions[actionIndex].PlaySpeed        = 1.f;
            actions[actionIndex].NumAnimationKeys = 1;
            actions[actionIndex].LockPositions    = false;
            actions[actionIndex].Positions        = nullptr;
        }

        for (int boneIndex = 0; boneIndex < kSyntheticBoneCount; ++boneIndex)
        {
            bones[boneIndex].Parent       = -1;
            bones[boneIndex].Dummy        = 0;
            bones[boneIndex].BoneMatrixes = &matrices[boneIndex * kSyntheticActionCount];
            for (int actionIndex = 0; actionIndex < kSyntheticActionCount; ++actionIndex)
            {
                auto& entry      = matrices[boneIndex * kSyntheticActionCount + actionIndex];
                entry.Position   = &bonePosition;
                entry.Rotation   = &boneRotation;
                entry.Quaternion = &boneQuaternion;
            }
        }
    }

    ~SyntheticMountRig()
    {
        model.Bones   = nullptr;
        model.Actions = nullptr;
    }
};

void ClearEffectAndParticlePools()
{
    DeleteEffect(MODEL_GROUND_STONE);
    DeleteEffect(MODEL_GROUND_STONE + 1);
    DeleteEffect(MODEL_SKILL_FURY_STRIKE);
    DeleteEffect(BITMAP_SHOCK_WAVE);
    for (int slotIndex = 0; slotIndex < MAX_EFFECTS; ++slotIndex)
        Effects[slotIndex].Live = false;
    for (int slotIndex = 0; slotIndex < MAX_PARTICLES; ++slotIndex)
        Particles[slotIndex].Live = false;
}

float HorizontalDistanceUnits(const vec3_t firstPosUnits, const vec3_t secondPosUnits)
{
    const float deltaXUnits = firstPosUnits[0] - secondPosUnits[0];
    const float deltaYUnits = firstPosUnits[1] - secondPosUnits[1];
    return std::sqrt(deltaXUnits * deltaXUnits + deltaYUnits * deltaYUnits);
}

void FillSentinelGlobalBones(vec34_t (&expectedGlobalBones)[MAX_BONES])
{
    for (int boneIndex = 0; boneIndex < MAX_BONES; ++boneIndex)
    {
        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 4; ++col)
                BoneTransform[boneIndex][row][col] = (row == col) ? 1.f : 0.f;
        }
        BoneTransform[boneIndex][0][3] = kSentinelTranslationX;
        BoneTransform[boneIndex][1][3] = kSentinelTranslationY;
        BoneTransform[boneIndex][2][3] = kSentinelTranslationZ;
    }
    std::memcpy(expectedGlobalBones, BoneTransform, sizeof(expectedGlobalBones));
}

bool VerifyDarkHorseNoWraparound(BMD& mountModel)
{
    ClearEffectAndParticlePools();
    FPS_ANIMATION_FACTOR = 1.0f;
    WorldTime            = 1000.0;

    OBJECT mountObject{};
    mountObject.Initialize();
    mountObject.Live                = true;
    mountObject.LastHorseWaveEffect = 1000.0;
    Vector(kMountWorldOriginX, kMountWorldOriginY, kMountWorldOriginZ, mountObject.Position);
    Vector(1.f, 1.f, 1.f, mountObject.Light);

    mountObject.AnimationFrame = 1.0f;
    for (int tickIndex = 0; tickIndex < 19; ++tickIndex)
        RenderDarkHorseSkill(&mountObject, &mountModel);

    if (mountObject.WeaponLevel != 0)
    {
        std::fprintf(stderr, "FAIL: DarkHorse WeaponLevel=%u after reset (expected 0)\n", mountObject.WeaponLevel);
        return false;
    }

    mountObject.AnimationFrame = 8.5f;
    float maxStoneRadiusUnits  = 0.f;
    for (int tickIndex = 0; tickIndex < 18; ++tickIndex)
    {
        ClearEffectAndParticlePools();
        RenderDarkHorseSkill(&mountObject, &mountModel);
        if (mountObject.WeaponLevel > 18)
            return false;

        for (int slotIndex = 0; slotIndex < MAX_EFFECTS; ++slotIndex)
        {
            const OBJECT& effect = Effects[slotIndex];
            if (!effect.Live)
                continue;
            if (effect.Type == MODEL_GROUND_STONE || effect.Type == MODEL_GROUND_STONE + 1)
                maxStoneRadiusUnits =
                    std::max(maxStoneRadiusUnits, HorizontalDistanceUnits(effect.Position, mountObject.Position));
        }
    }

    if (maxStoneRadiusUnits > 1350.5f)
    {
        std::fprintf(stderr, "FAIL: DarkHorse max stone radius=%.2f (expected <= 1350.0)\n", maxStoneRadiusUnits);
        return false;
    }
    return true;
}

bool RunEarthQuakeAtRate(int frameRateHz, BMD& model, int& outStrikeCount, float& outMinStoneRadiusUnits)
{
    constexpr int maxSkillTicks = 12;
    FPS_ANIMATION_FACTOR        = 25.0f / static_cast<float>(frameRateHz);

    CHARACTER& caster = CharactersClient[1];
    caster.Key        = 1;
    caster.Object.Initialize();
    caster.Object.Live     = true;
    caster.TargetCharacter = 0;

    CharactersClient[0].Key = 0;
    CharactersClient[0].Object.Initialize();
    CharactersClient[0].Object.Live = true;
    Vector(3000.f, 3000.f, 100.f, CharactersClient[0].Object.Position);
    Vector(1.f, 1.f, 1.f, CharactersClient[0].Object.Light);

    outStrikeCount         = 0;
    outMinStoneRadiusUnits = 1.0e9f;

    BoidBeginAllocationCount();
    const int totalFrames = frameRateHz * 2;
    for (int frameIndex = 0; frameIndex < totalFrames; ++frameIndex)
    {
        ClearEffectAndParticlePools();
        RenderSkillEarthQuake(&caster, &caster.Object, &model, maxSkillTicks);

        for (int slotIndex = 0; slotIndex < MAX_EFFECTS; ++slotIndex)
        {
            const OBJECT& effect = Effects[slotIndex];
            if (!effect.Live)
                continue;
            if (effect.Type == MODEL_SKILL_FURY_STRIKE)
                ++outStrikeCount;
            if (effect.Type == MODEL_GROUND_STONE + 1)
            {
                const float radiusUnits =
                    HorizontalDistanceUnits(effect.Position, CharactersClient[0].Object.Position);
                outMinStoneRadiusUnits = std::min(outMinStoneRadiusUnits, radiusUnits);
            }
        }
    }
    BoidEndAllocationCount();

    caster.Object.Live = false;
    RenderSkillEarthQuake(&caster, &caster.Object, &model, maxSkillTicks);
    return BoidCountedAllocations() == 0;
}

bool VerifyEarthQuakeCadenceAndRadius(BMD& model)
{
    for (int frameRateHz : {25, 60, 120, 240})
    {
        int   strikeCount         = 0;
        float minStoneRadiusUnits = 0.f;
        if (!RunEarthQuakeAtRate(frameRateHz, model, strikeCount, minStoneRadiusUnits))
        {
            std::fprintf(stderr, "FAIL: EarthQuake allocated heap memory at %d Hz\n", frameRateHz);
            return false;
        }
        if (strikeCount != 4 || std::abs(minStoneRadiusUnits - 200.0f) > 0.5f)
        {
            std::fprintf(stderr, "FAIL: EarthQuake %d Hz strikes=%d minRadius=%.2f\n", frameRateHz, strikeCount,
                         minStoneRadiusUnits);
            return false;
        }
    }
    return true;
}

bool VerifyLocalMountBoneEvaluation(SyntheticMountRig& rig)
{
    vec34_t expectedGlobalBones[MAX_BONES];
    FillSentinelGlobalBones(expectedGlobalBones);

    gMapManager.WorldActive = WD_10HEAVEN;
    FPS_ANIMATION_FACTOR    = 1.0f;
    WorldTime               = 2000.0;

    OBJECT ownerObject{};
    ownerObject.Initialize();
    ownerObject.Live = true;

    OBJECT mountObject{};
    mountObject.Initialize();
    mountObject.Live                = true;
    mountObject.Scale               = 1.0f;
    mountObject.CurrentAction       = 3;
    mountObject.AnimationFrame      = 1.1f;
    mountObject.LastHorseWaveEffect = 2000.0;
    Vector(kMountWorldOriginX, kMountWorldOriginY, kMountWorldOriginZ, mountObject.Position);
    Vector(0.f, 0.f, 0.f, mountObject.Angle);
    Vector(0.f, 0.f, 0.f, mountObject.HeadAngle);
    Vector(1.f, 1.f, 1.f, mountObject.Light);

    ClearEffectAndParticlePools();
    BoidBeginAllocationCount();
    mu::boid::EmitHorseFeet(&mountObject, &ownerObject, &rig.model);
    mu::boid::EmitFenrirFeet(&mountObject, &ownerObject, &rig.model);
    for (int breathAttempt = 0; breathAttempt < 12; ++breathAttempt)
        mu::boid::EmitHorseBreath(&mountObject, &ownerObject, &rig.model);
    mu::boid::EmitHorseAttack(&mountObject, &rig.model);
    BoidEndAllocationCount();

    if (BoidCountedAllocations() != 0)
    {
        std::fprintf(stderr, "FAIL: Mount emitters allocated %zu times\n", BoidCountedAllocations());
        return false;
    }
    if (std::memcmp(expectedGlobalBones, BoneTransform, sizeof(expectedGlobalBones)) != 0)
    {
        std::fprintf(stderr, "FAIL: Global BoneTransform[] was mutated by mount emitters\n");
        return false;
    }

    bool sawLocalWaveEffect = false;
    for (int slotIndex = 0; slotIndex < MAX_EFFECTS; ++slotIndex)
    {
        const OBJECT& effect = Effects[slotIndex];
        if (!effect.Live || effect.Type != BITMAP_SHOCK_WAVE)
            continue;
        const float distanceFromMountUnits = HorizontalDistanceUnits(effect.Position, mountObject.Position);
        if (distanceFromMountUnits > 500.f)
        {
            std::fprintf(stderr, "FAIL: Shock wave spawned %.1f units from mount\n", distanceFromMountUnits);
            return false;
        }
        sawLocalWaveEffect = true;
    }

    BMD emptyModel{};
    emptyModel.NumBones = 0;
    ClearEffectAndParticlePools();
    mu::boid::EmitHorseFeet(&mountObject, &ownerObject, &emptyModel);
    mu::boid::EmitHorseBreath(&mountObject, &ownerObject, &emptyModel);
    return sawLocalWaveEffect;
}
}  // namespace

int main()
{
    auto modelPool        = std::make_unique<BMD[]>(MAX_MODELS);
    auto characterPool    = std::make_unique<CHARACTER[]>(MAX_CHARACTERS_CLIENT);
    auto heroCharacter    = std::make_unique<CHARACTER>();
    auto characterMachine = std::make_unique<CHARACTER_MACHINE>();
    std::memset(characterMachine.get(), 0, sizeof(CHARACTER_MACHINE));

    Models           = modelPool.get();
    CharactersClient = characterPool.get();
    Hero             = heroCharacter.get();
    CharacterMachine = characterMachine.get();
    Hero->Object.Initialize();
    Hero->Object.Live = true;

    // Warm up lazy CNewUISystem / CNewUIOptionWindow singletons outside allocation-counted regions.
    (void)Render::Effects::EffectsEnabled();

    SyntheticMountRig rig;
    const bool        passed = VerifyDarkHorseNoWraparound(rig.model) && VerifyEarthQuakeCadenceAndRadius(rig.model) &&
                        VerifyLocalMountBoneEvaluation(rig);

    Models           = nullptr;
    CharactersClient = nullptr;
    Hero             = nullptr;
    CharacterMachine = nullptr;
    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
