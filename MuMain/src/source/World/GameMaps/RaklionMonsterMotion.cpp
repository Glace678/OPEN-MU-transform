// Purpose: Raklion monster simulation hooks.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Raklion map handler, monster models and the map clock.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Models/BoneManager.h"
#include "Render/Terrain/ZzzLodTerrain.h"

#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"

using namespace SEASON4A;

extern int g_iLimitAttackTime;
extern float IntensityTransform[MAX_MESH][MAX_VERTICES];

namespace
{
void MoveIceWalkerVisual(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_ATTACK2)
    {
        if (o->AnimationFrame > 4.4f && o->AnimationFrame < 4.7f)
        {
            vec3_t basisPos, worldPos;
            b->TransformByObjectBone(basisPos, o, 8);
            VectorCopy(basisPos, worldPos);
            CreateEffect(MODEL_STREAMOFICEBREATH, worldPos, o->Angle, o->Light, 0, 0, -1, 0, 0, 0, 0.2f, -1);
        }
    }
    else if (o->CurrentAction == MONSTER01_DIE)
    {
        vec3_t      bonePos;
        const float scale = 3.5f;
        Vector(1.f, 1.f, 1.f, o->Light);
        b->TransformByObjectBone(bonePos, o, 6);
        CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, o->Light, 3, scale);
        b->TransformByObjectBone(bonePos, o, 79);
        CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, o->Light, 53, scale);
    }
}

void EmitMammothGroundSlam(OBJECT* o, BMD* b, float actionSpeed)
{
    if (o->AnimationFrame < 8.0f || o->AnimationFrame >= (8.0f + actionSpeed))
        return;

    vec3_t endPos, endRelative, light;
    Vector(0.0f, 0.0f, 0.0f, endRelative);
    b->TransformPosition(o->BoneTransform[28], endRelative, endPos, true);

    Vector(0.7f, 0.7f, 1.f, light);
    CreateParticle(BITMAP_CLUD64, endPos, o->Angle, light, 7, 2.0f);
    CreateParticle(BITMAP_CLUD64, endPos, o->Angle, light, 7, 2.0f);

    Vector(0.9f, 0.9f, 0.9f, light);
    CreateEffect(BITMAP_SHOCK_WAVE, endPos, o->Angle, light, 8);
    CreateEffect(BITMAP_SHOCK_WAVE, endPos, o->Angle, light, 13);
    CreateEffect(BITMAP_SHOCK_WAVE, endPos, o->Angle, light, 13);

    for (int i = 0; i < 60; i++)
    {
        Vector(0.4f, 0.8f, 0.9f, light);
        CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, endPos, o->Angle, light, 0);
    }
}

void EmitMammothDeathSmoke(OBJECT* o)
{
    vec3_t      bonePos, localOrigin;
    const float scale = 3.5f;
    Vector(0.f, 0.f, 0.f, localOrigin);
    Vector(1.f, 1.f, 1.f, o->Light);

    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL", localOrigin, bonePos);
    CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, o->Light, 53, scale);
    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL_1", localOrigin, bonePos);
    CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, o->Light, 3, scale);
    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL_2", localOrigin, bonePos);
    CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, o->Light, 53, scale);
    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_1", localOrigin, bonePos);
    CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, o->Light, 3, scale);
    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_2", localOrigin, bonePos);
    CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, o->Light, 53, scale);
    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_3", localOrigin, bonePos);
    CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, o->Light, 3, scale);
}

void MoveMammothVisual(OBJECT* o, BMD* b)
{
    const float actionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
    if (o->CurrentAction == MONSTER01_ATTACK2)
    {
        EmitMammothGroundSlam(o, b, actionSpeed);
    }
    else if (o->CurrentAction == MONSTER01_DIE)
    {
        EmitMammothDeathSmoke(o);
    }
}

