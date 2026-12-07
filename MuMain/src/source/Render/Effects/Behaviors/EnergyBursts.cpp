// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
#include <optional>
#include "Render/Effects/VisualChance.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "MoveHandlers.h"

namespace Render::Effects::Behaviors
{
bool Move_BITMAP_IMPACT(OBJECT* o, int index, float Luminosity)
{
    if (o->Owner == nullptr)
    {
        o->Live = false;
        return true;
    }
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        float ScaleBk = 0.f;
        if (o->Scale < 2.f)
        {
            o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
            ScaleBk = o->Scale;
        }
        else
        {
            if (o->Scale < 2.4f)
                o->Scale += (0.02f) * FPS_ANIMATION_FACTOR;
            else
                o->Scale = 2.f;

            if (o->Scale >= 2.2f)
                ScaleBk = 2.2f - (o->Scale - 2.2f);
            else
                ScaleBk = o->Scale;
        }
        vec3_t Light, P, dp;

        if (o->LifeTime <= 40)
        {
            o->Alpha -= (0.1f) * FPS_ANIMATION_FACTOR;
            o->BlendMeshLight -= (0.1f) * FPS_ANIMATION_FACTOR;
        }
        float Matrix[3][4];
        Vector(-10.f, -30.f, 0.f, P);
        Vector(o->Light[0] * o->Alpha, o->Light[1] * o->Alpha, o->Light[2] * o->Alpha, Light);
        AngleMatrix(o->Owner->Angle, Matrix);
        VectorRotate(P, Matrix, dp);
        VectorAdd(dp, o->Owner->Position, o->Position);
        o->Position[2] += (130) * FPS_ANIMATION_FACTOR;
        CreateSprite(BITMAP_IMPACT, o->Position, ScaleBk, Light, o);
        CreateSprite(BITMAP_SHINY + 1, o->Position, ScaleBk, Light, o, -WorldTime * 0.08f);
        if (o->Scale > 1.f)
            CreateSprite(BITMAP_ORORA, o->Position, ScaleBk, Light, o, -WorldTime * 0.08f);
        if (o->Scale > 2.f)
            CreateSprite(BITMAP_ORORA, o->Position, ScaleBk, Light, o, WorldTime * 0.08f);
    }
    return true;
}

// BITMAP_FLAME

bool Move_MODEL_SKILL_BLAST(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    float Height;
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        Vector(0.f, 0.f, 0.f, o->Direction);
        vec3_t Position;
        Vector(o->Position[0], o->Position[1], o->Position[2] + 80.f, Position);
        for (int j = 0; j < 6; j++)
        {
            if (Render::Effects::VisualChance(1))
            {
                CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light);
            }
        }
        CreateParticleFpsChecked(BITMAP_SHINY + 4, Position, o->Angle, Light);
        CreateParticleFpsChecked(BITMAP_EXPLOTION, Position, o->Angle, Light);
        if (o->Owner == &Hero->Object)
            AttackCharacterRange(o->Skill, o->Position, 150.f, o->Weapon, o->PKKey);
        o->Live = false;
    }
    VectorCopy(o->Position, o->EyeLeft);
    //CreateSprite(BITMAP_SHINY+4,o->Position,2.5f,Light,o);
    Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 1.f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    return true;
}

// MODEL_WAVE

bool Move_MODEL_WAVE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (o->Scale > 2.f)
    {
        o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
        o->Position[0] -= (1.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] -= (1.5f) * FPS_ANIMATION_FACTOR;
        o->BlendMeshLight = o->LifeTime / 30.f;
    }
    else
    {
        o->Scale += (1.2f) * FPS_ANIMATION_FACTOR;
        o->Position[0] -= (1.2f) * FPS_ANIMATION_FACTOR;
        o->Position[2] -= (1.8f) * FPS_ANIMATION_FACTOR;
    }

    Vector(-Luminosity * 0.5f, -Luminosity * 0.5f, -Luminosity * 0.5f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 5, PrimaryTerrainLight);
    return true;
}

// MODEL_TAIL

bool Move_MODEL_WAVE_FORCE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    o->BlendMeshLight = o->LifeTime / 20.f;
    Vector(-Luminosity * 0.5f, -Luminosity * 0.5f, -Luminosity * 0.5f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 5, PrimaryTerrainLight);
    return true;
}

