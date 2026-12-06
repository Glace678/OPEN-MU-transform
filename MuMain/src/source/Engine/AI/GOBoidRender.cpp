// 职责：提交只读插值位姿、群落光源与地面阴影。
// 不变量：模拟与显示位姿分开；物种规则和调用顺序保持 25 Hz 基准。
#include "stdafx.h"
#include "GOBoidInternal.h"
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
#include "Camera/CameraMove.h"
#include "UI/NewUI/NewUISystem.h"
#include "Scenes/MainScene.h"


namespace
{
void DrawShadow(OBJECT* o, float opacity)
{
    EnableAlphaTest();
    glColor4f(0.f, 0.f, 0.f, opacity);
    BMD* b = &Models[o->Type];
    vec3_t position;
    VectorCopy(o->Position, position);
    position[2] = RequestTerrainHeight(position[0], position[1]);
    VectorCopy(position, b->BodyOrigin);
    b->RenderBodyShadow();
}

void DrawBoidEffects(OBJECT* o, BMD* b)
{
    vec3_t p, Position, Light;
    switch (o->Type)
    {
        case MODEL_DRAGON_:
            if (o->SubType == 1)
            {
                float Bright = 1.0f;
                RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha,
                                          RENDER_METAL | RENDER_BRIGHT, Bright);
                RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha,
                                          RENDER_CHROME | RENDER_BRIGHT, Bright);
            }
            if (EnableEvent != 0)
            {
                Vector(0.f, -50.f, 0.f, p);
                b->TransformPosition(BoneTransform[11], p, Position);
                Vector(1.f, 0.f, 0.f, Light);
                CreateSprite(BITMAP_LIGHTNING + 1, Position, 1.f, Light, o);
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticleFpsChecked(BITMAP_FIRE, Position, o->Angle, Light);
            }
            break;

        case MODEL_BUTTERFLY01: {
            float Luminosity = (float)(rand() % 32 + 64) * 0.01f;

            Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 0.4f, Light);
            CreateSprite(BITMAP_LIGHT, o->Position, 1.f, Light, o);
        }
        break;

        case MODEL_MAP_TORNADO: {
            CreateParticleFpsChecked(BITMAP_CLOUD, o->Position, o->Angle, o->Light, 18, o->Scale, o);
        }
        break;

        case MODEL_CROW:
            Vector(-5.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[1], p, Position, true);

            float Luminosity = (float)(rand() % 32 + 128) * 0.01f;
            Vector(Luminosity * 1.f, Luminosity * 0.2f, 0.f, Light);
            CreateSprite(BITMAP_LIGHT, Position, 0.1f, Light, o);

            Vector(5.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[1], p, Position, true);
            CreateSprite(BITMAP_LIGHT, Position, 0.1f, Light, o);
            break;
    }

}

void DrawFlockMember(OBJECT* o)
{
    if (!o->Live)
        return;

    mu::boid::DisplayPose pose(*o, mu::boid::Population::Flock);
    o->Visible = TestFrustrum2D(o->Position[0] * 0.01f, o->Position[1] * 0.01f, -20.f);
    if (!o->Visible || o->Type == MODEL_SPEARSKILL)
        return;

    o->Angle[2] += 90.f;
    RenderObject(o, true);
    DrawBoidEffects(o, &Models[o->Type]);
    if (gMapManager.WorldActive == WD_10HEAVEN)
        return;
    if (gMapManager.WorldActive == WD_51HOME_6TH_CHAR && o->Type == MODEL_MAP_TORNADO)
        return;
    const float shadow = o->ShadowScale == 0 ? 0.f : 1.f;
    DrawShadow(o, o->Type == MODEL_EAGLE ? shadow : 0.2f);
}
}

bool RenderMount(OBJECT* o, bool bForceRender)
{
    if (!o || !o->Live || !o->Owner)
        return true;

    const auto population = bForceRender ? mu::boid::Population::Preview : mu::boid::Population::Mounts;
    mu::boid::DisplayPose pose(*o, population);
    if (mu::boid::RiderAttached(o))
        mu::boid::AlignMountedBody(o);

    o->Visible = bForceRender || TestFrustrum2D(o->Position[0] * 0.01f, o->Position[1] * 0.01f, -20.f);
    if (!o->Visible || (o->Owner->Type != MODEL_PLAYER && o->Type != MODEL_HELPER))
        return true;

    if (!bForceRender && SceneFlag == CHARACTER_SCENE)
        o->Scale = 1.2f;
    else if (!bForceRender && o->Type != MODEL_FENRIR_BLACK && o->Type != MODEL_FENRIR_BLUE &&
             o->Type != MODEL_FENRIR_RED && o->Type != MODEL_FENRIR_GOLD)
        o->Scale = 1.0f;

    const int state = g_isCharacterBuff(o->Owner, eBuff_Cloaking) ? 10 : 0;
    RenderObject(o, false, 0, state);
    if (o->Type == MODEL_HELPER)
    {
        vec3_t light;
        const float brightness = static_cast<float>(rand() % 30 + 70) * 0.01f;
        Vector(brightness * 0.5f, brightness * 0.8f, brightness * 0.6f, light);
        CreateSprite(BITMAP_LIGHT, o->Position, 1.f, light, o);
    }
    return true;
}

void RenderMount()
{
    for (int slot = 0; slot < MAX_MOUNTS; ++slot)
    {
        if (!RenderMount(&Mounts[slot]))
            return;
    }
}

void RenderBoids(bool bAfterCharacter)
{
    if (!g_pOption->GetRenderAllEffects())
        return;

    for (int slot = 0; slot < MAX_BOIDS; ++slot)
    {
        OBJECT* const o = &Boids[slot];
        if (o->m_bRenderAfterCharacter == bAfterCharacter)
            DrawFlockMember(o);
    }
}

void RenderFishs()
{
    if (!g_pOption->GetRenderAllEffects())
        return;

    for (int slot = 0; slot < MAX_FISHS; ++slot)
    {
        OBJECT* const o = &Fishs[slot];
        if (!o->Live)
            continue;

        mu::boid::DisplayPose pose(*o, mu::boid::Population::Fish);
        o->Angle[2] += 90.f;
        o->Visible = TestFrustrum2D(o->Position[0] * 0.01f, o->Position[1] * 0.01f, -20.f);
        if (!o->Visible || o->Type == -1)
            continue;

        RenderObject(o);
        const bool glowingFish = o->Type == MODEL_FISH01 + 7 || o->Type == MODEL_FISH01 + 8;
        if (!glowingFish && gMapManager.WorldActive != WD_10HEAVEN)
            DrawShadow(o, 0.2f);
    }
}