void EmitCoolutinBreathAttack(OBJECT* o)
{
    if (o->AnimationFrame < 1.7f || o->AnimationFrame > 2.0f)
        return;
    if (o->CurrentAction != MONSTER01_ATTACK1 && o->CurrentAction != MONSTER01_ATTACK2)
        return;

    vec3_t light, mouthPos;
    BMD*   model = &Models[o->Type];
    if (o->CurrentAction == MONSTER01_ATTACK1)
    {
        Vector(0.4f, 0.6f, 1.0f, light);
    }
    else
    {
        Vector(0.0f, 0.9f, 0.1f, light);
    }
    model->TransformByObjectBone(mouthPos, o, 19);
    CreateEffect(MODEL_1_STREAMBREATHFIRE, mouthPos, o->Angle, light, 0, 0, -1, 0, 0, 0, 1.0f, -1);
}

void EmitBoneWaterfallBurst(OBJECT* o, BMD* b)
{
    if (rand() % 3 == 0)
        return;

    vec3_t bonePos, light;
    for (int i = 0; i < b->NumBones; ++i)
    {
        b->TransformByObjectBone(bonePos, o, i);
        if (rand_fps_check(5))
        {
            Vector(0.0f, 1.f, 0.2f, light);
            CreateParticle(BITMAP_WATERFALL_5, bonePos, o->Angle, light, 8, 2.0f);
        }
        if (rand_fps_check(5))
        {
            Vector(0.1f, 1.f, 0.1f, light);
            CreateParticle(BITMAP_WATERFALL_3, bonePos, o->Angle, light, 8, 2.5f);
        }
    }
}

void EmitCoolutinDeathCloud(OBJECT* o)
{
    if (!rand_fps_check(3))
        return;

    vec3_t pos, light;
    VectorCopy(o->Position, pos);
    pos[0] += static_cast<float>(rand() % 200 - 100);
    pos[1] += static_cast<float>(rand() % 200 - 100);
    Vector(1.0f, 1.f, 1.f, light);
    CreateParticle(BITMAP_SMOKE, pos, o->Angle, light, 1, 0.5f);
    CreateParticle(BITMAP_SMOKE, pos, o->Angle, light, 24, 1.25f);

    VectorCopy(o->Position, pos);
    pos[0] += static_cast<float>(rand() % 250 - 125);
    pos[1] += static_cast<float>(rand() % 250 - 125);
    Vector(0.1f, 1.0f, 0.1f, light);
    CreateEffect(BITMAP_CLOUD, pos, o->Angle, light, 0, NULL, -1, 0, 0, 0, 1.0f);

    Vector(1.0f, 1.0f, 1.0f, light);
    pos[2] += 50.f;
    CreateParticle(BITMAP_SPARK + 1, pos, o->Angle, light, 5, 0.75f);
}

void MoveCoolutinVisual(OBJECT* o, BMD* b)
{
    EmitCoolutinBreathAttack(o);

    if (o->AnimationFrame <= 8.0f && o->CurrentAction == MONSTER01_DIE)
    {
        EmitBoneWaterfallBurst(o, b);
        EmitCoolutinDeathCloud(o);
    }
}

void EmitSelupanIceRainAttack(OBJECT* o)
{
    if (o->AnimationFrame < 3.7f || o->AnimationFrame > 4.f)
        return;

    vec3_t light, pos;
    Vector(0.2f, 0.4f, 1.f, light);
    VectorCopy(o->Position, pos);
    pos[1] += 30.f;
    CreateEffect(MODEL_RAKLION_BOSS_MAGIC, pos, o->Angle, light, 0, o, -1, 0, 0, 0, 1.5f);

    Vector(0.2f, 0.4f, 1.f, light);
    for (int i = 0; i < 20; ++i)
    {
        pos[0]            = Hero->Object.Position[0] + static_cast<float>(rand() % 20 - 10) * 80.0f + 500.0f;
        pos[1]            = Hero->Object.Position[1] + static_cast<float>(rand() % 20 - 10) * 80.0f + 200.0f;
        pos[2]            = Hero->Object.Position[2] + 300.0f + static_cast<float>(rand() % 10) * 100.0f;
        const float scale = 1.0f + (rand() % 10) / 5.0f;
        int         index = MODEL_EFFECT_BROKEN_ICE1;
        if (rand_fps_check(2))
            index = MODEL_EFFECT_BROKEN_ICE3;
        CreateEffect(index, pos, o->Angle, light, 1, NULL, -1, 0, 0, 0, scale);
    }
}

