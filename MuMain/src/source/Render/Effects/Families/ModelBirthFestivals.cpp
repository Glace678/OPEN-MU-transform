// 职责：处理该视觉族的出生或固定步动作。
// 入口：Festivals。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/EffectPresentation.h"
#include "Render/Effects/ModelPresentation.h"
#include "Render/Effects/TickEmissions.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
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
#include "ModelBirth.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelBirth::OnModelButterfly01()
{
    if (SceneFlag == CHARACTER_SCENE)
        o->HiddenMesh = -2;
    o->LifeTime    = 250;
    o->Velocity    = 0.3f;
    o->LightEnable = false;
    o->Kind        = rand() % 2;

    Vector(0.f, -5.f * o->Owner->Scale, 0.f, o->Direction);

    if (o->SubType == 3)
        o->Scale = 0.9f;
    else
        o->Scale = 0.25f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelXmas2008SnowmanHead()
{
    {
        o->LifeTime = 50;
        o->Scale    = 1.3f;

        o->Angle[2] = o->Owner->Angle[2];
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = 5.0f;
        vec3_t p;
        Vector((float)(rand() % 10 - 5) * 0.1f, (float)(rand() % 60 - 40) * 0.1f, 0.0f, p);
        VectorScale(p, 1.3f, p);
        VectorRotate(p, Matrix, o->Direction);
        o->m_iAnimation = rand() % 3;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelXmas2008SnowmanBody()
{
    {
        o->LifeTime = 50;
        o->Scale    = 1.3f;
        o->Velocity = 1.2f;

        o->PKKey        = -1;
        o->Direction[0] = o->Owner->Direction[0];
        o->Direction[1] = o->Owner->Direction[1];
        o->Direction[2] = o->Owner->Direction[2];
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFirecrackerrise()
{
    ZeroMemory(o->Angle, sizeof(o->Angle));
    o->Position[2] = 100.0f;
    o->LifeTime    = 15 * 5;
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFirecracker()
{
    Vector(1.0f, 1.0f, 1.0f, o->Light);
    Vector((float)(rand() % 9 - 4), (float)(rand() % 9 - 4), 26.f, o->Direction);

    if (o->SubType == 1)
        o->LifeTime = 4 + (rand() % 3);
    else
        o->LifeTime = 12;

    PlayBuffer(SOUND_FIRECRACKER1, o);
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFirecracker0001()
{
    {
        o->LifeTime = 31;
        Vector(0, 0, 0.f, o->Direction);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFirecracker0002()
{
    {
        o->LifeTime = 30;

        CreateParticle(BITMAP_EXPLOTION_MONO, o->Position, o->Angle, o->Light, 0, 0.6f);

        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);
        for (int i = 0; i < 60; i++)
        {
            CreateParticle(BITMAP_SPARK + 1, o->Position, o->Angle, vLight, 27);
        }

        for (int i = 0; i < 30; i++)
        {
            CreateParticle(BITMAP_SPARK + 1, o->Position, o->Angle, vLight, 28);
        }

        Vector(o->Position[0] + (rand() % 100 - 50), o->Position[1] + (rand() % 100 - 50), o->Position[2], Position);
        CreateSprite(BITMAP_DS_SHOCK, Position, rand() % 10 * 0.1f + 1.5f, o->Light, o);

        for (int i = 0; i < 60; i++)
        {
            Vector(0.3f + (rand() % 700) * 0.001f, 0.3f + (rand() % 700) * 0.001f, 0.3f + (rand() % 700) * 0.001f,
                   vLight);
            CreateParticle(BITMAP_SHINY, o->Position, o->Angle, vLight, 6);
        }

        if (o->SubType == 1)
        {
            CreateEffect(MODEL_HALLOWEEN_CANDY_STAR, o->Position, o->Angle, vLight, 1);
            CreateEffect(rand() % 4 + MODEL_XMAS_EVENT_BOX, o->Position, o->Angle, vLight, 0, o);
            CreateEffect(rand() % 4 + MODEL_XMAS_EVENT_BOX, o->Position, o->Angle, vLight, 0, o);
        }

        PlayBuffer(SOUND_XMAS_FIRECRACKER, o);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFirecracker0003()
{
    {
        o->LifeTime = 15;
        o->Angle[2] = rand() % 360;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelHalloweenEx()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 0;
            int iEffectType;
            for (int i = 0; i < 24; ++i)
            {

                iEffectType = rand() % 8;
                switch (iEffectType)
                {
                    case 0:
                        iEffectType = MODEL_HALLOWEEN_CANDY_BLUE;
                        break;
                    case 1:
                        iEffectType = MODEL_HALLOWEEN_CANDY_ORANGE;
                        break;
                    case 2:
                        iEffectType = MODEL_HALLOWEEN_CANDY_YELLOW;
                        break;
                    case 3:
                        iEffectType = MODEL_HALLOWEEN_CANDY_RED;
                        break;
                    case 4:
                        iEffectType = MODEL_HALLOWEEN_CANDY_HOBAK;
                        break;
                    case 5:
                        iEffectType = MODEL_HALLOWEEN_CANDY_STAR;
                        break;
                    case 6:
                        iEffectType = MODEL_HALLOWEEN_CANDY_HOBAK;
                        break;
                    case 7:
                        iEffectType = MODEL_HALLOWEEN_CANDY_STAR;
                        break;
                }

                CreateEffect(iEffectType, o->Position, o->Angle, o->Light, 0);
            }
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelHalloweenCandyBlue()
{
    {
        if (o->SubType == 0)
        {
            if (o->Type == MODEL_HALLOWEEN_CANDY_HOBAK)
                o->Scale = 2.0f + (rand() % 10 - 5) * 0.02f;
            else if (o->Type == MODEL_HALLOWEEN_CANDY_STAR)
                o->Scale = 2.0f + (rand() % 10 - 5) * 0.02f;
            else
                o->Scale = 0.6f + (rand() % 10 - 5) * 0.02f;
            o->LifeTime = rand() % 10 + 50;
            o->Angle[0] = (float)(rand() % 360);
            o->Angle[1] = (float)(rand() % 360);
            o->Angle[2] = (float)(rand() % 360);
            AngleMatrix(o->Angle, Matrix);
            o->Gravity = (float)(rand() % 10 + 10);
            vec3_t p;
            Vector((float)(rand() % 60 - 30) * 0.1f, (float)(rand() % 60 - 30) * 0.1f, 0.f, p);
            VectorScale(p, 2.0f, p);
            VectorRotate(p, Matrix, o->Direction);
            o->m_iAnimation = rand() % 3;
        }
        else if (o->SubType == 1)
        {
            o->Scale    = 2.0f + (rand() % 10 - 5) * 0.02f;
            o->LifeTime = rand() % 10 + 40;
            o->Angle[0] = (float)(rand() % 360);
            o->Angle[1] = (float)(rand() % 360);
            o->Angle[2] = (float)(rand() % 360);
            AngleMatrix(o->Angle, Matrix);
            o->Gravity = (float)(rand() % 10 + 10);
            vec3_t p;
            Vector((float)(rand() % 60 - 30) * 0.1f, (float)(rand() % 60 - 30) * 0.1f, -1.f, p);
            VectorScale(p, 1.5f, p);
            VectorRotate(p, Matrix, o->Direction);
            o->m_iAnimation = rand() % 3;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelXmasEventBox()
{
    {
        o->Scale = 0.7f + (rand() % 10 - 5) * 0.02f;
        if (o->Type == MODEL_XMAS_EVENT_BOX)
        {
            o->Scale += (0.3f) * FPS_ANIMATION_FACTOR;
        }
        o->LifeTime = rand() % 10 + 50;
        o->Angle[0] = (float)(rand() % 360);
        o->Angle[1] = (float)(rand() % 360);
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = (float)(rand() % 5 + 15);
        vec3_t vPos;
        Vector((float)(rand() % 60 - 30) * 0.1f, (float)(rand() % 60 - 30) * 0.1f, -1.f, vPos);
        VectorScale(vPos, 1.5f, vPos);
        VectorRotate(vPos, Matrix, o->Direction);
        o->m_iAnimation = rand() % 3;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelXmasEventIceheart()
{
    {
        o->Scale    = 4.0f + (rand() % 10 - 5) * 0.02f;
        o->LifeTime = 100;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelNewyearsdayEventBeksulki()
{
    {
        if (o->Type == MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_GREEN)
        {
            if (Render::Effects::VisualChance(2))
                o->Type = MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_RED;
        }
        else if (o->Type == MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_RED)
        {
            if (Render::Effects::VisualChance(2))
                o->Type = MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_GREEN;
        }

        o->LifeTime = rand() % 10 + 50;
        o->Scale    = 1.6f + (rand() % 10 - 5) * 0.02f;

        if (o->Type == MODEL_NEWYEARSDAY_EVENT_BEKSULKI)
        {
            o->Scale = 2.5f + (rand() % 10 - 5) * 0.02f;
        }
        if (o->Type == MODEL_NEWYEARSDAY_EVENT_CANDY)
        {
            o->Scale = 3.0f + (rand() % 10 - 5) * 0.02f;
        }
        else if (o->Type == MODEL_NEWYEARSDAY_EVENT_PIG)
        {
            o->Scale = 1.0f + (rand() % 10 - 5) * 0.02f;
        }

        o->Angle[0] = (float)(rand() % 360);
        o->Angle[1] = (float)(rand() % 360);
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = (float)(rand() % 10 + 10);
        vec3_t p;
        Vector((float)(rand() % 10 - 5) * 0.1f, (float)(rand() % 60 - 40) * 0.1f, 0.0f, p);
        VectorScale(p, 1.3f, p);
        VectorRotate(p, Matrix, o->Direction);
        o->m_iAnimation = rand() % 3;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelMoonharvestMoon()
{
    if (o->SubType == 0)
    {
        o->Alpha        = 0.6f;
        o->LifeTime     = 70;
        o->m_iAnimation = 0;
        VectorCopy(Position, o->Position);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 50;
        VectorCopy(o->Angle, o->Direction);
        Vector(0.f, 0.f, 0.f, o->Angle);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 1;
        VectorCopy(Position, o->Position);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelMoonharvestGam()
{
    {
        o->LifeTime = rand() % 10 + 50;
        if (o->Type == MODEL_MOONHARVEST_GAM)
        {
            o->Scale = 0.5f + (rand() % 10 - 5) * 0.02f;
        }
        else
        {
            o->Scale = 0.8f + (rand() % 10 - 5) * 0.02f;
        }
        o->Angle[0] = (float)(rand() % 360);
        o->Angle[1] = (float)(rand() % 360);
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = (float)(rand() % 10 + 10);
        vec3_t p;
        Vector((float)(rand() % 10 - 5) * 0.1f, (float)(rand() % 60 - 30) * 0.1f, 0.0f, p);
        VectorScale(p, 1.2f, p);
        VectorRotate(p, Matrix, o->Direction);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapEventCloud()
{
    {
        o->Scale    = Scale;
        o->LifeTime = 30;
        VectorCopy(Light, o->Light);
        if (o->SubType == 1)
        {
            o->LifeTime = 30;
        }
    }
    return Outcome::Done;
}
}
