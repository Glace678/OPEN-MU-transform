// 职责：在模拟步生成一次性视觉事件。
// 入口：AdvanceVisuals。
// 上游：特效池每次固定步，而不是绘制遍历。
// 下游：粒子新生、地形光照与精灵记录。
// 不变量：随机数与发射次数均与重绘次数无关。
#include "stdafx.h"
#include "EffectPools.h"
#include "EffectStep.h"
#include "OwnerLease.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "ZzzEffect.h"
#include "Render/Effects/EffectRegistry.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "Scenes/MainScene.h"

#include "TickEmissions.h"
namespace Render::Effects
{
namespace
{
void MoonFestival(OBJECT* o)
{
    if (o->SubType == 0)
    {
        vec3_t vLight;
        // (Shockwave)
        Vector(0.6f, 0.8f, 0.6f, vLight);
        o->m_iAnimation++;
        CreateSprite(BITMAP_SHOCK_WAVE, o->Position, 0.8f, vLight, o, -(o->m_iAnimation * 3.f));
        // Flare1
        Vector(0.8f, 0.6f, 0.f, vLight);
        CreateSprite(BITMAP_LIGHT, o->Position, 5.0f, vLight, o, 0);
        ;
    }
    else if (o->SubType == 1)
    {
        CreateSprite(BITMAP_LIGHT, o->Position, 5.0f, o->Light, o, 0);
        CreateSprite(BITMAP_LIGHT, o->Position, 3.0f, o->Light, o, 0);
        CreateSprite(BITMAP_LIGHT, o->Position, 3.0f, o->Light, o, 0);
        CreateSprite(BITMAP_SHINY + 6, o->Position, 2.0f, o->Light, o, 0);

        ;
    }
    else if (o->SubType == 2)
    {
        ;
    }
}

void SummonerBones(OBJECT* o)
{
    if (o->SubType == 1)
    {
        BMD*   pModel = &Models[o->Type];
        vec3_t vPos, vLight;

        const int nBoneCount        = 6;
        int       nBone[nBoneCount] = {54, 55, 56, 57, 58, 59};
        Vector(0.2f, 0.3f, 1.0f, vLight);
        if (pModel->NumBones <= 0 || pModel->NumBones > MAX_BONES)
            return;
        pModel->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                          o->HeadAngle, false, false);
        for (int i = 0; i < nBoneCount; ++i)
        {
            if (nBone[i] >= pModel->NumBones)
                continue;
            pModel->TransformByObjectBone(vPos, o, nBone[i]);
            CreateSprite(BITMAP_SHINY + 6, vPos, o->Scale * 0.3f, vLight, NULL);
        }

        if (rand_fps_check(5))
        {
            int nBones = Models[o->Type].NumBones;
            if (nBones > 0)
            {
                pModel->TransformByObjectBone(vPos, o, rand() % nBones);
                Vector(0.6f, 0.5f, 0.9f, vLight);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 57, 2.0f);
                Vector(0.7f, 0.7f, 1.f, vLight);
                CreateParticle(BITMAP_TWINTAIL_WATER, vPos, o->Angle, vLight, 1);
            }
        }
    }
}

void CastleLaser(OBJECT* o)
{
    vec3_t Position;
    VectorCopy(o->Position, Position);
    for (int j = 0; j < 20; j++)
    {
        if (o->SubType == 1)
        {
            o->Angle[2] -= (0.1f) * FPS_ANIMATION_FACTOR;
            Vector(1.0f, 1.0f, 1.0f, o->Light);
            CreateSprite(BITMAP_FIRE + 1, Position, o->Scale, o->Light, o, o->Angle[2]);
            Vector(0.2f, 0.0f, 0.0f, o->Light);
        }
        else if (o->SubType == 2)
        {
            Vector(0.0f, 0.2f, 1.f, o->Light);
            o->Angle[2] -= (0.1f) * FPS_ANIMATION_FACTOR;
            CreateSprite(BITMAP_FIRE + 1, Position, o->Scale, o->Light, o, o->Angle[2]);
        }
        else
            CreateSprite(BITMAP_SPARK + 1, Position, o->Scale, o->Light, o);

        VectorAdd(Position, o->Direction, Position);

        if (battleCastle::IsBattleCastleStart())
        {
            DWORD att = TERRAIN_ATTRIBUTE(Position[0], Position[1]);
            if ((att & TW_NOATTACKZONE) == TW_NOATTACKZONE)
            {
                return;
            }
        }
        AddTerrainLight(Position[0], Position[1], o->Light, 2, PrimaryTerrainLight);
    }
}