// MODEL_SKILL_INFERNO

bool Move_MODEL_LASER(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType != 0 && o->SubType != 3)
    {
        o->Direction[1] -= (o->Velocity) * FPS_ANIMATION_FACTOR;
        o->Velocity += (1.f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_SKILL_WHEEL1

bool Move_MODEL_SKILL_WHEEL1(OBJECT* o, int index, float Luminosity)
{
    CreateEffectFpsChecked(MODEL_SKILL_WHEEL2, o->Position, o->Angle, o->Light, 4 - o->LifeTime, o->Owner, o->PKKey,
                           o->Skill, o->Kind);
    return true;
}

// MODEL_SKILL_WHEEL2

static void React_SkillWheel2WhenGMapManagerInHellasAndIntLif(auto& o)
{
    int PositionX = (int)(o->Position[0] / TERRAIN_SCALE);
    int PositionY = (int)(o->Position[1] / TERRAIN_SCALE);
    AddWaterWave(PositionX, PositionY, 2, -150);
}

static void React_SkillWheel2WhenRenderEffectsVisualChance1(auto& Angle, auto& Light, auto& Position, auto& o)
{
    Vector((float)(rand() % 60 + 60 - 90), 0.f, (float)(rand() % 30 + 90), Angle);
    VectorAdd(Angle, o->Angle, Angle);
    VectorCopy(o->Position, Position);
    Position[0] += rand() % 20 - 10;
    Position[1] += rand() % 20 - 10;
    CreateJointFpsChecked(BITMAP_JOINT_SPARK, Position, Position, Angle);
    if (Render::Effects::VisualChance(4))
        CreateParticleFpsChecked(BITMAP_SPARK, Position, Angle, Light);
}

static void React_SkillWheel2WhenGMapManagerInHellas(auto& Angle, auto& Height, auto& Light, auto& Position, auto& o)
{
    Height = 60.f;
    Vector((float)(rand() % 60 + 60 - 90), 0.f, (float)(rand() % 30 + 90), Angle);
    VectorAdd(Angle, o->Angle, Angle);
    VectorCopy(o->Position, Position);
    Position[0] += rand() % 20 - 10;
    Position[1] += rand() % 20 - 10;
    Position[2] += 120.f;
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateParticleFpsChecked(BITMAP_WATERFALL_5, Position, Angle, Light, 3);
}

bool Move_MODEL_SKILL_WHEEL2(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    float  Height;
    vec3_t p;
    switch (o->SubType)
    {
        case 1:
            o->Alpha = 0.6f;
            break;
        case 2:
            o->Alpha = 0.5f;
            break;
        case 3:
            o->Alpha = 0.4f;
            break;
        case 4:
            o->Alpha = 0.3f;
            break;
    }
    if (o->Owner->Weapon >= MODEL_SPEAR - MODEL_SWORD && o->Owner->Weapon < MODEL_SPEAR - MODEL_SWORD + MAX_ITEM_INDEX)
    {
        Vector(0.f, -180.f, 0.f, p);
    }
    else
    {
        Vector(0.f, -150.f, 0.f, p);
    }

    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p, Matrix, Position);
    VectorAdd(o->Owner->Position, Position, o->Position);
    o->Angle[2] -= 18 * FPS_ANIMATION_FACTOR;

    if (Render::Effects::VisualChance(1))
    {
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 3);
        Vector(Luminosity * 0.3f, Luminosity * 0.3f, Luminosity * 0.3f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
    }

    Vector(1.f, 1.f, 1.f, Light);
    Height = 20.f;
    if (gMapManager.InHellas())
    {
        React_SkillWheel2WhenGMapManagerInHellas(Angle, Height, Light, Position, o);
    }
    else
    {
        for (int j = 0; j < 4; j++)
        {
            if (Render::Effects::VisualChance(1))
            {
                React_SkillWheel2WhenRenderEffectsVisualChance1(Angle, Light, Position, o);
            }
        }
    }
    VectorCopy(o->Position, Position);
    Position[2] += Height;
    Vector(1.f, 0.8f, 0.6f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);

    if (gMapManager.InHellas() && ((int)o->LifeTime % 4) == 0)
    {
        React_SkillWheel2WhenGMapManagerInHellasAndIntLif(o);
    }
    return true;
}

// MODEL_SKILL_FISSURE

bool Move_MODEL_SKILL_FISSURE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Angle;
    {
        if ((int)o->LifeTime == 8)
        {
            for (int i = 0; i < 16; ++i)
            {
                Angle[0] = -10.f;
                Angle[1] = 0.f;
                Angle[2] = i * 10.f;
                vec3_t Position;
                VectorCopy(o->Position, Position);
                Position[2] += 100.f;

                //if ( (i%8)==0 )
                //CreateEffect(BITMAP_MAGIC+1,o->Position,Angle,o->Light,4,o);

                Position[0] += rand() % 600 - 200;
                Position[1] += rand() % 600 - 400;
                CreateJointFpsChecked(BITMAP_FLARE, Position, Position, Angle, 24, NULL, 90);
            }
        }
        else if ((int)o->LifeTime == 2)
        {
            Vector(0.f, 0.f, rand() % 360, Angle);
            CreateEffectFpsChecked(MODEL_FISSURE, o->Position, Angle, o->Light, 0, o);
            CreateEffectFpsChecked(MODEL_FISSURE_LIGHT, o->Position, Angle, o->Light, 0, o);
            o->Live = false;
        }
    }
    return true;
}

