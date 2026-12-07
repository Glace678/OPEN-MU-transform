// Purpose: Kalima creature mesh and visual passes.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kalima map hooks, creature models and water state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Core/Time/FrameScaling.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Terrain/CSWaterTerrain.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Camera/CameraProjection.h"
#include "I18N/All.h"
#include "World/GameMaps/HellasRuntime.h"

using hellas::detail::runtime;

namespace
{
void RenderDeathAngelAliveVisual(OBJECT* o, BMD* b)
{
    vec3_t offset = {0.0f, 0.0f, 0.0f};
    vec3_t position;
    vec3_t light;

    float luminosity = 0.0f;
    for (int i = 0; i < 5; ++i)
    {
        luminosity += 1 / 4.0f;
        Vector(luminosity * 0.1f, luminosity * 0.4f, luminosity, light);
        float spriteScale = 1.5f - (0.2f * i);

        b->TransformPosition(o->BoneTransform[i + 74], offset, position, true);
        CreateSprite(BITMAP_LIGHT, position, spriteScale, light, o, WorldTime);
        CreateSprite(BITMAP_LIGHT, position, spriteScale, light, o, WorldTime);
        if (rand_fps_check(2))
        {
            CreateParticle(BITMAP_BUBBLE, position, o->Angle, light, 1);
        }

        b->TransformPosition(o->BoneTransform[i + 62], offset, position, true);
        CreateSprite(BITMAP_LIGHT, position, spriteScale, light, o, WorldTime);
        CreateSprite(BITMAP_LIGHT, position, spriteScale, light, o, WorldTime);
        if (rand_fps_check(2))
        {
            CreateParticle(BITMAP_BUBBLE, position, o->Angle, light, 1);
        }
    }

    Vector(2.0f, 2.0f, 0.0f, offset);
    Vector(o->BlendMeshLight, o->BlendMeshLight, o->BlendMeshLight, light);
    b->TransformPosition(o->BoneTransform[8], offset, position, true);
    CreateSprite(BITMAP_ENERGY, position, 0.2f, light, o, 0.0f);
    Vector(o->BlendMeshLight * 0.1f, o->BlendMeshLight * 0.1f, o->BlendMeshLight, light);
    CreateSprite(BITMAP_SHINY + 1, position, 1.0f, light, o, 0.0f);

    Vector(0.0f, 0.0f, 0.0f, offset);
    b->TransformPosition(o->BoneTransform[22], offset, position, true);
    CreateSprite(BITMAP_ENERGY, position, 0.2f, light, o, 0.0f);
    CreateSprite(BITMAP_SHINY + 1, position, 1.0f, light, o, 0.0f);

    b->TransformPosition(o->BoneTransform[15], offset, position, true);
    CreateSprite(BITMAP_ENERGY, position, 0.2f, light, o, 0.0f);
    CreateSprite(BITMAP_SHINY + 1, position, 1.0f, light, o, 0.0f);
}

void RenderDeathAngelVisual(OBJECT* o, BMD* b)
{
    if (o->CurrentAction != MONSTER01_DIE)
    {
        RenderDeathAngelAliveVisual(o, b);
    }

    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t position;
    vec3_t light;
    float luminosity = sinf(WorldTime * 0.001f) * 0.2f + 0.4f;
    for (int i = 0; i < 5; ++i)
    {
        Vector(luminosity * 0.1f, luminosity * 0.4f, luminosity, light);
        b->TransformPosition(o->BoneTransform[i + 51], zeroOffset, position, true);
        CreateSprite(BITMAP_LIGHT, position, 2.0f, light, o, WorldTime);

        b->TransformPosition(o->BoneTransform[i + 29], zeroOffset, position, true);
        CreateSprite(BITMAP_LIGHT, position, 1.5f, light, o, WorldTime);
    }
}

float ComputeKundunShockRoarScale(OBJECT* o)
{
    if (o->AnimationFrame > 10.0f && o->PKKey > 10)
    {
        o->PKKey -= 1;
    }
    else if (o->AnimationFrame > 4.0f)
    {
        o->PKKey += 1;
    }
    else
    {
        o->PKKey = 10;
    }

    float roarScale = o->PKKey * 0.15f;
    bool inFirstPulse = o->AnimationFrame > 4.0f && o->AnimationFrame < 6.0f;
    bool inSecondPulse = o->AnimationFrame > 8.0f && o->AnimationFrame < 10.0f;
    if (inFirstPulse || inSecondPulse)
    {
        float midpoint = 5.0f;
        if (inSecondPulse)
        {
            midpoint = 9.0f;
        }
        if (o->AnimationFrame < midpoint)
        {
            o->Skill += 3;
        }
        else if (o->Skill > 3)
        {
            o->Skill -= 3;
        }
        roarScale += o->Skill * 0.15f;
    }
    else
    {
        o->Skill = 0;
    }
    return roarScale;
}

void RenderKundunEyesAndMouthVisual(OBJECT* o, BMD* b)
{
    float luminosity = static_cast<float>(sin(WorldTime * 0.003f)) * 0.2f + 0.8f;
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t eyeLight = {luminosity, 0.0f, 0.0f};
    vec3_t position;

    b->TransformPosition(o->BoneTransform[8], zeroOffset, position, true);
    CreateSprite(BITMAP_ENERGY, position, 0.4f, eyeLight, o, 0.0f);
    b->TransformPosition(o->BoneTransform[9], zeroOffset, position, true);
    CreateSprite(BITMAP_ENERGY, position, 0.4f, eyeLight, o, 0.0f);

    vec3_t whiteLight = {1.0f, 1.0f, 1.0f};
    b->TransformPosition(o->BoneTransform[100], zeroOffset, position, true);

    float baseFlareScale = 1.2f + (sinf(WorldTime * 0.001f) * 0.3f);
    float roarScale = 1.0f;
    if (o->CurrentAction == MONSTER01_SHOCK)
    {
        roarScale = ComputeKundunShockRoarScale(o);
        CreateSprite(BITMAP_FLARE_BLUE, position, baseFlareScale, whiteLight, o, 0.0f);
        CreateSprite(BITMAP_FLARE_RED, position, baseFlareScale * roarScale, whiteLight, o, 0.0f);
    }
    else
    {
        o->PKKey = 0;
        CreateSprite(BITMAP_FLARE_BLUE, position, baseFlareScale, whiteLight, o, 0.0f);
    }

    if (rand_fps_check(2))
    {
        CreateParticle(BITMAP_SMOKE, position, o->Angle, whiteLight, 13, roarScale);
    }
}

void RenderKundunShockEffects(CHARACTER* c, OBJECT* o)
{
    if (o->AnimationFrame < 2.0f && static_cast<int>(o->LifeTime) != 100)
    {
        o->LifeTime = 100;
        PlayBuffer(SOUND_KUNDUN_ROAR);
    }
    if (static_cast<int>(o->LifeTime) == 100 && o->AnimationFrame > 4.0f)
    {
        o->LifeTime = 101;
        if (gMapManager.InHellas())
        {
            AddWaterWave(c->PositionX, c->PositionY, 2, 2000);
        }
    }
    if (o->AnimationFrame > 3.0f)
    {
        EarthQuake = static_cast<float>(rand() % 8 - 8) * 0.2f;
    }
    if (gMapManager.InHellas() && o->AnimationFrame > 3.0f && o->AnimationFrame < 14.0f)
    {
        vec3_t dropPos;
        vec3_t dropLight = {0.3f, 0.8f, 1.0f};
        vec3_t zeroAngle = {0.0f, 0.0f, 0.0f};
        for (int i = 0; i < 2; ++i)
        {
            float angle = static_cast<float>(rand() % 360);
            float distance = static_cast<float>(rand() % 600 + 200);
            dropPos[0] = o->Position[0] + sinf(angle) * distance;
            dropPos[1] = o->Position[1] + cosf(angle) * distance;
            dropPos[2] = o->Position[2] + 800.0f;
            CreateEffectFpsChecked(9, dropPos, zeroAngle, dropLight);
        }
    }
}

void RenderKundunAttack1Effects(OBJECT* o, BMD* b)
{
    if (o->AnimationFrame < 2.0f)
    {
        o->LifeTime = 100;
    }
    if (static_cast<int>(o->LifeTime) == 100 && o->AnimationFrame > 3.0f)
    {
        o->LifeTime = 101;
        vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
        vec3_t staffPos;
        b->TransformPosition(o->BoneTransform[49], zeroOffset, staffPos, true);
        Vector(o->Position[0], o->Position[1], staffPos[2], staffPos);
        CreateEffectFpsChecked(MODEL_CUNDUN_SKILL, staffPos, o->Angle, o->Light, 0);
    }
}

void RenderKundunAttack2Effects(CHARACTER* c, OBJECT* o, BMD* b)
{
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    if (o->AnimationFrame < 2.0f)
    {
        o->LifeTime = 100;
    }
    if (static_cast<int>(o->LifeTime) == 100 && o->AnimationFrame > 5.0f)
    {
        o->LifeTime = 101;
        vec3_t staffPos;
        b->TransformPosition(o->BoneTransform[49], zeroOffset, staffPos, true);
        staffPos[2] = 400;
        CreateEffectFpsChecked(MODEL_CUNDUN_SKILL, staffPos, o->Angle, o->Light, 1);
    }
    if (static_cast<int>(o->LifeTime) == 101 && o->AnimationFrame > 6.0f)
    {
        o->LifeTime = 102;
        vec3_t staffPos;
        vec3_t jointAngle = {0.0f, 0.0f, 0.0f};
        b->TransformPosition(o->BoneTransform[49], zeroOffset, staffPos, true);
        staffPos[2] = 400;

        for (int i = 0; i < 24; ++i)
        {
            jointAngle[2] = static_cast<float>(i * 30);
            CreateJointFpsChecked(BITMAP_JOINT_SPIRIT2, staffPos, staffPos, jointAngle, 14, NULL, 100.0f, 0, 0);
        }
        if (gMapManager.InHellas())
        {
            AddWaterWave(c->PositionX, c->PositionY, 2, 2000);
        }
    }
    if (static_cast<int>(o->LifeTime) == 102 && o->AnimationFrame > 9.0f)
    {
        o->LifeTime = 103;
        if (gMapManager.InHellas())
        {
            AddWaterWave(c->PositionX, c->PositionY, 2, 2000);
        }
    }
    if (o->AnimationFrame > 6.0f)
    {
        EarthQuake = static_cast<float>(rand() % 16 - 16) * 0.1f;
    }
}

void RenderKundunIllusionVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
    {
        c->Weapon[1].Type = -1;
        c->Weapon[1].Level = -1;
        return;
    }