void DestructionFlash(OBJECT* o)
{
    if (o->LifeTime > 24 || (o->SubType != 0 && o->SubType != 1))
        return;
    vec3_t p, light;
    VectorCopy(o->Position, p);
    if (o->SubType == 0)
    {
        Vector(0.5f, 0.5f, 1.f, light);
        p[2] += 65.f;
        CreateSprite(BITMAP_SWORD_EFFECT_MONO, p, 3.f + float(rand() % 10) * 0.011f, light, nullptr);
        return;
    }
    Vector(o->Light[0] * 0.5f, o->Light[1] * 0.5f, o->Light[2], light);
    p[2] += 100.f;
    CreateSprite(BITMAP_LIGHT, p, o->Scale, light, nullptr);
}

void MarkLights(OBJECT* o)
{
    float fLight = 1.035f;
    if (o->LifeTime >= 35)
    {
        o->Light[0] *= pow(1.0f / (fLight), FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(1.0f / (fLight), FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(1.0f / (fLight), FPS_ANIMATION_FACTOR);
    }
    else
    {
        o->Light[0] *= pow(fLight, FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(fLight, FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(fLight, FPS_ANIMATION_FACTOR);
    }
    if (o->Owner == nullptr || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS)
    {
        return;
    }
    BMD*      pModel = &Models[o->Owner->Type];
    vec3_t    vPos;
    const int nBoneCount         = 14;
    int       nBone[nBoneCount]  = {20, 20, 19, 18, 17, 2, 35, 26, 36, 27, 37, 28, 39, 30};
    float     fScale[nBoneCount] = {1.5f, 1.5f, 0.6f, 1.1f, 0.9f, 0.8f, 0.6f, 0.6f, 0.8f, 0.8f, 0.8f, 0.8f, 0.7f, 0.7f};
    for (int i = 0; i < nBoneCount; ++i)
    {
        if (nBone[i] >= 0 && nBone[i] < pModel->NumBones && nBone[i] < MAX_BONES)
        {
            pModel->TransformByObjectBone(vPos, o->Owner, nBone[i]);
            CreateSprite(o->Type, vPos, o->Scale * fScale[i], o->Light, o->Owner);
        }
    }
}

void MagicPowerAura(OBJECT* o)
{
    if (o->SubType == 0)
    {
        if (o->Owner == nullptr || o->Owner->Type != MODEL_PLAYER)
            return;

        BMD*   pModel = &Models[o->Owner->Type];
        vec3_t vPos, vDLight;

        float fLumi = (absf((sinf(WorldTime * 0.001f))) + 0.2f) * 0.5f;
        // 							if( fLumi >= 0.5f)
        // 							{
        // 								fLumi = 0.5f;
        // 							}
        Vector(fLumi * 0.7f, fLumi * 0.3f, fLumi * 0.9f, vDLight);

        for (int i = 0; i < pModel->NumBones && i < MAX_BONES; i++)
        {
            pModel->TransformByObjectBone(vPos, o->Owner, i);

            CreateSprite(BITMAP_LIGHT, vPos, 1.8f, vDLight, o);
        }
    }
}

void RedBoneLights(OBJECT* o)
{
    if (o->SubType != 0 || !o->Owner || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS)
        return;
    const int   bones[] = {12, 17, 5, 10, 36, 27, 37, 28, 11, 35, 2, 3, 36, 20, 27, 4, 26};
    const float rates[] = {.01f,  .01f, .01f, .01f,  .01f, .005f, .01f,  .005f, .005f,
                           .005f, .01f, .01f, .005f, .01f, .005f, .005f, .005f};
    BMD&        model   = Models[o->Owner->Type];
    VectorCopy(o->Owner->Position, o->Position);
    for (int i = 0; i < 17; ++i)
    {
        if (bones[i] >= model.NumBones || bones[i] >= MAX_BONES)
            continue;
        const float wave = std::sin(WorldTime * rates[i]) + 1.f;
        float       fade = wave * .3f + .3f;
        if (i < 3)
            fade = wave * .25f + .2f;
        else if (rates[i] < .01f)
            fade = wave * .25f + .5f;
        vec3_t position{}, light{fade, fade, fade};
        model.TransformByObjectBone(position, o->Owner, bones[i]);
        CreateSprite(BITMAP_LIGHT_RED, position, 1.5f, light, o);
    }
}

void PlayModelAnimation(OBJECT* o)
{
    BMD& model          = Models[o->Type];
    model.CurrentAction = o->CurrentAction;
    model.PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 6.f, o->Position,
                        o->Angle);
}

void AdvanceMagicRing(OBJECT* o)
{
    if (o->SubType == 13)
    {
        for (float& channel : o->Light)
            channel /= 1.05f;
    }
    if (o->SubType == 7 && o->Owner)
    {
        VectorCopy(o->Owner->Position, o->Position);
        o->Angle[2] += 10.f;
    }
    if (o->SubType == 6 && static_cast<int>(o->LifeTime) % 25 == 0)
        CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 7, o->Owner);
    if (o->SubType == 8 && static_cast<int>(o->LifeTime) % 2 == 0)
        CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 9, o->Owner);
}

void WheelSpin(OBJECT* o)
{
    o->Direction[2] -= 30.f;
    o->Angle[2] += o->Direction[2];
}

}
void DrawCastleSmoke(OBJECT* o)
{
    vec3_t position, light{.2f, 0.f, 0.f};
    VectorCopy(o->Position, position);
    EnableAlphaBlend();
    for (int i = 0; i < 20; ++i)
    {
        RenderTerrainAlphaBitmap(BITMAP_SMOKE, position[0], position[1], 4.f, 4.f, light, -o->Angle[2]);
        VectorAdd(position, o->Direction, position);
        if (battleCastle::IsBattleCastleStart() && (TERRAIN_ATTRIBUTE(position[0], position[1]) & TW_NOATTACKZONE))
            break;
    }
    DisableAlphaBlend();
}