void EmitSelupanPoisonWaveAttack(OBJECT* o, BMD* b)
{
    vec3_t light, pos, angleVec;
    Vector(0.0f, 0.9f, 0.1f, light);
    b->TransformByObjectBone(pos, o, 0);
    CreateParticle(BITMAP_WATERFALL_3, pos, o->Angle, light, 11, 2.f);
    CreateParticle(BITMAP_SMOKE, pos, o->Angle, light, 52, 2.f);

    if (o->AnimationFrame < 6.8f || o->AnimationFrame > 7.f)
        return;

    float  matrix[3][4];
    vec3_t direction, rotatedDirection;
    VectorCopy(o->Position, pos);
    pos[2] += 100.f;
    for (int i = 0; i < 5; ++i)
    {
        Vector(0.f, 20.f, 0.f, direction);
        const float yawAngle = o->Angle[2] + 150.f + i * 20.f;
        Vector(0.f, 0.f, yawAngle, angleVec);
        AngleMatrix(angleVec, matrix);
        VectorRotate(direction, matrix, rotatedDirection);
        CreateEffect(MODEL_MOONHARVEST_MOON, pos, rotatedDirection, light, 1, NULL, -1, 0, 0, 0, 0.4f);
    }
}

void EmitSelupanFrostCrackRing(OBJECT* o)
{
    vec3_t light, localOffset, angleVec, worldPos;
    float  matrix[3][4];

    Vector(0.3f, 0.5f, 1.f, light);
    CreateEffect(BITMAP_DAMAGE_01_MONO, o->Position, o->Angle, light, 0);

    for (int i = 0; i < 3; ++i)
    {
        Vector(0.f, 200.f, 0.f, localOffset);
        Vector(0.f, 0.f, i * 120.f, angleVec);
        AngleMatrix(angleVec, matrix);
        VectorRotate(localOffset, matrix, worldPos);
        VectorAdd(worldPos, o->Position, worldPos);
        CreateEffect(BITMAP_FIRE_HIK2_MONO, worldPos, o->Angle, light, 0, o);
    }

    Vector(0.0f, 0.0f, 1.f, light);
    CreateEffect(BITMAP_FIRE_HIK2_MONO, o->Position, o->Angle, light, 1, o);

    Vector(0.1f, 0.2f, 1.f, light);
    CreateEffect(MODEL_RAKLION_BOSS_CRACKEFFECT, o->Position, o->Angle, light, 0, o, -1, 0, 0, 0, 2.f);
}

void EmitSelupanAppearFallingDebris(OBJECT* o)
{
    vec3_t light, pos;
    Vector(0.3f, 0.5f, 1.f, light);

    VectorCopy(o->Position, pos);
    pos[0] += (rand() % 2000 - 1000.f);
    pos[1] += (rand() % 2000 - 1000.f);
    pos[2]      = 500.f + rand() % 100;
    float scale = 2.0f + (rand() % 20) / 5.0f;
    CreateEffect(MODEL_EFFECT_BROKEN_ICE1, pos, o->Angle, light, 2, NULL, -1, 0, 0, 0, scale);

    VectorCopy(o->Position, pos);
    pos[0] += (rand() % 2000 - 1000.f);
    pos[1] += (rand() % 2000 - 1000.f);
    pos[2] = 500.f + rand() % 100;
    scale  = 0.5f + (rand() % 10) / 5.0f;
    CreateEffect(MODEL_EFFECT_BROKEN_ICE3, pos, o->Angle, light, 2, NULL, -1, 0, 0, 0, scale);

    VectorCopy(o->Position, pos);
    pos[0] += (rand() % 2000 - 1000.f);
    pos[1] += (rand() % 2000 - 1000.f);
    pos[2] = 500.f + rand() % 100;
    Vector(1.f, 0.8f, 0.8f, light);
    scale = 0.05f + (rand() % 10) / 20.0f;
    CreateEffect(MODEL_FALL_STONE_EFFECT, pos, o->Angle, light, 2, NULL, -1, 0, 0, 0, scale);

    Vector(0.7f, 0.7f, 0.8f, light);
    pos[0] += static_cast<float>(rand() % 80 - 40);
    pos[1] += static_cast<float>(rand() % 80 - 40);
    CreateParticle(BITMAP_WATERFALL_3 + (rand() % 2), pos, o->Angle, light, 2);
}