// MODEL_FISSURE

bool Move_MODEL_FISSURE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    vec3_t p;
    {
        double fLevel = sinf(Q_PI * double(o->LifeTime) / 120.f) * -0.5f;
        vec3_t Light;
        Vector(fLevel, fLevel, fLevel + 0.1f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 10, PrimaryTerrainLight);

        EarthQuake = (float)(rand() % 4 - 2) * 0.1f;

        if (Render::Effects::VisualChance(2))
        {
            Vector(0.f, (float)(rand() % 150) + 300.f, 0.f, p);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(Position, o->Position, Position);

            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, Position, o->Angle, o->Light, 0);
        }

        BMD* pModel = &Models[o->Type];
        pModel->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                          o->HeadAngle, false, false);
        Vector(1.f, 1.f, 1.f, Light);
        for (int i = 0; i < pModel->NumBones; i++)
        {
            if (!pModel->Bones[i].Dummy && Render::Effects::VisualChance(12))
            {
                Vector(0.f, 0.f, 0.f, p);
                pModel->TransformPosition(BoneTransform[i], p, Position, true);
                CreateParticleFpsChecked(BITMAP_TRUE_FIRE, Position, o->Angle, Light, 3, 4.f, o);
                CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 21, 1.f);
            }
        }
    }
    return true;
}

// MODEL_SKILL_FURY_STRIKE

bool Move_MODEL_CURSEDTEMPLE_PRODECTION_SKILL(OBJECT* o, int index, float Luminosity)
{
    {
        if (!o->Owner->Live)
        {
            o->Live = false;
            return true;
        }

        if (o->LifeTime < 10)
            o->LifeTime = 999999;

        vec3_t RelativePos, Position;
        BMD*   herobmd = &Models[o->Owner->Type];
        VectorCopy(o->Owner->Position, herobmd->BodyOrigin);
        Vector(-23.f, 0.f, 0.f, RelativePos);
        herobmd->TransformPosition(o->Owner->BoneTransform[2], RelativePos, Position, true);

        Vector(1.0f, 1.0f, 1.0f, o->Light);
        VectorCopy(Position, o->Position);
        VectorCopy(o->Owner->Angle, o->Angle);

        o->Alpha = 0.3f;
        o->Scale = 1.0f;

        BMD* effbmd = &Models[o->Type];

        effbmd->SetBodyLight(o->Light);
        effbmd->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 3.f,
                              o->Position, o->Angle);

        CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Owner->Position, o->Angle, o->Light, 10, o->Owner);
    }
    return true;
}

// MODEL_CURSEDTEMPLE_RESTRAINT_SKILL

bool Move_MODEL_CURSEDTEMPLE_RESTRAINT_SKILL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (!o->Owner->Live)
        {
            o->Live = false;
            return true;
        }

        if (o->LifeTime < 10)
            o->LifeTime = 999999;

        Vector(1.0f, 1.0f, 1.0f, o->Light);
        VectorCopy(o->Owner->Position, o->Position);
        VectorCopy(o->Owner->Angle, o->Angle);
        o->Alpha = 0.6f;
        o->Scale = 1.0f;

        BMD* b = &Models[o->Type];
        b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 3.f, o->Position,
                         o->Angle);

        vec3_t vRelativePos, Light;
        Vector(0.4f, 0.4f, 0.8f, Light);
        Vector(0.f, 0.f, 0.f, vRelativePos);
    }
    return true;
}