    RenderKundunEyesAndMouthVisual(o, b);
    if (o->CurrentAction == MONSTER01_SHOCK)
    {
        RenderKundunShockEffects(c, o);
    }
    if (o->CurrentAction == MONSTER01_ATTACK1)
    {
        RenderKundunAttack1Effects(o, b);
    }
    if (o->CurrentAction == MONSTER01_ATTACK2)
    {
        RenderKundunAttack2Effects(c, o, b);
    }
}

void EmitBoneEnergyAndShiny(OBJECT* o, BMD* b, int boneIndex, const vec3_t offset, float energyScale,
                            const vec3_t energyLight, float shinyScale, const vec3_t shinyLight)
{
    vec3_t localOffset;
    vec3_t lightCopy;
    vec3_t position;
    VectorCopy(offset, localOffset);
    b->TransformPosition(o->BoneTransform[boneIndex], localOffset, position, true);

    VectorCopy(energyLight, lightCopy);
    CreateSprite(BITMAP_ENERGY, position, energyScale, lightCopy, o, 0.0f);
    VectorCopy(shinyLight, lightCopy);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, lightCopy, o, 0.0f);
}

void RenderBloodSoldierVisual(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
    {
        return;
    }

    float luminosity = static_cast<float>(sin(WorldTime * 0.003f)) * 0.2f + 0.8f;
    vec3_t coreLight = {luminosity, luminosity * 0.9f, luminosity * 0.9f};
    vec3_t headShiny = {luminosity, luminosity * 0.3f, luminosity * 0.1f};
    vec3_t clawShiny = {luminosity, luminosity * 0.5f, luminosity * 0.1f};
    vec3_t offset;

    Vector(20.0f, 30.0f, -7.0f, offset);
    EmitBoneEnergyAndShiny(o, b, 6, offset, 0.2f, coreLight, 1.0f, headShiny);
    Vector(20.0f, 30.0f, 7.0f, offset);
    EmitBoneEnergyAndShiny(o, b, 6, offset, 0.2f, coreLight, 1.0f, headShiny);
    Vector(0.0f, 0.0f, 7.0f, offset);
    EmitBoneEnergyAndShiny(o, b, 13, offset, 0.1f, coreLight, 0.7f, clawShiny);
    Vector(0.0f, 0.0f, -7.0f, offset);
    EmitBoneEnergyAndShiny(o, b, 19, offset, 0.1f, coreLight, 0.7f, clawShiny);

    vec3_t bodyLight = {luminosity, luminosity * 0.8f, luminosity * 0.8f};
    vec3_t position;
    Vector(0.0f, 0.0f, 0.0f, offset);
    b->TransformPosition(o->BoneTransform[23], offset, position, true);
    CreateSprite(BITMAP_LIGHT, position, 3.0f, bodyLight, o, 0.0f);
    Vector(-30.0f, -25.0f, 0.0f, offset);
    b->TransformPosition(o->BoneTransform[25], offset, position, true);
    CreateSprite(BITMAP_LIGHT, position, 2.5f, bodyLight, o, 0.0f);
    Vector(0.0f, 0.0f, 0.0f, offset);
    b->TransformPosition(o->BoneTransform[31], offset, position, true);
    CreateSprite(BITMAP_LIGHT, position, 3.0f, bodyLight, o, 0.0f);
    Vector(30.0f, 25.0f, 0.0f, offset);
    b->TransformPosition(o->BoneTransform[33], offset, position, true);
    CreateSprite(BITMAP_LIGHT, position, 2.5f, bodyLight, o, 0.0f);
}