void MoveSelupanAppearVisual(OBJECT* o)
{
    if (o->AnimationFrame <= 3.f)
        EmitSelupanAppearFallingDebris(o);

    if (o->AnimationFrame >= 5.f && o->AnimationFrame <= 7.f)
    {
        EarthQuake = static_cast<float>(rand() % 4 - 2) * 1.0f;
        if (o->AnimationFrame >= 5.6f && o->AnimationFrame <= 6.1f)
        {
            EmitSelupanFrostCrackRing(o);
            PlayBuffer(SOUND_KANTURU_3RD_MAYAHAND_ATTACK2);
        }
    }
    else
    {
        EarthQuake = 0.f;
    }
}

void EmitSelupanDeathCloud(OBJECT* o)
{
    if (!rand_fps_check(3))
        return;

    vec3_t pos, light;
    VectorCopy(o->Position, pos);
    pos[0] += static_cast<float>(rand() % 400 - 200);
    pos[1] += static_cast<float>(rand() % 400 - 200);
    Vector(1.0f, 1.f, 1.f, light);
    CreateParticle(BITMAP_SMOKE, pos, o->Angle, light, 1, 1.f);
    CreateParticle(BITMAP_SMOKE, pos, o->Angle, light, 24, 2.5f);

    VectorCopy(o->Position, pos);
    pos[0] += static_cast<float>(rand() % 500 - 250);
    pos[1] += static_cast<float>(rand() % 500 - 250);
    Vector(0.1f, 1.0f, 0.1f, light);
    CreateEffect(BITMAP_CLOUD, pos, o->Angle, light, 0, NULL, -1, 0, 0, 0, 2.0f);

    Vector(1.0f, 1.0f, 1.0f, light);
    pos[2] += 50.f;
    CreateParticle(BITMAP_SPARK + 1, pos, o->Angle, light, 5, 1.5f);
}

float ComputeSelupanRageSmokeScale(BYTE detailState)
{
    if (detailState == CGM_Raklion::BATTLE_OF_SELUPAN_PATTERN_3 ||
        detailState == CGM_Raklion::BATTLE_OF_SELUPAN_PATTERN_4)
    {
        return 0.5f;
    }
    if (detailState == CGM_Raklion::BATTLE_OF_SELUPAN_PATTERN_6 ||
        detailState == CGM_Raklion::BATTLE_OF_SELUPAN_PATTERN_7)
    {
        return 1.5f;
    }
    return 1.0f;
}