// MODEL_ARROW_SPARK

bool Move_BITMAP_SWORD_FORCE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    if (o->LifeTime == 30.f)  // at the first frame of the effect
    {
        VectorCopy(o->Position, Position);
        Position[2] += 100.f;
        if (o->SubType == 1)
        {
            vec3_t Light;
            Vector(1.f, 1.f, 1.f, Light);
            CreateJointFpsChecked(BITMAP_JOINT_FORCE, Position, Position, o->HeadAngle, 10, o->Owner, 150.f, o->PKKey,
                                  o->Skill, 0, -1, Light);
        }
        else if (o->SubType == 0)
            CreateJointFpsChecked(BITMAP_JOINT_FORCE, Position, Position, o->HeadAngle, 0, o->Owner, 150.f, o->PKKey,
                                  o->Skill);
        else
            CreateJointFpsChecked(BITMAP_JOINT_FORCE, Position, Position, o->HeadAngle, 8, o->Owner, 150.f, o->PKKey,
                                  o->Skill);
    }
    return true;
}

// BITMAP_BLIZZARD

bool Move_MODEL_COMBO(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        if (o->LifeTime > 4)
        {
            o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
            o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
        }
        o->BlendMeshLight *= pow(1.0f / (1.4f), FPS_ANIMATION_FACTOR);
    }
    return true;
}

// MODEL_WAVES

bool Move_MODEL_WAVES(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        if (o->LifeTime > 4)
        {
            o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
            o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
        }
        o->BlendMeshLight *= pow(1.0f / (1.4f), FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 1)
    {
        o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.07f) * FPS_ANIMATION_FACTOR;
        if (o->Scale > 2.f)
            o->Scale = 2.f;
        o->BlendMeshLight *= pow(1.0f / (1.5f), FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 2)
    {
        o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.01f) * FPS_ANIMATION_FACTOR;
        if (o->Scale > 1.5f)
            o->Scale = 1.5f;
        o->BlendMeshLight *= pow(1.0f / (1.5f), FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 3)
    {
        o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.005f) * FPS_ANIMATION_FACTOR;
        if (o->Scale > 1.5f)
            o->Scale = 1.5f;
        o->BlendMeshLight *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
        o->Angle[1] += (45.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 4)
    {
        o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.002f) * FPS_ANIMATION_FACTOR;
        if (o->Scale > 2.5f)
            o->Scale = 2.5f;
        o->BlendMeshLight *= pow(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
        o->Angle[1] += (45.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 5)
    {
        o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.015f) * FPS_ANIMATION_FACTOR;
        if (o->Scale > 2.5f)
            o->Scale = 2.5f;
        o->BlendMeshLight *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
        o->Angle[1] += (45.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 6)
    {
        o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.015f) * FPS_ANIMATION_FACTOR;
        if (o->Scale > 2.5f)
            o->Scale = 2.5f;
        o->BlendMeshLight *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
        o->Angle[1] += (45.f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_AIR_FORCE

bool Move_BITMAP_FLARE_FORCE(OBJECT* o, int index, float Luminosity)
{
    return true;
}

// MODEL_DARKLORD_SKILL

bool Move_BITMAP_FLARE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    if (o->SubType == 1)
    {
        CreateParticleFpsChecked(BITMAP_FLARE, o->Position, o->Angle, Light, 11, 1.0f);
    }
    else if (o->SubType == 2)
    {
        CreateParticleFpsChecked(BITMAP_FLARE_BLUE, o->Position, o->Angle, Light, 1, 1.0f);
    }
    else if (o->SubType == 3)
    {
        Vector(0.9f, 0.4f, 0.1f, Light);
        float fRandom = 3.5f + ((float)(rand() % 20 - 10) * 0.1f);
        CreateParticleFpsChecked(BITMAP_LIGHT, o->Position, o->Angle, Light, 5, fRandom);
    }
    else if ((int)o->LifeTime % 2 == 0)
    {
        VectorCopy(o->Position, Position);
        Position[2] += 100.f;
        CreateJointFpsChecked(BITMAP_FLARE_BLUE, Position, Position, o->Angle, 14, o, 40.f);
        CreateJointFpsChecked(BITMAP_FLARE_BLUE, Position, Position, o->Angle, 15, o, 40.f);

        if (Render::Effects::VisualChance(2) && o->LifeTime > 5 && o->LifeTime < 15)
        {
            Vector(o->Position[0] - 200.f, o->Position[1], o->Position[2] + 700.f, Position);
            CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, o->Position, Angle, 0, o, 20.f);
        }
    }
    return true;
}

// MODEL_CUNDUN_DRAGON_HEAD

static void React_SwordForceWhenSubTypeIs0OrSubTypeIs2(auto& Angle, auto& Light, auto& Position, auto& o)
{
    if (o->LifeTime > 12)
    {
        o->Scale += (0.9f) * FPS_ANIMATION_FACTOR;

        o->Direction[1] -= (2.f) * FPS_ANIMATION_FACTOR;
        if (o->SubType == 2)
        {
            CreateEffectFpsChecked(MODEL_SWORD_FORCE, o->Position, o->Angle, o->Light, 3, o);
        }
        else
            CreateEffectFpsChecked(MODEL_SWORD_FORCE, o->Position, o->Angle, o->Light, 1, o);
    }
    else
    {
        o->Scale -= (0.05f) * FPS_ANIMATION_FACTOR;
        o->BlendMeshLight = (float)o->LifeTime / 18.f;
        o->Alpha          = o->BlendMeshLight;
        o->Light[0]       = o->Alpha;
        o->Light[1]       = o->Alpha;
        o->Light[2]       = o->Alpha;

        o->Direction[1] -= (2.f) * FPS_ANIMATION_FACTOR;

        VectorCopy(o->Position, Position);
        Position[0] += rand() % 30 - 15.f;
        Position[1] += rand() % 30 - 15.f;
        Position[2] -= 100.f;
        for (int i = 0; i < 4; i++)
        {
            Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2], Angle);
            CreateJointFpsChecked(BITMAP_JOINT_SPARK, Position, Position, Angle);
            if (o->SubType == 2)
            {
                CreateParticleFpsChecked(BITMAP_FIRE, Position, Angle, o->Light, 18, 1.5f);
            }
            else
                CreateParticleFpsChecked(BITMAP_FIRE, Position, Angle, o->Light, 2, 1.5f);
        }
    }
    Vector(1.f, 0.8f, 0.6f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);
}