void RenderAegisVisual(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
    {
        return;
    }

    float luminosity = static_cast<float>(sin(WorldTime * 0.005f)) * 0.15f + 0.85f;
    vec3_t eyeOffset = {4.0f, 0.0f, 5.0f};
    vec3_t coreLight = {luminosity, luminosity, luminosity};
    vec3_t blueShiny = {luminosity * 0.3f, luminosity * 0.6f, luminosity};
    EmitBoneEnergyAndShiny(o, b, 9, eyeOffset, 0.1f, coreLight, 1.0f, blueShiny);
    EmitBoneEnergyAndShiny(o, b, 10, eyeOffset, 0.1f, coreLight, 1.0f, blueShiny);

    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t backLight = {0.7f, 0.6f, 1.0f};
    vec3_t position;
    b->TransformPosition(o->BoneTransform[3], zeroOffset, position, true);
    CreateSprite(BITMAP_LIGHT, position, 1.7f, backLight, o, 0.0f);
    CreateSprite(BITMAP_SHINY + 1, position, 1.0f, backLight, o, static_cast<float>(rand() % 360));
    b->TransformPosition(o->BoneTransform[4], zeroOffset, position, true);
    CreateSprite(BITMAP_LIGHT, position, 1.7f, backLight, o, 0.0f);
    CreateSprite(BITMAP_SHINY + 1, position, 1.0f, backLight, o, static_cast<float>(rand() % 360));

    if (o->CurrentAction == MONSTER01_ATTACK1)
    {
        vec3_t startPos;
        vec3_t endPos;
        for (int i = 10; i < 16; ++i)
        {
            b->TransformPosition(o->BoneTransform[i], zeroOffset, startPos, true);
            b->TransformPosition(o->BoneTransform[i + 1], zeroOffset, endPos, true);
            CreateJointFpsChecked(BITMAP_JOINT_THUNDER, startPos, endPos, o->Angle, 7, NULL, 30.0f);
        }
        for (int i = 31; i < 37; ++i)
        {
            b->TransformPosition(o->BoneTransform[i], zeroOffset, startPos, true);
            b->TransformPosition(o->BoneTransform[i + 1], zeroOffset, endPos, true);
            CreateJointFpsChecked(BITMAP_JOINT_THUNDER, startPos, endPos, o->Angle, 7, NULL, 30.0f);
        }
    }
}

void RenderDeathCenturionVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
    {
        c->Weapon[0].Type = -1;
        c->Weapon[1].Type = -1;
        return;
    }

    vec3_t chestOffset = {0.0f, 0.0f, 30.0f};
    vec3_t position;
    vec3_t light;
    b->TransformPosition(o->BoneTransform[0], chestOffset, position, true);
    if (c->MonsterIndex == MONSTER_DEATH_CENTURION_1)
    {
        Vector(1.0f, 0.0f, 0.0f, light);
        CreateSprite(BITMAP_FLARE_BLUE, position, 2.0f + (sinf(WorldTime * 0.001f) * 0.3f), light, o, 0.0f);
        if (rand_fps_check(2))
        {
            CreateParticle(BITMAP_SMOKE, position, o->Angle, light, 13);
        }
    }
    else
    {
        Vector(1.0f, 1.0f, 1.0f, light);
        CreateSprite(BITMAP_FLARE_BLUE, position, 1.2f + (sinf(WorldTime * 0.001f) * 0.3f), light, o, 0.0f);
    }

    vec3_t eyeOffset = {5.0f, 0.0f, 0.0f};
    float eyeScale = 0.3f + (sinf(WorldTime * 0.001f) * 0.2f);
    Vector(1.0f, 1.0f, 1.0f, light);
    b->TransformPosition(o->BoneTransform[28], eyeOffset, position, true);
    CreateSprite(BITMAP_LIGHT, position, eyeScale, light, o, 0.0f);
    b->TransformPosition(o->BoneTransform[29], eyeOffset, position, true);
    CreateSprite(BITMAP_LIGHT, position, eyeScale, light, o, 0.0f);
}