void EmitSelupanPatternRageSmoke(OBJECT* o, BMD* b, BYTE detailState)
{
    if (detailState < CGM_Raklion::BATTLE_OF_SELUPAN_PATTERN_3 ||
        detailState > CGM_Raklion::BATTLE_OF_SELUPAN_PATTERN_7)
    {
        return;
    }

    const float scale = ComputeSelupanRageSmokeScale(detailState);
    if (!rand_fps_check(2))
        return;

    vec3_t light, posLeft, posRight;
    Vector(1.0f, 0.1f, 0.1f, light);

    b->TransformByObjectBone(posLeft, o, 34);
    CreateParticle(BITMAP_SMOKE, posLeft, o->Angle, light, 50, scale);
    CreateParticle(BITMAP_SMOKELINE1 + rand() % 3, posLeft, o->Angle, light, 0, scale);

    b->TransformByObjectBone(posRight, o, 52);
    CreateParticle(BITMAP_SMOKE, posRight, o->Angle, light, 50, scale);
    CreateParticle(BITMAP_SMOKELINE1 + rand() % 3, posRight, o->Angle, light, 0, scale);

    if (detailState == CGM_Raklion::BATTLE_OF_SELUPAN_PATTERN_6 ||
        detailState == CGM_Raklion::BATTLE_OF_SELUPAN_PATTERN_7)
    {
        CreateParticle(BITMAP_FIRE_HIK1_MONO, posLeft, o->Angle, light, 0, o->Scale);
        CreateParticle(BITMAP_FIRE_HIK1_MONO, posRight, o->Angle, light, 0, o->Scale);
    }
}

void MoveSelupanVisual(OBJECT* o, BMD* b, BYTE detailState)
{
    if (o->CurrentAction == MONSTER01_ATTACK1)
    {
        EmitSelupanIceRainAttack(o);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK2)
    {
        EmitSelupanPoisonWaveAttack(o, b);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK3)
    {
        if (o->AnimationFrame >= 6.6f && o->AnimationFrame <= 7.f)
            EmitSelupanFrostCrackRing(o);
    }
    else if (o->CurrentAction == MONSTER01_APEAR)
    {
        MoveSelupanAppearVisual(o);
    }
    else if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame <= 8.f)
    {
        EmitBoneWaterfallBurst(o, b);
        EmitSelupanDeathCloud(o);
    }

    EmitSelupanPatternRageSmoke(o, b, detailState);
}

void MoveSpiderEggsDeathVisual(OBJECT* o)
{
    if (o->CurrentAction != MONSTER01_DIE || o->AnimationFrame > 12.f)
        return;

    vec3_t pos, light;
    VectorCopy(o->Position, pos);
    pos[0] += 100.f;
    pos[0] += rand() % 60 - 30.f;
    pos[1] += rand() % 60 - 30.f;
    pos[2] += rand() % 20 - 10.f;
    Vector(0.2f, 0.4f, 1.0f, light);
    CreateParticle(BITMAP_SMOKE, pos, o->Angle, light, 11, 1.2f);

    if (rand_fps_check(2))
    {
        VectorCopy(o->Position, pos);
        pos[0] += static_cast<float>(rand() % 200 - 100);
        pos[1] += static_cast<float>(rand() % 200 - 100);
        Vector(0.2f, 0.4f, 1.0f, light);
        CreateEffect(BITMAP_CLOUD, pos, o->Angle, light, 0, NULL, -1, 0, 0, 0, 1.0f);
    }
}
}  // namespace

bool CGM_Raklion::MoveMonsterVisual(OBJECT* o, BMD* b)
{
    if (IsIceCity() == false)
        return false;

    switch (o->Type)
    {
        case MODEL_ICE_WALKER:
            MoveIceWalkerVisual(o, b);
            break;
        case MODEL_GIANT_MAMMOTH:
        case MODEL_DARK_MAMMOTH:
            MoveMammothVisual(o, b);
            break;
        case MODEL_COOLUTIN:
        case MODEL_DARK_COOLUTIN:
            MoveCoolutinVisual(o, b);
            break;
        case MODEL_SELUPAN:
            MoveSelupanVisual(o, b, m_byDetailState);
            break;
        case MODEL_SPIDER_EGGS_1:
        case MODEL_SPIDER_EGGS_2:
        case MODEL_SPIDER_EGGS_3:
            MoveSpiderEggsDeathVisual(o);
            break;
        default:
            break;
    }

    return false;
}
