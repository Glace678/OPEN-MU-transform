// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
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
bool Move_MODEL_BUTTERFLY01(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (o->Kind > 0)
            o->Angle[2] += (rand() % 10) * FPS_ANIMATION_FACTOR;
        else
            o->Angle[2] -= (rand() % 10) * FPS_ANIMATION_FACTOR;

        if (Render::Effects::VisualChance(32))
        {
            o->Direction[2] = (float)(rand() % 15 - 7) * 1.f;
        }
        o->Direction[2] += ((float)(rand() % 15 - 7) * 0.2f) * FPS_ANIMATION_FACTOR;
        float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height + 50.f)
        {
            o->Direction[2] *= pow(0.8f, FPS_ANIMATION_FACTOR);
            o->Direction[2] += (1.f) * FPS_ANIMATION_FACTOR;
        }
        if (o->Position[2] > Height + 150.f)
        {
            o->Direction[2] *= pow(0.8f, FPS_ANIMATION_FACTOR);
            o->Direction[2] -= (1.f) * FPS_ANIMATION_FACTOR;
        }
        o->Position[2] += ((float)(rand() % 15 - 7) * 0.3f) * FPS_ANIMATION_FACTOR;

        float Luminosity = (float)(rand() % 32 + 64) * 0.01f;
        if (o->SubType == 0)
        {
            Vector(Luminosity * 0.4f, Luminosity * 0.8f, Luminosity * 0.6f, Light);
        }
        else if (o->SubType == 1)
        {
            Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 0.8f, Light);
        }
        else if (o->SubType == 2)
        {
            Vector(Luminosity * 0.6f, Luminosity * 0.8f, Luminosity * 0.4f, Light);
        }
        else if (o->SubType == 3)
        {
            Vector(Luminosity * 0.7f, Luminosity * 0.9f, Luminosity * 0.5f, Light);
            if (Render::Effects::VisualChance(2))
            {
                vec3_t Position;
                Vector((float)(rand() % 16 - 8), (float)(rand() % 16 - 8), (float)(rand() % 16 - 8), Position);
                VectorAdd(Position, o->Position, Position);
                CreateParticleFpsChecked(BITMAP_SPARK, Position, o->Angle, o->Light, 7);
            }
        }
        CreateSprite(BITMAP_LIGHT, o->Position, 1.f, Light, o);
    }
    return true;
}

// BITMAP_SKULL

bool Move_MODEL_HALLOWEEN_CANDY_BLUE(OBJECT* o, int index, float Luminosity)
{
    float Height;
    if (o->SubType == 0 || o->SubType == 1)
    {
        o->Angle[o->m_iAnimation] += (20.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;
        o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
        {
            o->Position[2] = Height;
            o->Gravity     = -o->Gravity * 0.3f;
            o->LifeTime -= 2 * FPS_ANIMATION_FACTOR;
        }

        VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);

        if (o->Type == MODEL_HALLOWEEN_CANDY_HOBAK)
        {
            if (Render::Effects::VisualChance(3))
            {
                CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, o->Light, 5, 0.4f + rand() % 10 * 0.01f);
            }
        }
    }
    return true;
}

// MODEL_HALLOWEEN_EX

bool Move_MODEL_HALLOWEEN_EX(OBJECT* o, int index, float Luminosity)
{
    return true;
}

// MODEL_XMAS_EVENT_BOX, MODEL_XMAS_EVENT_CANDY, MODEL_XMAS_EVENT_TREE, MODEL_XMAS_EVENT_SOCKS

bool Move_MODEL_XMAS_EVENT_BOX(OBJECT* o, int index, float Luminosity)
{
    float Height;
    o->Angle[o->m_iAnimation] += (20.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height + 3.f)
    {
        o->Position[2] = Height + 3.f;
        o->Gravity     = -o->Gravity * 0.3f;
        o->LifeTime -= 2 * FPS_ANIMATION_FACTOR;
    }

    VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    return true;
}

// MODEL_XMAS_EVENT_ICEHEART