void RenderNecronVisual(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
    {
        return;
    }

    vec3_t eyeOffset = {5.0f, 0.0f, 0.0f};
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t position;
    vec3_t orbPos;
    vec3_t light = {1.0f, 1.0f, 1.0f};
    vec3_t jointAngle;
    VectorCopy(o->Angle, jointAngle);

    float eyeScale = 0.3f + (sinf(WorldTime * 0.001f) * 0.2f);
    b->TransformPosition(o->BoneTransform[9], eyeOffset, position, true);
    CreateSprite(BITMAP_LIGHT, position, eyeScale, light, o, 0.0f);
    b->TransformPosition(o->BoneTransform[10], eyeOffset, position, true);
    CreateSprite(BITMAP_LIGHT, position, eyeScale, light, o, 0.0f);

    float luminosity = static_cast<float>(sin(WorldTime * 0.002f)) * 0.3f + 0.6f;
    if (o->CurrentAction == MONSTER01_ATTACK2)
    {
        Vector(luminosity * 0.1f, luminosity, luminosity * 0.1f, light);
    }
    else
    {
        Vector(luminosity, luminosity, luminosity, light);
    }
    b->TransformPosition(o->BoneTransform[60], zeroOffset, orbPos, true);
    CreateSprite(BITMAP_ENERGY, orbPos, 0.5f + (luminosity * 0.2f), light, o, WorldTime * 0.1f);
    CreateSprite(BITMAP_ENERGY, orbPos, 0.5f + (luminosity * 0.2f), light, o, -WorldTime * 0.1f);
    CreateParticleFpsChecked(BITMAP_LIGHT, orbPos, o->Angle, light, 0, 1.1f);

    Vector(0.1f, 0.4f, 1.0f, light);
    CreateSprite(BITMAP_LIGHT, position, 1.0f, light, o, 0.0f);

    Vector(0.1f, 0.3f, 1.0f, light);
    bool isIdleAction = o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2;
    for (int i = 0; i < 5; ++i)
    {
        b->TransformPosition(o->BoneTransform[63 + i], zeroOffset, position, true);
        CreateSprite(BITMAP_LIGHT, position, 0.5f + (sinf(WorldTime * 0.001f) * 0.2f), light, o, 0.0f);
        if (isIdleAction && rand_fps_check(50))
        {
            jointAngle[0] = static_cast<float>(rand() % 360);
            jointAngle[2] = static_cast<float>(rand() % 360);
            CreateJoint(BITMAP_FLARE + 1, position, orbPos, jointAngle, 5, NULL, 20.0f);
        }
    }
}

