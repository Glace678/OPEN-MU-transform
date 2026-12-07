// 职责：处理该视觉族的出生或固定步动作。
// 入口：Environment。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/HandAttachment.h"
#include "Render/Effects/BillboardStream.h"
#include "Render/Models/BoneManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "Network/Server/WSclient.h"
#include "World/MapInfra/MapManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Effects/ParticleDrawOrder.h"
#include "Render/Core/RenderConfig.h"
#include "Scenes/MainScene.h"
#include "ParticleMotion.h"
bool          InitializeAgAdditionParticle(PARTICLE*, vec3_t);
void          HandPosition(PARTICLE*);
extern vec3_t g_vParticleWind, g_vParticleWindVelo;

namespace EffectFamilies
{
Outcome ParticleMotion::OnBitmapEffect()
{
    if (o->LifeTime >= 10)
    {
        if (o->SubType == 2)
        {
            o->Light[0] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
        }
        else
        {
            o->Light[0] *= powf(1.16f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.16f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.16f, FPS_ANIMATION_FACTOR);
        }
    }
    else
    {
        if (o->SubType == 2)
        {
            o->Light[0] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
        }
        else
        {
            o->Light[0] *= powf(1.0f / (1.16f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.16f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.16f), FPS_ANIMATION_FACTOR);
        }
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapFlower01()
{
    if (o->Frame == 0)
    {
        if (o->SubType == 0)
        {
            o->Velocity[0] += ((float)(rand() % 32 - 16) * 0.1f) * FPS_ANIMATION_FACTOR;
            o->Velocity[1] += ((float)(rand() % 32 - 16) * 0.1f) * FPS_ANIMATION_FACTOR;
            o->Velocity[2] += ((float)(rand() % 32 - 16) * 0.1f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 1)
        {
            o->Velocity[0] += ((float)(rand() % 8 - 4) * 0.05f) * FPS_ANIMATION_FACTOR;
            o->Velocity[1] += ((float)(rand() % 8 - 4) * 0.05f) * FPS_ANIMATION_FACTOR;
            o->Velocity[2] -= ((float)(rand() % 8) * 0.05f) * FPS_ANIMATION_FACTOR;
        }
        VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    }
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        Vector(0.f, 0.f, 0.f, o->Velocity);
        o->Frame = 1;
    }
    o->Rotation += (rand() % 16) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapBlueBlur()
{
    switch (o->SubType)
    {
        case 1:
        case 0:
            Luminosity = (float)(o->LifeTime) / 20.f;
            Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, o->Light);
            if (o->SubType == 1)
            {
                o->Scale += FPS_ANIMATION_FACTOR * 0.19f;
                o->Position[2] += (5.00f) * FPS_ANIMATION_FACTOR;
            }
            else
                o->Scale += FPS_ANIMATION_FACTOR * 0.05f;

            break;
    }
    return Outcome::Done;
}

void ParticleMotion::HandleLight2WhenSubTypeIs7()
{
    o->TurningForce[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

    o->Position[0] += (o->TurningForce[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->TurningForce[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->TurningForce[2]) * FPS_ANIMATION_FACTOR;

    o->Angle[0] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    o->Angle[1] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.04f;
    o->TexType = BITMAP_LIGHT;
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
    }
    if (o->LifeTime < 20)
    {
        o->TurningForce[0] *= powf(0.6f, FPS_ANIMATION_FACTOR);
        o->TurningForce[1] *= powf(0.6f, FPS_ANIMATION_FACTOR);
    }
    Vector(o->Alpha * o->Light[0], o->Alpha * o->Light[1], o->Alpha * o->Light[2], o->Light);

    if (o->Alpha < 0)
    {
        o->Live = false;
    }

    o->Velocity[0] += (0.05f) * FPS_ANIMATION_FACTOR;
    o->Velocity[1] += (0.05f) * FPS_ANIMATION_FACTOR;

    o->Rotation += (2.0f) * FPS_ANIMATION_FACTOR;

    Luminosity = (float)(o->LifeTime) / 8.f * 0.02f;
    o->Light[0] += (Luminosity)*FPS_ANIMATION_FACTOR;
    o->Light[1] += (Luminosity)*FPS_ANIMATION_FACTOR;
    o->Light[2] += (Luminosity)*FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleLight2WhenSubTypeIs5()
{
    o->TurningForce[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

    o->Position[0] += (o->TurningForce[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->TurningForce[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->TurningForce[2]) * FPS_ANIMATION_FACTOR;

    o->Angle[0] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    o->Angle[1] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.04f;
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
    }
    if (o->LifeTime < 20)
    {
        o->TurningForce[0] *= powf(0.6f, FPS_ANIMATION_FACTOR);
        o->TurningForce[1] *= powf(0.6f, FPS_ANIMATION_FACTOR);
    }
    Vector(o->Alpha * 1.0f, o->Alpha * 0.0f, o->Alpha * 0.6f, o->Light);

    if (o->Alpha < 0 || !o->Target->Live)
        o->Live = false;
    VectorSubtract(o->Position, o->StartPosition, o->Position);
    VectorCopy(o->Target->Position, o->StartPosition);
    VectorAdd(o->Position, o->StartPosition, o->Position);
    o->Velocity[0] += (0.05f) * FPS_ANIMATION_FACTOR;
    o->Velocity[1] += (0.05f) * FPS_ANIMATION_FACTOR;

    o->Rotation += (1.0f) * FPS_ANIMATION_FACTOR;
}

Outcome ParticleMotion::OnBitmapLight2()
{
    if (o->SubType == 3)
    {
        o->Gravity += 0.2f * FPS_ANIMATION_FACTOR;

        //o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Scale -= 0.03f * FPS_ANIMATION_FACTOR;

        if (o->Scale < 0 || !o->Target->Live)
            o->Live = false;
        VectorSubtract(o->Position, o->StartPosition, o->Position);
        VectorCopy(o->Target->Position, o->StartPosition);
        VectorAdd(o->Position, o->StartPosition, o->Position);
    }
    else if (o->SubType == 5)
    {
        HandleLight2WhenSubTypeIs5();
    }
    else if (o->SubType == 6)
    {
        o->TurningForce[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

        o->Position[0] += (o->TurningForce[0]) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (o->TurningForce[1]) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (o->TurningForce[2]) * FPS_ANIMATION_FACTOR;

        o->Angle[0] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        o->Angle[1] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        o->Scale += FPS_ANIMATION_FACTOR * 0.04f;
        if (o->LifeTime < 10)
        {
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
        }
        if (o->LifeTime < 20)
        {
            o->TurningForce[0] *= powf(0.6f, FPS_ANIMATION_FACTOR);
            o->TurningForce[1] *= powf(0.6f, FPS_ANIMATION_FACTOR);
        }
        Vector(o->Alpha * 1.0f, o->Alpha * 1.0f, o->Alpha * 1.0f, o->Light);

        if (o->Alpha < 0)
        {
            o->Live = false;
        }

        o->Velocity[0] += (0.05f) * FPS_ANIMATION_FACTOR;
        o->Velocity[1] += (0.05f) * FPS_ANIMATION_FACTOR;

        o->Rotation += (2.0f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 7)
    {
        HandleLight2WhenSubTypeIs7();
    }
    else
    {
        Luminosity = (float)(o->LifeTime) / 8.f * 0.02f;
        o->Light[0] += (Luminosity)*FPS_ANIMATION_FACTOR;
        o->Light[1] += (Luminosity)*FPS_ANIMATION_FACTOR;
        o->Light[2] += (Luminosity)*FPS_ANIMATION_FACTOR;
        o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Scale -= 0.1f * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapBubble()
{
    switch (o->SubType)
    {
        case 0:
            // Advance the pop/wobble atlas tile at a constant ~25 tiles/sec
            // (Render::Effects::VisualChance(1) is every frame at factor=1) so the bubble cycle
            // does not strobe faster on high-refresh screens.
            if (Render::Effects::VisualChance(1))
                o->Frame++;
            o->Position[0] += (float)(rand() % 20 - 10) * 2.5f * o->Scale * FPS_ANIMATION_FACTOR;
            o->Position[1] += (float)(rand() % 20 - 10) * 2.5f * o->Scale * FPS_ANIMATION_FACTOR;
            o->Position[2] += (float)(rand() % 20 + 10) * 2.5f * o->Scale * FPS_ANIMATION_FACTOR;
            break;

        case 1:
            if (Render::Effects::VisualChance(1))
                o->Frame++;
            o->Position[0] += (float)(rand() % 30 - 15) * 1.f * o->Scale * FPS_ANIMATION_FACTOR;
            o->Position[1] += (float)(rand() % 30 - 15) * 1.f * o->Scale * FPS_ANIMATION_FACTOR;
            o->Position[2] += (float)(rand() % 20 + 10) * 0.3f * o->Scale * FPS_ANIMATION_FACTOR;
            o->Scale += FPS_ANIMATION_FACTOR * 0.002f;
            break;

        case 2:
            o->Position[0];  // += (float)(rand()%30-15)*1.f*o->Scale;
            o->Position[1];  // += (float)(rand()%30-15)*1.f*o->Scale;
            o->Position[2] += (float)(rand() % 20 + 10) * 0.3f * FPS_ANIMATION_FACTOR;
            o->Scale += FPS_ANIMATION_FACTOR * 0.005f;
            break;

        case 3:
            if (Render::Effects::VisualChance(1))
                o->Frame++;
            o->Position[0] += (float)(rand() % 20 - 10) * 2.5f * o->Gravity * FPS_ANIMATION_FACTOR;
            o->Position[1] += (float)(rand() % 20 - 10) * 2.5f * o->Gravity * FPS_ANIMATION_FACTOR;
            o->Position[2] += (float)(rand() % 20 + 10) * 2.5f * o->Gravity * FPS_ANIMATION_FACTOR;
            break;
        case 4:
            o->Position[0];  // += (float)(rand()%30-15)*1.f*o->Scale;
            o->Position[1];  // += (float)(rand()%30-15)*1.f*o->Scale;
            o->Position[2] += (float)(rand() % 20 + 10) * 0.3f * FPS_ANIMATION_FACTOR;
            o->Scale += FPS_ANIMATION_FACTOR * 0.005f;
            if (o->Position[2] > 350)
            {
                o->Position[2] = 350;
                o->LifeTime    = 0;
            }
            break;
        case 5:
            if (Render::Effects::VisualChance(1))
                o->Frame++;
            o->Position[0] += (float)(rand() % 20 - 10) * 2.5f * o->Scale * FPS_ANIMATION_FACTOR;
            o->Position[1] += (float)(rand() % 20 - 10) * 2.5f * o->Scale * FPS_ANIMATION_FACTOR;
            o->Position[2] += (float)(rand() % 20 + 10) * 2.5f * o->Scale * FPS_ANIMATION_FACTOR;
            if (o->Position[2] > 550)
                o->Live = false;
            break;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapExplotionMono()
{
    o->Frame = (20 - o->LifeTime) / 2;
    if (o->SubType == 2)
    {
        float Life = 0;
        if (o->LifeTime > 10)
            Life = (o->LifeTime - 10) * FPS_ANIMATION_FACTOR;
        else
            Life = 1;
        o->Frame = (20 - Life) / 2;
        vec3_t p, Angle;
        if ((int)o->LifeTime == 20)
        {
            o->LifeTime = 19.9f;
            for (int j = 0; j < 18; j++)
            {
                Vector(0.f, 200.f, 0.f, p);
                Vector(0.f, 0.f, j * 20.f, Angle);
                AngleMatrix(Angle, Matrix);
                VectorRotate(p, Matrix, Position);
                VectorAdd(Position, o->Position, Position);
                Vector(1.f, 1.0f, 1.0f, Light);
                CreateParticle(BITMAP_SMOKE, Position, o->Angle, Light, 35, 2.5f);

                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_EXPLOTION, Position, o->Angle, Light, 1);
            }
        }
        else if ((int)o->LifeTime == 10)
        {
            o->LifeTime = 9.9f;
            for (int j = 0; j < 18; j++)
            {
                Vector(0.f, 400.f, 0.f, p);
                Vector(0.f, 0.f, j * 20.f, Angle);
                AngleMatrix(Angle, Matrix);
                VectorRotate(p, Matrix, Position);
                VectorAdd(Position, o->Position, Position);
                Vector(0.6f, 0.6f, 0.6f, Light);
                CreateParticle(BITMAP_SMOKE, Position, o->Angle, Light, 35, 2.5f);
                CreateParticle(BITMAP_EXPLOTION, Position, o->Angle, Light, 1);
            }
        }
        else if ((int)o->LifeTime == 1)
        {
            o->LifeTime = 0.99f;
            for (int j = 0; j < 18; j++)
            {
                Vector(0.f, 600.f, 0.f, p);
                Vector(0.f, 0.f, j * 20.f, Angle);
                AngleMatrix(Angle, Matrix);
                VectorRotate(p, Matrix, Position);
                VectorAdd(Position, o->Position, Position);
                Vector(0.3f, 0.3f, 0.3f, Light);
                CreateParticle(BITMAP_SMOKE, Position, o->Angle, Light, 35, 2.5f);
                CreateParticle(BITMAP_EXPLOTION, Position, o->Angle, Light, 1);
            }
        }
    }
    if (o->SubType != 1)
    {
        Luminosity = (float)(o->LifeTime) / 20.f;
        Vector(Luminosity * 0.5f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapExplotion1()
{
    o->Frame = (12 - o->LifeTime) / 3;
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapLeafTotemgolem()
{
    {
        o->Velocity[2] += o->Gravity * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + 20;
        if (o->Position[2] <= Height)
        {
            Vector(0, 0, 0, o->Velocity);
            o->Position[2] = Height;
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.05f;
            Vector(o->Alpha, o->Alpha, o->Alpha, o->Light);
        }
        else
        {
            o->Scale += FPS_ANIMATION_FACTOR * 0.01f;
        }
    }
    return Outcome::Done;
}

void ParticleMotion::HandleClud64WhenSubTypeIs6()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.2f;
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 2 + 3) * 0.1f;
    }
    else
    {
        o->Alpha = 1.0f;
    }

    if (o->Alpha < 0.1f)
        o->Live = false;
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    if (o->Scale > 0)
    {
        o->Scale -= (rand() % 5 + 55) * 0.001f * FPS_ANIMATION_FACTOR;
    }
    else if (o->Scale < 0.1f)
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    VectorSubtract(o->Position, o->StartPosition, o->Position);
    if (o->Target != nullptr)
    {
        VectorCopy(o->Target->Position, o->StartPosition);
    }
    VectorAdd(o->Position, o->StartPosition, o->Position);
}

void ParticleMotion::HandleClud64WhenSubTypeIs7()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
        VectorScale(o->Light, 0.9f, o->Light);
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (float)(rand() % 20) * 0.005f;
    }

    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Scale += ((float)(rand() % 10) * 0.01f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleClud64WhenSubTypeIs8()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
        VectorScale(o->Light, 0.9f, o->Light);
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (float)(rand() % 20) * 0.005f;
    }

    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Scale += ((float)(rand() % 10) * 0.01f) * FPS_ANIMATION_FACTOR;
}

Outcome ParticleMotion::HandleClud64WhenSubTypeIs10()
{
    o->Scale -= (rand() % 5 + 15) * 0.0016f * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;

    if (o->Scale < 0 || o->Target == nullptr || !o->Target->Live)
    {
        o->Live = false;
        return Outcome::Done;
    }
    VectorSubtract(o->Position, o->StartPosition, o->Position);
    VectorCopy(o->Target->Position, o->StartPosition);
    VectorAdd(o->Position, o->StartPosition, o->Position);

    return Outcome::Resume;
}

void ParticleMotion::HandleClud64WhenSubTypeIs1OrSubTypeIs2()
{
    o->Scale += FPS_ANIMATION_FACTOR * 0.5f;

    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.05f)
        o->Live = false;
}

void ParticleMotion::HandleClud64WhenSubTypeIs3()
{
    o->Scale += FPS_ANIMATION_FACTOR * 0.08f;

    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.05f)
        o->Live = false;
}

Outcome ParticleMotion::OnBitmapClud64()
{
    {
        if (o->SubType == 0)
        {
            Luminosity = (float)(o->LifeTime) / 10.f;
            Vector(Luminosity, Luminosity, Luminosity, o->Light);
            o->Gravity -= 0.01f * FPS_ANIMATION_FACTOR;
            o->Position[2] -= o->Gravity * FPS_ANIMATION_FACTOR;
            o->Scale -= 0.03f * FPS_ANIMATION_FACTOR;
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.05f;
        }
        else if (o->SubType == 1 || o->SubType == 2)
        {
            HandleClud64WhenSubTypeIs1OrSubTypeIs2();
        }
        else if (o->SubType == 3)
        {
            HandleClud64WhenSubTypeIs3();
        }
        else if (o->SubType == 5)
        {
            o->Scale += FPS_ANIMATION_FACTOR * 0.08f;

            o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);

            if (o->Light[0] <= 0.05f)
                o->Live = false;
        }
        else if (o->SubType == 6)
        {
            HandleClud64WhenSubTypeIs6();
        }
        else if (o->SubType == 7)
        {
            HandleClud64WhenSubTypeIs7();
        }
        else if (o->SubType == 8)
        {
            HandleClud64WhenSubTypeIs8();
        }
        else if (o->SubType == 9)
        {
            o->Scale *= powf(0.98f + ((float)(rand() % 20 - 10) * 0.002f), FPS_ANIMATION_FACTOR);

            o->Light[0] *= powf(0.95f + ((float)(rand() % 20 - 10) * 0.002f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(0.95f + ((float)(rand() % 20 - 10) * 0.002f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(0.95f + ((float)(rand() % 20 - 10) * 0.002f), FPS_ANIMATION_FACTOR);
            o->Alpha *= powf(0.95f + ((float)(rand() % 20 - 10) * 0.002f), FPS_ANIMATION_FACTOR);
        }
        else if (o->SubType == 10)
        {
            if (const auto result = HandleClud64WhenSubTypeIs10(); result != Outcome::Resume)
                return result;
        }
        if (o->SubType == 11)
        {
            Luminosity = (float)(o->LifeTime) / 10.f;
            Vector(Luminosity, Luminosity, Luminosity, o->Light);
            o->Gravity -= 0.01f * FPS_ANIMATION_FACTOR;
            o->Position[2] -= o->Gravity * FPS_ANIMATION_FACTOR;
            o->Scale -= 0.03f * FPS_ANIMATION_FACTOR;
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.05f;
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapLight3()
{
    {
        if (o->SubType == 0)
        {
            float _Angle   = (o->Velocity[0] + o->LifeTime) * 0.1f;
            o->Position[0] = o->StartPosition[0] + sinf(_Angle) * 35.f;
            o->Position[1] = o->StartPosition[1] - cosf(_Angle) * 35.f;
            o->Position[2] += o->Gravity * 0.1f * FPS_ANIMATION_FACTOR;
            o->Scale -= FPS_ANIMATION_FACTOR * 0.001f;
        }
#ifdef PJH_ADD_PANDA_PET
        else if (o->SubType == 1)
        {
            o->Scale = sinf(o->LifeTime * 2.f * (Q_PI / 180.f));
        }
#endif  //PJH_ADD_PANDA_PET
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapLight1()
{
    if (o->SubType == 2)
    {
        o->Scale *= powf(0.92f, FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 3)
    {
        o->Scale *= powf(1.3f, FPS_ANIMATION_FACTOR);
        o->Light[0] *= powf(0.9f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(0.9f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(0.9f, FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 5;
        o->Light[0] *= powf(0.7f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(0.7f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(0.7f, FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 4)
    {
    }
    else
    {
        o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Position[1] -= (1.f) * FPS_ANIMATION_FACTOR;
        o->Gravity += (1.f) * FPS_ANIMATION_FACTOR;
        o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapBlood()
{
    o->Frame = (12 - o->LifeTime) / 3;
    //o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    //o->Gravity -= 1.5f;
    VectorScale(o->Velocity, 0.95f, o->Velocity);
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    return Outcome::Done;
}

void ParticleMotion::HandleShinyWhenSubTypeIs9()
{
    o->Light[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] < 0.2f)
    {
        o->Live = false;
    }

    o->StartPosition[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    if (o->LifeTime < 60 && Render::Effects::VisualChance(2))
    {
        o->Scale = 0;
    }
    else
    {
        o->Scale = o->StartPosition[0];
    }

    if (o->LifeTime < 60)
    {
        o->Velocity[0] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
        o->Velocity[1] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
        o->Velocity[2] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);

        o->Position[2] -= ((o->Gravity * 0.1f)) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.5f) * FPS_ANIMATION_FACTOR;

        if (Render::Effects::VisualChance(5))
        {
            Position[0] = o->Position[0] + rand() % 40 - 20;
            Position[1] = o->Position[1] + rand() % 40 - 20;
            Position[2] = o->Position[2];
            Vector(0.8f + (rand() % 200) * 0.001f, 0.5f + (rand() % 200) * 0.001f, 0.1f + (rand() % 100) * 0.001f,
                   Light);
            CreateParticle(BITMAP_SHINY, Position, o->Angle, Light, 8);
        }
    }
}

void ParticleMotion::HandleShinyWhenSubTypeIs6()
{
    o->Light[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] < 0.2f)
    {
        o->Live = false;
    }

    o->StartPosition[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    if (o->LifeTime < 60 && Render::Effects::VisualChance(2))
    {
        o->Scale = 0;
    }
    else
    {
        o->Scale = o->StartPosition[0];
    }

    if (o->LifeTime < 60)
    {
        o->Velocity[0] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
        o->Velocity[1] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
        o->Velocity[2] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);

        o->Position[2] -= ((o->Gravity * 0.1f)) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.5f) * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleShinyWhenSubTypeIs8()
{
    o->Light[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] < 0.2f)
    {
        o->Live = false;
    }

    o->StartPosition[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
    if (o->LifeTime < 60 && Render::Effects::VisualChance(2))
    {
        o->Scale = 0;
    }
    else
    {
        o->Scale = o->StartPosition[0];
    }

    if (o->LifeTime < 60)
    {
        o->Velocity[0] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
        o->Velocity[1] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
        o->Velocity[2] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);

        o->Position[2] -= ((o->Gravity * 0.1f)) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.5f) * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleShinyWhenSubTypeIs4()
{
    o->Rotation += (20.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;

    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;

    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
}

Outcome ParticleMotion::OnBitmapShiny()
{
    if (o->SubType == 2)
    {
        o->Rotation -= (12.f) * FPS_ANIMATION_FACTOR;

        o->Velocity[2] -= ((float)(rand() % 8) * 0.05f) * FPS_ANIMATION_FACTOR;
        VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);

        o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);

        CreateSprite(BITMAP_LIGHT, o->Position, o->Scale / 1.5f, o->Light, NULL);
    }
    else if (o->SubType == 3)
    {
        o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Scale -= FPS_ANIMATION_FACTOR * 0.04f;
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
        if (o->Alpha <= 0.0f)
            o->Live = false;
    }
    else if (o->SubType == 4)
    {
        HandleShinyWhenSubTypeIs4();
    }
    else if (o->SubType == 5)
    {
        o->Rotation += (10.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;

        o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

        o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
    }
    else if (o->SubType == 6)
    {
        HandleShinyWhenSubTypeIs6();
    }
    else if (o->SubType == 7)
    {
        o->Scale = sinf(o->LifeTime * 2.f * (Q_PI / 180.f));
    }
    else if (o->SubType == 8)
    {
        HandleShinyWhenSubTypeIs8();
    }
    else if (o->SubType == 9)
    {
        HandleShinyWhenSubTypeIs9();
    }
    else
    {
        o->Scale = sinf(o->LifeTime * 10.f * (Q_PI / 180.f));
        if (o->SubType == 1)
        {
            o->Scale *= powf(0.75f, FPS_ANIMATION_FACTOR);
            o->Rotation -= (12.f) * FPS_ANIMATION_FACTOR;
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapShiny1()
{
    if (o->SubType == 99)
    {
        VectorCopy(o->Target->Position, o->Position);
        o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
        //                    o->Scale *= powf(0.75f, FPS_ANIMATION_FACTOR);
        o->Rotation -= (1.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        if (o->SubType == 5)
        {
            VectorCopy(o->Target->Angle, o->Angle);
            o->Scale -= FPS_ANIMATION_FACTOR * 0.06f;
            o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
        }
        else
        {
            o->Scale = sinf(o->LifeTime * 5.f * (Q_PI / 180.f)) * 5.f;

            if (o->SubType >= 2)
            {
                o->Scale *= powf(0.75f, FPS_ANIMATION_FACTOR);
                o->Rotation -= (12.f) * FPS_ANIMATION_FACTOR;
            }
            HandPosition(o);
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapShiny2()
{
    o->Scale = sinf(o->LifeTime * 10.f * (Q_PI / 180.f)) * 3.f;
    HandPosition(o);
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapShiny4()
{
    if (o->SubType == 0)
    {
        o->Scale   = sinf(o->LifeTime * 10.f * (Q_PI / 180.f)) * 3.f + 2.f;
        Luminosity = (float)(o->LifeTime) / 5.f;
        Vector(Luminosity, Luminosity, Luminosity, o->Light);
    }
    else if (o->SubType == 1)
    {
        o->Scale = sinf(o->Gravity * (Q_PI / 180.f)) * 3.f + 1.5f;
        o->Gravity += ((15 - o->LifeTime) * 6.f) * FPS_ANIMATION_FACTOR;
        if (o->Gravity > 90.f)
        {
            o->Gravity = 90.f;
        }
        if (o->LifeTime < 6)
        {
            o->Light[0] *= powf(0.5f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(0.5f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(0.5f, FPS_ANIMATION_FACTOR);
        }
    }
    else if (o->SubType == 2)
    {
        o->Scale *= powf(1.1f, FPS_ANIMATION_FACTOR);
        VectorScale(o->Light, 0.9f, o->Light);
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapShiny6()
{
    if (o->SubType == 0)
    {
        o->Rotation += (5.f) * FPS_ANIMATION_FACTOR;
        o->Scale -= FPS_ANIMATION_FACTOR * 0.02f;
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
        if (o->Alpha <= 0.0f)
            o->Live = false;
        o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
        float fLight = (float)(rand() % 10) / 100.0f - 0.05f;
        o->Light[0] += (fLight)*FPS_ANIMATION_FACTOR;
        o->Light[1] += (fLight)*FPS_ANIMATION_FACTOR;
        o->Light[2] += (fLight)*FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
        o->Rotation -= (5.f) * FPS_ANIMATION_FACTOR;
    }

    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapPinLight()
{
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.02f;
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
        if (o->Alpha <= 0.0f)
            o->Live = false;
        if (o->SubType == 1)
        {
            float  Matrix[3][4];
            vec3_t p, vRotated;
            Vector(0.f, -150.f, 0.f, p);
            AngleMatrix(o->Angle, Matrix);
            VectorRotate(p, Matrix, vRotated);
            VectorAddScaled(o->Position, vRotated, o->Position, 0.1f * FPS_ANIMATION_FACTOR);
        }
        else
        {
            o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
        }
        float fLight = (float)(rand() % 10) / 100.0f - 0.05f;
        o->Light[0] += (fLight)*FPS_ANIMATION_FACTOR;
        o->Light[1] += (fLight)*FPS_ANIMATION_FACTOR;
        o->Light[2] += (fLight)*FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapSnowEffect1()
{
    o->Rotation += (20.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;

    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 10)
        o->Scale += FPS_ANIMATION_FACTOR * 0.01f;
    else
        o->Scale -= 0.01f * FPS_ANIMATION_FACTOR;

    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapDsEffect()
{
    o->Rotation += (10.f) * FPS_ANIMATION_FACTOR;

    if (o->Target != NULL)
    {
        if (o->Target->CurrentAction != PLAYER_SANTA_2)
        {
            o->Live = false;
        }
    }
    return Outcome::Done;
}

void ParticleMotion::HandleLightWhen0IsSubTypeOr2IsSubTypeOrSubTypeIs7OrSubTypeIs8()
{
    float  fScale = (0 == o->SubType || o->SubType == 8) ? 0.5f : 4.f;
    vec3_t vRandom;

    if (o->SubType == 7)
    {
        fScale = sinf(WorldTime + o->LifeTime) * 5.f + 10.f;
        o->Position[2] += fScale * FPS_ANIMATION_FACTOR;
    }
    else
    {
        vRandom[0] = ((float)(rand() % 2001 - 1000)) * (0.001f * 0.4f) * FPS_ANIMATION_FACTOR;
        vRandom[1] = ((float)(rand() % 2001 - 1000)) * (0.001f * 0.4f) * FPS_ANIMATION_FACTOR;
        vRandom[2] = 0.f;
        VectorAdd(vRandom, g_vParticleWind, vRandom);
        VectorScale(vRandom, fScale, vRandom);
        VectorAdd(o->Position, vRandom, o->Position);
        o->Position[2] += 5.f * fScale * FPS_ANIMATION_FACTOR;
    }
    if (0 == o->SubType || o->SubType == 8)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.05f;
    }
    else if (o->SubType == 7)
    {

        o->Rotation += (30.f) * FPS_ANIMATION_FACTOR;
    }
    else if (1 == o->SubType)
    {
        o->Scale *= powf(0.98f, FPS_ANIMATION_FACTOR);
    }
    else if (5 == o->SubType)
    {
        o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);
    }
    else
    {
        o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);
    }
    if (o->SubType == 7)
    {
        if (o->LifeTime < 10)
        {
            o->Light[0] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
        }
    }
    else
    {
        Vector(o->Scale, o->Scale, o->Scale, o->Light);
    }
    if (1 == o->SubType)
    {
        Vector(0.3f * o->Scale, 0.3f * o->Scale, 0.3f * o->Scale, o->Light);
    }
    if (5 == o->SubType)
    {
        Vector(0.3f * o->Scale, 0.3f * o->Scale, 0.3f * o->Scale, o->Light);
    }
    if (((0 == o->SubType || o->SubType == 8) && o->Scale <= 0.1f) || (o->SubType == 7 && o->Scale <= 0.1f) ||
        (2 == o->SubType && o->Scale <= 0.3f))
    {
        o->LifeTime = -1;
        o->Live     = 0;
    }
    if (8 == o->SubType)
    {
        Vector(1.0f * o->Scale, 0.5f * o->Scale, 0.3f * o->Scale, o->Light);
    }
}

void ParticleMotion::HandleLightWhenSubTypeIs4()
{
    if (o->Target != NULL && o->Target->Type == MODEL_PLAYER && o->Target->Kind == KIND_PLAYER &&
        o->Target->BoneTransform != nullptr)
    {
        OBJECT*   Owner   = o->Target;
        BMD*      b       = &Models[Owner->Type];
        const int boneIdx = static_cast<int>(o->Rotation);
        if (boneIdx >= 0 && boneIdx < b->NumBones)
        {
            b->TransformPosition(Owner->BoneTransform[boneIdx], o->Angle, o->Position, false);
            VectorAdd(o->Position, Owner->Position, o->Position);
        }
        else
        {
            o->Live = false;
        }
    }
    else
    {
        o->Live = false;
    }

    o->Gravity += ((rand() % 40 + 60) / 100.f * 9.5f) * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 400 + 400) / 10000.f;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;

    o->Light[0] *= powf(1.0f / (1.35f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.35f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.35f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleLightWhenSubTypeIs15()
{
    o->StartPosition[2] += ((rand() % 10 + 5) * 0.01f) * FPS_ANIMATION_FACTOR;
    o->Position[0] = o->StartPosition[0] + sinf(o->StartPosition[2]) * o->Gravity * 2;
    o->Position[1] = o->StartPosition[1] + cosf(o->StartPosition[2]) * o->Gravity * 2;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->LifeTime > 20)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * 0.1f;
        if (o->Alpha > 1.0f)
            o->Alpha = 1.0f;
    }
    else
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
        if (o->Alpha > 1.0f)
            o->Alpha = 1.0f;
    }
    o->Light[0] = o->TurningForce[0] * o->Alpha;
    o->Light[1] = o->TurningForce[1] * o->Alpha;
    o->Light[2] = o->TurningForce[2] * o->Alpha;
}

void ParticleMotion::HandleLightWhenSubTypeIs6()
{
    float  fScale = 0.5f;
    vec3_t vRandom;
    vRandom[0] = ((float)(rand() % 2001 - 1000)) * (0.001f * 0.4f) * FPS_ANIMATION_FACTOR;
    vRandom[1] = ((float)(rand() % 2001 - 1000)) * (0.001f * 0.4f) * FPS_ANIMATION_FACTOR;
    vRandom[2] = 0.f;
    VectorScale(vRandom, fScale, vRandom);
    VectorAdd(o->Position, vRandom, o->Position);
    o->Position[2] += (5.f * fScale) * FPS_ANIMATION_FACTOR;
    o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);

    o->Light[0] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    if (o->Scale <= 0.1f)
    {
        o->LifeTime = -1;
        o->Live     = 0;
    }
}

void ParticleMotion::HandleLightWhenSubTypeIs9()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 0.011f;
    if (!o->Live)
        o->LifeTime = 0;
    if (o->Scale <= 0.0f)
        o->LifeTime = 0;

    if (o->LifeTime >= 75)
    {
        o->Light[0] *= powf(1.05f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.05f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.05f, FPS_ANIMATION_FACTOR);
    }
    else
    {
        o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    }
}

Outcome ParticleMotion::HandleLightWhen3IsSubType()
{
    if (o->Target == nullptr || !o->Target->Live)
    {
        o->Live = false;
        return Outcome::Done;
    }
    VectorScale(o->Light, 0.9f, o->Light);
    o->Scale *= powf(0.85f, FPS_ANIMATION_FACTOR);
    o->Gravity += (5.f) * FPS_ANIMATION_FACTOR;

    VectorCopy(o->Target->Position, o->Position);

    o->Position[0] += (2.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] -= (2.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;

    return Outcome::Resume;
}

Outcome ParticleMotion::OnBitmapLight()
{
    if (0 == o->SubType || 2 == o->SubType || o->SubType == 7 || o->SubType == 8)
    {
        HandleLightWhen0IsSubTypeOr2IsSubTypeOrSubTypeIs7OrSubTypeIs8();
    }
    else if (o->SubType == 6)
    {
        HandleLightWhenSubTypeIs6();
    }
    else if (1 == o->SubType)
    {
        VectorScale(o->Light, 0.9f, o->Light);
        o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);
    }
    else if (5 == o->SubType)
    {
        VectorScale(o->Light, 0.9f, o->Light);
        o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);
    }
    else if (3 == o->SubType)
    {
        if (const auto result = HandleLightWhen3IsSubType(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 4)
    {
        HandleLightWhenSubTypeIs4();
    }
    else if (o->SubType == 9)
    {
        HandleLightWhenSubTypeIs9();
    }
    else if (o->SubType == 10)
    {
        o->Rotation -= (10) * FPS_ANIMATION_FACTOR;
        if (o->Target != NULL)
        {
            if (o->Target->CurrentAction != PLAYER_SANTA_2)
            {
                o->Live = false;
            }
        }
    }
    else if (o->SubType == 11)
    {
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Scale -= FPS_ANIMATION_FACTOR * 0.0005f;
    }
    else if (o->SubType == 12)
    {
        if (o->LifeTime > 80)
            o->Scale += FPS_ANIMATION_FACTOR * 0.02f;
        else
            o->Scale -= FPS_ANIMATION_FACTOR * 0.005f;
    }
    else if (o->SubType == 13)
    {
        o->Position[1] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Scale -= FPS_ANIMATION_FACTOR * 0.001f;
    }
    else if (o->SubType == 14)
    {
        VectorScale(o->Light, 0.98f, o->Light);
        o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 15)
    {
        HandleLightWhenSubTypeIs15();
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapPoundingBall()
{
    if (o->SubType == 0 || o->SubType == 1)
    {
        o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
        o->Scale -= FPS_ANIMATION_FACTOR * 0.02f;

        o->Frame = (23 - o->LifeTime) / 6;
        o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;

        if (o->SubType == 1)
        {
            o->Light[0] = o->LifeTime / 10.f;
            o->Light[1] = o->Light[0];
            o->Light[2] = o->Light[0];
        }
    }
    else if (o->SubType == 2)
    {
        if (o->Target == nullptr || !o->Target->Live)
        {
            o->Live = false;
            return Outcome::Done;
        }
        VectorCopy(o->Target->Angle, o->Angle);

        o->Scale -= FPS_ANIMATION_FACTOR * 0.06f;
        o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
        o->Light[0] = o->LifeTime / 10.f;
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
    }
    else if (o->SubType == 3)
    {
        if (o->LifeTime < 15)
        {
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.2f;
        }
        else if (o->Alpha < 1.0f)
        {
            o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 2 + 2) * 0.1f;
        }
        else
        {
            o->Alpha = 1.0f;
        }

        if (o->Alpha < 0.1f)
            o->Live = false;
        Luminosity = o->Alpha;
        Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity,
               o->Light);
        if (o->Scale > 0)
        {
            o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 5) * 0.01f;
        }
        else
        {
            o->Live = false;
        }
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapHole()
{
    o->Rotation += (5.f) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 20)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.08f;
        if (o->LifeTime < 10)
        {
            o->Light[0] *= powf(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
        }
    }
    else if (o->LifeTime < 30)
    {
        o->Light[0] *= powf(1.1f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.1f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.1f, FPS_ANIMATION_FACTOR);
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapPlus()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
    o->Position[0] += (rand() % 2 - 1) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 2 - 1) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (2.f) * FPS_ANIMATION_FACTOR;

    o->Light[0] = o->LifeTime / 20.f;
    o->Light[1] = o->LifeTime / 20.f;
    o->Light[2] = o->LifeTime / 20.f;
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapCursedtempleEffectMasker()
{
    {
        o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);

        o->Scale += FPS_ANIMATION_FACTOR * 0.02f;

        if (o->SubType == 0)
        {
            vec3_t Light;
            Vector(0.8f, 0.3f, 0.3f, Light);
            if (Render::Effects::VisualChance(2))
                CreateParticle(BITMAP_CURSEDTEMPLE_EFFECT_MASKER, o->StartPosition, o->Angle, Light, 1, 1.3f);
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapAgAdditionEffect()
{
    {
        if (o->LifeTime < 10)
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
        else
            o->Alpha = 0.7f;

        if (o->Alpha < 0.1f)
            o->Live = false;

        Luminosity = o->Alpha;
        Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity,
               o->Light);
        vec3_t Temp_Pos;

        if (o->Target == nullptr)
            return Outcome::Done;  // #MG-01: Owner-targeted particle requires a live target
        BMD* b = &Models[o->Target->Type];
        b->TransformByObjectBone(Temp_Pos, o->Target, 18);

        if (o->SubType == 0)
        {
            o->Scale *= powf(1.05f, FPS_ANIMATION_FACTOR);
            Temp_Pos[2] -= (10.0f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 1)
        {
            o->Scale *= powf(1.02f, FPS_ANIMATION_FACTOR);
            Temp_Pos[2] += (10.0f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 2)
        {
            o->Scale *= powf(1.03f, FPS_ANIMATION_FACTOR);
            Temp_Pos[2] += (25.0f) * FPS_ANIMATION_FACTOR;
        }
        VectorCopy(Temp_Pos, o->Position);

        if (!o->Live && g_isCharacterBuff(o->Target, eBuff_AG_Addition))
        {
            float _Scale = (rand() % 20 + 20.0f) / 50.0f;
            if (o->SubType == 0)
                CreateParticleFpsChecked(BITMAP_AG_ADDITION_EFFECT, Temp_Pos, o->Angle, o->Light, 0, 1.0f, o->Target);
            else if (o->SubType == 1)
                CreateParticleFpsChecked(BITMAP_AG_ADDITION_EFFECT, Temp_Pos, o->Angle, o->Light, 1, 1.0f, o->Target);
            else if (o->SubType == 2)
                CreateParticleFpsChecked(BITMAP_AG_ADDITION_EFFECT, Temp_Pos, o->Angle, o->Light, 2, 1.0f, o->Target);
        }
    }
    return Outcome::Done;
}
}