bool Move_MODEL_SWORD_FORCE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    if (o->SubType == 0 || o->SubType == 2)
    {
        React_SwordForceWhenSubTypeIs0OrSubTypeIs2(Angle, Light, Position, o);
    }
    else if (o->SubType == 1 || o->SubType == 3)
    {
        o->BlendMeshLight = (float)o->LifeTime / 10.f;
        o->Alpha          = o->BlendMeshLight;
        o->Light[0]       = o->Alpha;
        o->Light[1]       = o->Alpha;
        o->Light[2]       = o->Alpha;
    }
    return true;
}

// MODEL_PROTECTGUILD

bool Move_BITMAP_SWORD_EFFECT_MONO(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t vLight;
        VectorCopy(o->Light, vLight);
        VectorScale(vLight, 0.1f, vLight);
        if ((int)o->LifeTime % 3 != 0)
            CreateParticleFpsChecked(BITMAP_SWORD_EFFECT_MONO, o->Position, o->Angle, o->Light, 0, o->Scale, o);

        if ((int)o->LifeTime == 14)
        {
            Vector(0.4f, 0.4f, 1.0f, vLight);
            if (o->SubType == 0)
            {
                Vector(0.4f, 0.4f, 1.0f, vLight);
            }
            else if (o->SubType == 1)
            {
                Vector(0.7f, 0.5f, 1.0f, vLight);
            }
            else if (o->SubType == 2)
            {
                Vector(1.0f, 0.12f, 0.0f, vLight);
            }
            CreateEffectFpsChecked(MODEL_SHOCKWAVE01, o->Position, o->Angle, vLight, 2, o->Owner, -1, 0, 0, 0, 1.0f);
        }
    }
    return true;
}

// MODEL_WOLF_HEAD_EFFECT2
}