void RenderShrikerBladeParticles(OBJECT* o, BMD* b, float luminosity)
{
    vec3_t light;
    if (o->SubType == 9)
    {
        Vector(luminosity, luminosity * 0.9f, luminosity * 0.9f, light);
    }
    else
    {
        Vector(luminosity * 0.9f, luminosity * 0.9f, luminosity, light);
    }

    vec3_t bladeOffset;
    vec3_t leftPos;
    vec3_t rightPos;
    for (int i = 0; i < 6; ++i)
    {
        Vector(0.0f, -40.0f - i * 24.0f, 0.0f, bladeOffset);
        b->TransformPosition(o->BoneTransform[41], bladeOffset, leftPos, true);
        b->TransformPosition(o->BoneTransform[51], bladeOffset, rightPos, true);

        float baseScale = 7.2f / (i / 2 + 6);
        if (o->SubType == 9)
        {
            CreateParticleFpsChecked(BITMAP_FIRE + 1, leftPos, o->Angle, light, 1, baseScale);
            CreateParticleFpsChecked(BITMAP_FIRE + 1, rightPos, o->Angle, light, 1, baseScale);
        }
        else
        {
            CreateParticleFpsChecked(BITMAP_FIRE + 3, leftPos, o->Angle, light, 12, baseScale * 0.5f);
            CreateParticleFpsChecked(BITMAP_FIRE + 3, rightPos, o->Angle, light, 12, baseScale * 0.5f);
        }
    }
}

void RenderShrikerVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
    {
        c->Weapon[0].Type = -1;
        c->Weapon[1].Type = -1;
        return;
    }

    float luminosity = static_cast<float>(sin(WorldTime * 0.003f)) * 0.2f + 0.8f;
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t leftEye;
    vec3_t rightEye;
    vec3_t light;
    b->TransformPosition(o->BoneTransform[33], zeroOffset, leftEye, true);
    b->TransformPosition(o->BoneTransform[34], zeroOffset, rightEye, true);

    if (o->SubType == 9)
    {
        Vector(luminosity, luminosity * 0.9f, luminosity * 0.9f, light);
    }
    else
    {
        Vector(0.0f, luminosity * 0.9f, luminosity, light);
    }
    CreateSprite(BITMAP_ENERGY, leftEye, 0.1f, light, o, 0.0f);
    CreateSprite(BITMAP_ENERGY, rightEye, 0.1f, light, o, 0.0f);

    if (o->SubType == 9)
    {
        Vector(luminosity, luminosity * 0.3f, luminosity * 0.1f, light);
    }
    else
    {
        Vector(luminosity * 0.1f, luminosity * 0.3f, luminosity, light);
    }
    CreateSprite(BITMAP_SHINY + 1, leftEye, 0.7f, light, o, 0.0f);
    CreateSprite(BITMAP_SHINY + 1, rightEye, 0.7f, light, o, 0.0f);

    RenderShrikerBladeParticles(o, b, luminosity);
}
}  // namespace

bool RenderHellasMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_WARCRAFT:
            return true;
        case MODEL_DEATH_ANGEL:
            RenderDeathAngelVisual(o, b);
            return true;
        case MODEL_ILLUSION_OF_KUNDUN:
            RenderKundunIllusionVisual(c, o, b);
            return true;
        case MODEL_BLOOD_SOLDIER:
            RenderBloodSoldierVisual(o, b);
            return true;
        case MODEL_AEGIS:
            RenderAegisVisual(o, b);
            return true;
        case MODEL_DEATH_CENTURION:
            RenderDeathCenturionVisual(c, o, b);
            return true;
        case MODEL_NECRON:
            RenderNecronVisual(o, b);
            return true;
        case MODEL_SHRIKER:
            RenderShrikerVisual(c, o, b);
            return true;
    }
    return false;
}

bool RenderHellasMonsterCloth(CHARACTER* c, OBJECT* o, bool Translate, int Select)
{
    return false;
}