void AdvanceVisuals(OBJECT* o)
{
    switch (o->Type)
    {
        case BITMAP_MAGIC + 1:
            AdvanceMagicRing(o);
            break;
        case MODEL_MOONHARVEST_MOON:
            MoonFestival(o);
            break;
        case MODEL_SUMMONER_SUMMON_LAGUL:
            SummonerBones(o);
            break;
        case BITMAP_BOSS_LASER + 2:
        case BITMAP_BOSS_LASER:
        case BITMAP_BOSS_LASER + 1:
            CastleLaser(o);
            break;
        case MODEL_BLOW_OF_DESTRUCTION:
        case MODEL_EMPIREGUARDIAN_BLOW_OF_DESTRUCTION:
            DestructionFlash(o);
            break;
        case BITMAP_LIGHT_MARKS:
            MarkLights(o);
            break;
        case MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF:
            MagicPowerAura(o);
            break;
        case BITMAP_LIGHT_RED:
            RedBoneLights(o);
            break;
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_:
            EmitGaionSword(o);
            break;
        case MODEL_MULTI_SHOT1:
        case MODEL_MULTI_SHOT2:
        case MODEL_MULTI_SHOT3:
        case MODEL_DRAGON_LOWER_DUMMY:
            PlayModelAnimation(o);
            break;
        case MODEL_SKILL_WHEEL2:
            WheelSpin(o);
            break;
        default:
            break;
    }
}
}