bool Move_MODEL_XMAS_EVENT_ICEHEART(OBJECT* o, int index, float Luminosity)
{
    o->Angle[2] += (10.f) * FPS_ANIMATION_FACTOR;
    if (o->Owner != NULL)
    {
        if (o->Owner->CurrentAction != PLAYER_SANTA_2)
        {
            o->Live = false;
        }
    }
    return true;
}

// MODEL_NEWYEARSDAY_EVENT_BEKSULKI, MODEL_NEWYEARSDAY_EVENT_CANDY, MODEL_NEWYEARSDAY_EVENT_MONEY, MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_GREEN, MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_RED, MODEL_NEWYEARSDAY_EVENT_PIG, MODEL_NEWYEARSDAY_EVENT_YUT

bool Move_MODEL_NEWYEARSDAY_EVENT_BEKSULKI(OBJECT* o, int index, float Luminosity)
{
    float Height;
    o->Angle[o->m_iAnimation] += (10.f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((o->Direction[0] * 1.2f)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((o->Direction[1] * 1.2f)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((o->Gravity * 1.5f)) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.3f;
        o->LifeTime -= (2) * FPS_ANIMATION_FACTOR;
    }

    VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    return true;
}

// MODEL_MOONHARVEST_MOON

bool Move_MODEL_MOONHARVEST_MOON(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        o->Angle[2] += (5.0f) * FPS_ANIMATION_FACTOR;
        if (o->LifeTime < 25)
        {
            o->Light[0] -= (0.05f) * FPS_ANIMATION_FACTOR;
            o->Light[1] -= (0.06f) * FPS_ANIMATION_FACTOR;
            o->Light[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
        }
    }
    else if (o->SubType == 1)
    {
        VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
        CreateParticleFpsChecked(BITMAP_SMOKELINE1 + rand() % 3, o->Position, o->Angle, o->Light, 0, 1.0f);
        //CreateParticle(BITMAP_SMOKE, o->Position, o->Angle,o->Light, 23, 1.0f);
        //CreateParticle(BITMAP_SMOKE, o->Position, o->Angle,o->Light, 8, 1.0f);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 11, 1.0f);
        if (Render::Effects::VisualChance(2))
        {
            CreateParticleFpsChecked(BITMAP_WATERFALL_3, o->Position, o->Angle, o->Light, 3, 3.f);
        }
    }
    else if (o->SubType == 2)
    {
        o->Scale += (0.01f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_MOONHARVEST_GAM, MODEL_MOONHARVEST_SONGPUEN1, MODEL_MOONHARVEST_SONGPUEN2

bool Move_MODEL_MOONHARVEST_GAM(OBJECT* o, int index, float Luminosity)
{
    float Height;
    o->Angle[0] += (10.f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((o->Direction[0] * 2.2f)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((o->Direction[1] * 2.2f)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((o->Gravity * 1.5f)) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.3f;
        o->LifeTime -= (2) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_SPEARSKILL

bool Move_MODEL_XMAS2008_SNOWMAN_HEAD(OBJECT* o, int index, float Luminosity)
{
    float Height;
    {
        if (o->LifeTime < 45)
        {
            o->Position[0] += ((o->Direction[0] * 1.2f)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((o->Direction[1] * 1.2f)) * FPS_ANIMATION_FACTOR;
            o->Position[2] += ((o->Gravity * 1.5f)) * FPS_ANIMATION_FACTOR;
            o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

            Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
            if (o->Position[2] < Height)
            {
                o->Position[2] = Height;
                o->Gravity     = -o->Gravity * 0.3f;
                o->LifeTime -= (2) * FPS_ANIMATION_FACTOR;
            }

            VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
        }
    }
    return true;
}

// MODEL_XMAS2008_SNOWMAN_BODY

bool Move_MODEL_XMAS2008_SNOWMAN_BODY(OBJECT* o, int index, float Luminosity)
{
    {
        BMD* b = &Models[o->Type];
        b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 5.f, o->Position,
                         o->Angle);
    }
    return true;
}

// MODEL_DOPPELGANGER_SLIME_CHIP

bool Move_BITMAP_FIRECRACKERRISE(OBJECT* o, int index, float Luminosity)
{
    if (0 == ((int)o->LifeTime % 5) && (0 == (rand() % 3)))
    {
        CreateEffectFpsChecked(BITMAP_FIRECRACKER, o->Position, o->Angle, o->Light);
    }
    return true;
}

// BITMAP_FIRECRACKER

bool Move_BITMAP_FIRECRACKER(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (1 == o->LifeTime)
    {
        int iSubType = rand() % 30;
        Vector((rand() % 3) * .3f + .4f, (rand() % 4) * .1f, .0f, Light);
        //for ( int j = 0; j < 200; ++j)
        for (int j = 0; j < 80 * FPS_ANIMATION_FACTOR; ++j)
        {
            CreateParticleFpsChecked(BITMAP_FIRECRACKER, o->Position, o->Angle, Light, iSubType);
        }
        PlayBuffer(SOUND_FIRECRACKER2, o);
    }
    CreateParticleFpsChecked(BITMAP_FIRECRACKER, o->Position, o->Angle, o->Light, -1);
    Vector(Luminosity * .4f, Luminosity * 0.3f, Luminosity * 0.2f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);
    return true;
}

// BITMAP_FIRECRACKER0001

bool Move_BITMAP_FIRECRACKER0001(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    {
        if ((int)o->LifeTime == 1 || (int)o->LifeTime == 9 || (int)o->LifeTime == 17 || (int)o->LifeTime == 24 ||
            (int)o->LifeTime == 31)
        {
            Vector(o->Position[0] + (rand() % 200 - 100), o->Position[1] + (rand() % 200 - 100), o->Position[2],
                   Position);
            CreateJointFpsChecked(BITMAP_JOINT_SPIRIT, Position, Position, o->Angle, 25, o, 1.f, -1, o->SubType);
        }
    }
    return true;
}

// BITMAP_FIRECRACKER0002

bool Move_BITMAP_FIRECRACKER0002(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    {
        if (Render::Effects::VisualChance(5))
        {
            vec3_t vLight;
            Vector(0.3f + (rand() % 700) * 0.001f, 0.3f + (rand() % 700) * 0.001f, 0.3f + (rand() % 700) * 0.001f,
                   vLight);
            Vector(o->Position[0] + (rand() % 300 - 150), o->Position[1] + (rand() % 300 - 150), o->Position[2],
                   Position);
            float fScale = 0.5f + (rand() % 5) * 0.1f;
            CreateEffectFpsChecked(BITMAP_FIRECRACKER0003, Position, o->Angle, vLight, 0, o, -1, 0, 0, 0, fScale);
        }
    }
    return true;
}

// BITMAP_FIRECRACKER0003

bool Move_BITMAP_FIRECRACKER0003(OBJECT* o, int index, float Luminosity)
{
    {
        int iFrame;
        if (o->LifeTime > 15 - 8)
        {
            iFrame = (15 - o->LifeTime) / 8.0f * 7;
            if (iFrame >= 7)
                iFrame = 6;

            if (iFrame == 2)
            {
                // 					CreateSprite(BITMAP_DS_SHOCK, o->Position, o->Scale*1.5f, o->Light, o);
            }
        }
        else
        {
            iFrame = 6;
            o->Position[2] -= (1.0f) * FPS_ANIMATION_FACTOR;
            o->Light[0] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
            o->Scale *= pow(1.02f, FPS_ANIMATION_FACTOR);
        }
        CreateSprite(BITMAP_FIRECRACKER0001 + iFrame, o->Position, o->Scale, o->Light, o, o->Angle[2]);
    }
    return true;
}

// BITMAP_SWORD_FORCE

bool Move_BITMAP_EVENT_CLOUD(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 1)
        {
            o->Scale *= pow(1.08f, FPS_ANIMATION_FACTOR);
            if (o->Scale > 5)
            {
                o->Scale = 5.0f;
            }
            o->Angle[0] = -(int)WorldTime * 0.5f;
            VectorScale(o->Light, 0.9f, o->Light);
        }
        else
        {
            o->Scale *= pow(1.08f, FPS_ANIMATION_FACTOR);
            if (o->Scale > 3)
            {
                o->Scale = 3.0f;
            }
            o->Angle[0] = -(int)WorldTime * 0.5f;
            VectorScale(o->Light, 0.9f, o->Light);
        }
    }
    return true;
}

// MODEL_WINDFOCE
}