namespace
{
void RenderDyingBubbleEffect(const OBJECT& object, BMD& model)
{
    if (object.CurrentAction == MONSTER01_DIE && object.Alpha < 0.5f)
    {
        model.RenderMeshEffect(0, BITMAP_BUBBLE);
    }
}

void DrawDeathAngelMesh(const OBJECT& object, BMD& model)
{
    RenderDyingBubbleEffect(object, model);
    model.RenderBody(RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, object.BlendMeshTexCoordU,
                     object.BlendMeshTexCoordV);
    model.RenderMesh(0, RENDER_METAL | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, BITMAP_CHROME);
}

void DrawKundunMesh(const OBJECT& object, BMD& model)
{
    const float u = object.BlendMeshTexCoordU;
    const float v = object.BlendMeshTexCoordV;
    if (hellas::detail::KundunShudderVisible(object, WorldTime))
    {
        model.RenderMesh(0, RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, u, v,
                         object.HiddenMesh);
        return;
    }
    if (object.LifeTime < 90.0f)
        return;

    constexpr float alpha = 1.0f;
    model.RenderBody(RENDER_TEXTURE, alpha, object.BlendMesh, object.BlendMeshLight, u, v, object.HiddenMesh);
    vec3_t oldLight;
    VectorCopy(model.BodyLight, oldLight);
    Vector(0.4f, 0.4f, 0.3f, model.BodyLight);
    for (int mesh = 1; mesh <= 6; ++mesh)
    {
        model.RenderMesh(mesh, RENDER_CHROME | RENDER_BRIGHT, alpha, object.BlendMesh, object.BlendMeshLight, u, v,
                         object.HiddenMesh);
    }

    const auto frame = object.AnimationFrame;
    const bool hitFlash = (frame > 3.5f && frame < 6.0f) || (frame > 8.0f && frame < 11.0f);
    if (object.CurrentAction == MONSTER01_SHOCK && hitFlash)
    {
        for (const int mesh : {1, 2, 3, 5})
        {
            model.RenderMesh(mesh, RENDER_TEXTURE | RENDER_BRIGHT, alpha, object.BlendMesh, object.BlendMeshLight, u,
                             v, object.HiddenMesh);
        }
    }
    VectorCopy(oldLight, model.BodyLight);
}

void DrawKundunPartMesh(const OBJECT& object, BMD& model)
{
    model.RenderBody(RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, object.BlendMeshTexCoordU,
                     object.BlendMeshTexCoordV, object.HiddenMesh);
    Vector(0.4f, 0.4f, 0.3f, model.BodyLight);
    model.RenderBody(RENDER_CHROME | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
}

void DrawBloodSoldierMesh(const OBJECT& object, BMD& model)
{
    RenderDyingBubbleEffect(object, model);
    model.RenderBody(RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, object.BlendMeshTexCoordU,
                     object.BlendMeshTexCoordV, object.HiddenMesh);
    Vector(0.5f, 0.1f, 0.0f, model.BodyLight);
    model.RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
}

void DrawAegisMesh(const OBJECT& object, BMD& model)
{
    RenderDyingBubbleEffect(object, model);
    model.RenderBody(RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, object.BlendMeshTexCoordU,
                     object.BlendMeshTexCoordV);
    Vector(0.25f, 0.2f, 0.1f, model.BodyLight);
    model.RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
    model.RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
}

void DrawDeathCenturionMesh(const OBJECT& object, BMD& model)
{
    RenderDyingBubbleEffect(object, model);
    if (object.SubType == 9)
    {
        Vector(0.3f, 0.1f, 0.1f, model.BodyLight);
    }
    model.RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
    for (int meshIndex = 1; meshIndex <= 3; ++meshIndex)
    {
        model.RenderMesh(meshIndex, RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                         object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
    }
    if (object.SubType == 9)
    {
        Vector(1.0f, 0.6f, 0.3f, model.BodyLight);
        model.RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 0.5f, object.BlendMesh, object.BlendMeshLight,
                         object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
        Vector(1.0f, 1.0f, 1.0f, model.BodyLight);
        model.RenderMesh(1, RENDER_CHROME2 | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                         object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
        Vector(1.0f, 0.6f, 0.1f, model.BodyLight);
    }
    else
    {
        Vector(0.1f, 0.6f, 1.0f, model.BodyLight);
    }
    model.RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
    model.RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
}

void DrawNecronMesh(const OBJECT& object, BMD& model)
{
    RenderDyingBubbleEffect(object, model);
    model.RenderBody(RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, object.BlendMeshTexCoordU,
                     object.BlendMeshTexCoordV, object.HiddenMesh);

    float luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
    Vector(0.5f, luminosity, 0.5f, model.BodyLight);
    model.RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, 0.8f, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
}

void DrawShrikerMesh(OBJECT& object, BMD& model)
{
    RenderDyingBubbleEffect(object, model);
    model.BeginRender(1.0f);
    for (int meshIndex : {0, 1, 3, 5})
    {
        model.RenderMesh(meshIndex, RENDER_TEXTURE, object.Alpha, -1, object.BlendMeshLight,
                         object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
    }

    float luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
    if (object.SubType == 9)
    {
        object.BlendMeshLight = 0.5f;
        Vector(luminosity, luminosity * 0.4f, luminosity * 0.4f, model.BodyLight);
    }
    else
    {
        object.BlendMeshLight = 1.0f;
        Vector(luminosity * 0.3f, luminosity * 0.6f, luminosity, model.BodyLight);
    }
    model.RenderMesh(2, RENDER_WAVE | RENDER_BRIGHT, object.Alpha, 2, object.BlendMeshLight, object.BlendMeshTexCoordU,
                     object.BlendMeshTexCoordV, object.HiddenMesh);
    model.RenderMesh(4, RENDER_WAVE | RENDER_BRIGHT, object.Alpha, 4, object.BlendMeshLight, object.BlendMeshTexCoordU,
                     object.BlendMeshTexCoordV, object.HiddenMesh);

    if (object.SubType == 9)
    {
        Vector(1.0f, 1.0f, 1.0f, model.BodyLight);
        for (int meshIndex : {0, 1, 3})
        {
            model.RenderMesh(meshIndex, RENDER_METAL | RENDER_BRIGHT, object.Alpha, -1, object.BlendMeshLight,
                             object.BlendMeshTexCoordU, object.BlendMeshTexCoordV, object.HiddenMesh);
        }
    }
    else
    {
        model.RenderMesh(2, RENDER_TEXTURE, object.Alpha, 2, luminosity, object.BlendMeshTexCoordU,
                         object.BlendMeshTexCoordV, object.HiddenMesh);
        model.RenderMesh(4, RENDER_TEXTURE, object.Alpha, 4, luminosity, object.BlendMeshTexCoordU,
                         object.BlendMeshTexCoordV, object.HiddenMesh);
    }

    object.BlendMeshLight = sinf(WorldTime * 0.002f) * 0.1f + 0.05f;
    model.RenderMesh(6, RENDER_TEXTURE, object.Alpha, 6, object.BlendMeshLight, object.BlendMeshTexCoordU,
                     object.BlendMeshTexCoordV, object.HiddenMesh);
    model.EndRender();
}

void RenderDefenseBuffOutline(OBJECT* o, BMD* b)
{
    bool hasWizDefense = g_isCharacterBuff(o, eBuff_WizDefense);
    bool hasPhysDefense = g_isCharacterBuff(o, eBuff_Defense);
    if (!hasWizDefense && !hasPhysDefense)
    {
        return;
    }

    float luminosity = sinf(WorldTime * 0.001f) * 0.2f + 0.5f;
    if (hasWizDefense)
    {
        Vector(luminosity * 0.1f, luminosity * 0.3f, luminosity * 0.6f, b->BodyLight);
    }
    else
    {
        Vector(luminosity * 0.1f, luminosity * 0.6f, luminosity * 0.3f, b->BodyLight);
    }
    RenderPartObjectEdge(b, o, RENDER_CHROME | RENDER_BRIGHT, true, 1.3f);
}
}  // namespace

bool RenderHellasMonsterObjectMesh(OBJECT* o, BMD* b)
{
    bool rendered = true;
    switch (o->Type)
    {
        case MODEL_DEATH_ANGEL:
            DrawDeathAngelMesh(*o, *b);
            break;
        case MODEL_ILLUSION_OF_KUNDUN:
            DrawKundunMesh(*o, *b);
            break;
        case MODEL_CUNDUN_PART1:
        case MODEL_CUNDUN_PART2:
        case MODEL_CUNDUN_PART3:
        case MODEL_CUNDUN_PART4:
        case MODEL_CUNDUN_PART5:
        case MODEL_CUNDUN_PART8:
            DrawKundunPartMesh(*o, *b);
            break;
        case MODEL_BLOOD_SOLDIER:
            DrawBloodSoldierMesh(*o, *b);
            break;
        case MODEL_AEGIS:
            DrawAegisMesh(*o, *b);
            break;
        case MODEL_DEATH_CENTURION:
            DrawDeathCenturionMesh(*o, *b);
            break;
        case MODEL_NECRON:
            DrawNecronMesh(*o, *b);
            break;
        case MODEL_SHRIKER:
            DrawShrikerMesh(*o, *b);
            break;
        default:
            rendered = false;
            break;
    }

    if (rendered)
    {
        RenderDefenseBuffOutline(o, b);
    }
    return rendered;
}
