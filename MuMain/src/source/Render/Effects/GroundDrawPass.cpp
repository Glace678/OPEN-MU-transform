// 职责：按真实材质与几何类型组织绘制。
// 入口：Draw 与绘制遍历。
// 上游：只读的模型位姿快照。
// 下游：模型、地形与混合通道。
// 不变量：不推进游戏状态、不再触发一次性发射。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "EffectPools.h"
#include "EffectStep.h"
#include "OwnerLease.h"
#include "EffectPresentation.h"
#include "ModelPresentation.h"
#include "TickEmissions.h"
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
#include "EffectPreferences.h"
namespace
{
struct GroundDraw
{
    OBJECT*  o;
    unsigned slot{};
    vec3_t   Light{};
    float    Luminosity{}, Rotation{}, Scale{1.f};
    void     Draw();
    void     DrawBitmapMagic();
    void     DrawBitmapMagic1();
    void     MagicRingTint();
    void     DrawBitmapFireHik2Mono();
    void     DrawBitmapCloud();
    void     DrawModelRaklionBossMagic();
    void     DrawModelEffectBrokenIce0();
    void     DrawBitmapMagic2();
    void     DrawBitmapMagicZin();
    void     DrawBitmapOurInfluenceGround();
    void     DrawBitmapEnemyInfluenceGround();
    void     DrawBitmapFlame();
    void     DrawBitmapLightning1();
    void     DrawBitmapTwlight();
    void     DrawBitmapDamage01Mono();
    void     DrawBitmapCrater();
    void     DrawModelBlowOfDestruction();
    void     DrawBitmapChromeEnergy2();
    void     DrawBitmapTargetPositionEffect1();
    void     DrawBitmapTargetPositionEffect2();
    void     DrawBitmapRingOfGradation();
};
void GroundDraw::DrawBitmapMagic()
{
    if (o->SubType == 1)
    {
        RenderTerrainAlphaBitmap(BITMAP_MAGIC, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light,
                                 -o->Angle[2]);

        o->Light[0] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Scale += (0.05f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 8)
    {
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale * 0.8f, o->Scale * 0.8f, o->Light,
                                 -o->Angle[2]);
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale * 1.2f, o->Scale * 1.2f, o->Light,
                                 -o->Angle[2]);
    }
    else if (o->SubType == 9)
    {
        vec3_t vLight;
        Vector(o->Light[0] * o->Alpha, o->Light[1] * o->Alpha, o->Light[2] * o->Alpha, vLight);
        RenderTerrainAlphaBitmap(BITMAP_SUMMON_IMPACT, o->Position[0], o->Position[1], o->Scale, o->Scale, vLight,
                                 o->HeadAngle[1]);
        //RenderTerrainAlphaBitmap ( BITMAP_SUMMON_IMPACT, o->Position[0], o->Position[1], o->Scale*0.8f, o->Scale*0.8f, vLight, o->HeadAngle[0] );
        RenderTerrainAlphaBitmap(BITMAP_SUMMON_IMPACT, o->Position[0], o->Position[1], o->Scale * 1.2f, o->Scale * 1.2f,
                                 vLight, o->HeadAngle[2]);
    }
    else if (o->SubType == 10)
    {
        EnableAlphaBlendMinus();
        vec3_t vLight;
        Vector(o->Light[0] * o->Alpha, o->Light[1] * o->Alpha, o->Light[2] * o->Alpha, vLight);
        for (int i = 0; i < 5; ++i)
        {
            if (o->LifeTime < 3 && i > 0)
                continue;
            else if (o->LifeTime < 6 && i > 1)
                continue;
            else if (o->LifeTime < 9 && i > 2)
                continue;
            else if (o->LifeTime < 12 && i > 3)
                continue;
            else if (o->LifeTime < 16 && i > 4)
                continue;
            RenderTerrainAlphaBitmap(BITMAP_LIGHT, o->Position[0], o->Position[1], o->Scale, o->Scale, vLight,
                                     -o->Angle[2]);
        }
    }
    else if (o->SubType == 11)
    {
        vec3_t vLight;
        Vector(o->Light[0] * o->Alpha, o->Light[1] * o->Alpha, o->Light[2] * o->Alpha, vLight);
        RenderTerrainAlphaBitmap(BITMAP_SUMMON_IMPACT, o->Position[0], o->Position[1], o->Scale, o->Scale, vLight,
                                 o->HeadAngle[1]);
        RenderTerrainAlphaBitmap(BITMAP_SUMMON_IMPACT, o->Position[0], o->Position[1], o->Scale * 1.2f, o->Scale * 1.2f,
                                 vLight, o->HeadAngle[2]);
    }
    else if (o->SubType == 12)
    {
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
    }
    else if (o->SubType == 13 || o->SubType == 14)
    {
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
    }
    return;
}

void GroundDraw::MagicRingTint()
{
    switch (o->SubType)
    {
        case 0:
            Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, Light);
            break;
        case 1:
            Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, Light);
            break;
        case 2:
            Vector(Luminosity * 0.4f, Luminosity * 1.f, Luminosity * 0.6f, Light);
            break;
        case 3:
            Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.4f, Light);
            break;
        case 4:
            Vector(Luminosity * 1.f, Luminosity * 0.5f, Luminosity * 0.1f, Light);
            break;
        case 7:
            Vector(Luminosity * 0.9f, Luminosity * 0.4f, Luminosity * 0.2f, Light);
            break;
        case 9:
            Vector(Luminosity * 0.9f, Luminosity * 0.4f, Luminosity * 0.2f, Light);
            break;
        case 10:
            Vector(Luminosity * 0.1f, Luminosity * 0.5f, Luminosity * 1.f, Light);
            break;
        case 11:
            Vector(Luminosity * o->Light[0], Luminosity * o->Light[1], Luminosity * o->Light[2], Light);
            break;
        case 12:
            EnableAlphaBlendMinus();
            Vector(Luminosity * o->Light[0], Luminosity * o->Light[1], Luminosity * o->Light[2], Light);
            break;
        case 13:
            Vector(o->Light[0], o->Light[1], o->Light[2], Light);
            break;
    }
}

void GroundDraw::DrawBitmapMagic1()
{
    Luminosity = 1.f;
    if (o->LifeTime < 5)
    {
        Luminosity -= (float)(5 - o->LifeTime) * 0.2f;
    }
    else if (o->SubType == 7)
    {
        if (o->LifeTime > 30)
            Luminosity = (float)(40 - o->LifeTime) * 0.1f;
    }

    if (o->SubType == 4 || o->SubType == 10)
    {
        Scale = o->Scale;  //(rand()%100)/100.f*4.f;
        if (Luminosity == 1.f)
        {
            Luminosity = sinf((60 - o->LifeTime) * 0.05f) * 1.f + 0.5f;
        }
    }
    else if (o->SubType == 6)
    {
        Scale = (80 - o->LifeTime) * 0.05f;
    }
    else if (o->SubType == 7)
    {
        Scale = (o->LifeTime) * 0.07f;
    }
    else if (o->SubType == 9)
    {
        Scale = o->Scale;
    }
    else if (o->SubType == 11)
    {
        Scale = (20 - o->LifeTime) * 0.15f;
    }
    else if (o->SubType == 12)
    {
        Scale = (20 - o->LifeTime) * 0.15f;
    }
    else if (o->SubType == 13)
    {
        Scale = o->Scale;
    }
    else
    {
        Scale = (20 - o->LifeTime) * 0.15f;
    }
    if (o->SubType != 5 && o->SubType != 6 && o->SubType != 8)
    {
        MagicRingTint();
        RenderTerrainAlphaBitmap(BITMAP_MAGIC + 1, o->Position[0], o->Position[1], Scale, Scale, Light, -o->Angle[2]);
    }
    return;
}

void GroundDraw::DrawBitmapFireHik2Mono()
{
    if (o->SubType == 0)
    {
        Vector(Luminosity * 1.f, Luminosity * 1.0f, Luminosity * 1.0f, Light);
        RenderTerrainAlphaBitmap(BITMAP_LIGHTNING + 1, o->Position[0], o->Position[1], 2.f, 2.f, Light, -o->Angle[2]);
    }
    return;
}

void GroundDraw::DrawBitmapCloud()
{
    if (o->SubType == 0)
    {
        Vector(Luminosity * o->Light[0], Luminosity * o->Light[1], Luminosity * o->Light[2], Light);
        RenderTerrainAlphaBitmap(BITMAP_CLOUD, o->Position[0], o->Position[1], o->Scale, o->Scale, Light, -o->Angle[2]);
    }
    return;
}

void GroundDraw::DrawModelRaklionBossMagic()
{
    {
        if (o->SubType == 0)
        {
            Vector(Luminosity * 0.4f, Luminosity * 0.4f, Luminosity * 1.f, Light);
            RenderTerrainAlphaBitmap(BITMAP_LIGHT, o->Position[0], o->Position[1], 15.f, 15.f, Light, -o->Angle[2]);
            Vector(Luminosity * 1.0f, Luminosity * 1.0f, Luminosity * 1.f, Light);
            RenderTerrainAlphaBitmap(BITMAP_LIGHT, o->Position[0], o->Position[1], 5.f, 5.f, Light, -o->Angle[2]);
        }
    }
    return;
}

void GroundDraw::DrawModelEffectBrokenIce0()
{
    {
        if (o->SubType == 1)
        {
            Vector(Luminosity * o->Light[0], Luminosity * o->Light[0], Luminosity * o->Light[0], Light);
            RenderTerrainAlphaBitmap(BITMAP_LIGHT, o->Position[0], o->Position[1], 5.f, 5.f, Light, -o->Angle[2]);
        }
    }
    return;
}

void GroundDraw::DrawBitmapMagic2()
{
    EnableAlphaBlend();
    Rotation = (int)WorldTime % 3600 / (float)10.f;

    Luminosity = 1.f;
    if (o->SubType != 2)
    {
        RenderCircle(BITMAP_MAGIC + 2, o->Position, 90.f, 130.f, 200.f, Rotation, 0.f, 0.f);
        RenderCircle(BITMAP_MAGIC + 2, o->Position, 90.f, 130.f, 200.f, -Rotation, 0.f, 0.f);

        if (o->LifeTime < 5)
            Luminosity -= (float)(5 - o->LifeTime) * 0.2f;
        Scale = (20 - o->LifeTime) * 0.15f;
    }
    else if (o->SubType == 2)
    {
        constexpr float PeakMagicCircleScale = 5.5f;
        Scale                                = PeakMagicCircleScale;
        if (o->LifeTime > 10)
        {
            Scale = (20 - o->LifeTime) * 0.55f;
        }
        else
        {
            Luminosity -= (float)(10 - o->LifeTime) * 0.1f;
        }
    }
    Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.2f, Light);
    RenderTerrainAlphaBitmap(BITMAP_MAGIC + 1, o->Position[0], o->Position[1], Scale, Scale, Light, -o->Angle[2]);
    return;
}

void GroundDraw::DrawBitmapMagicZin()
{
    {
        vec3_t vLight;
        switch (o->SubType)
        {
            case 0:
                Vector(o->Light[0] * o->Alpha * 2.f, o->Light[1] * o->Alpha * 2.f, o->Light[2] * o->Alpha * 2.f,
                       vLight);
                break;
            case 1:
                Vector(o->Light[0] * o->Alpha / 2.5f, o->Light[1] * o->Alpha / 2.5f, o->Light[2] * o->Alpha / 2.5f,
                       vLight);
                break;
            case 2:
                Vector(o->Light[0] * o->Alpha, o->Light[1] * o->Alpha, o->Light[2] * o->Alpha, vLight);
                break;
        }
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, vLight, o->HeadAngle[1]);
    }
    return;

#ifdef ASG_ADD_INFLUENCE_GROUND_EFFECT
#endif
    return;
}

void GroundDraw::DrawBitmapOurInfluenceGround()
{
#ifdef ASG_ADD_INFLUENCE_GROUND_EFFECT

    if (o->SubType == 0)
    {
        vec3_t vLight;

        Vector(0.6f * o->Alpha, 0.9f * o->Alpha, 1.0f * o->Alpha, vLight);
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, vLight, 45.f);

        Vector(0.6f * o->AlphaTarget, 0.9f * o->AlphaTarget, 1.0f * o->AlphaTarget, vLight);
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], 0.8f, 0.8f, vLight, 45.f);

        Vector(0.2f * o->AlphaTarget, 0.8f * o->AlphaTarget, 1.0f * o->AlphaTarget, vLight);
        RenderTerrainAlphaBitmap(BITMAP_LIGHT, o->Position[0], o->Position[1], 2.0f, 2.0f, vLight);
        RenderTerrainAlphaBitmap(BITMAP_LIGHT, o->Position[0], o->Position[1], 2.0f, 2.0f, vLight);
    }
    return;
#endif
    return;
}

void GroundDraw::DrawBitmapEnemyInfluenceGround()
{
#ifdef ASG_ADD_INFLUENCE_GROUND_EFFECT

    if (o->SubType == 0)
    {
        vec3_t vLight;

        Vector(1.0f * o->Alpha, 0.3f * o->Alpha, 0.2f * o->Alpha, vLight);
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale * 1.6f, o->Scale * 1.6f, vLight);

        Vector(1.0f * o->AlphaTarget, 0.3f * o->AlphaTarget, 0.2f * o->AlphaTarget, vLight);
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], 1.15f, 1.15f, vLight);

        Vector(1.0f * o->AlphaTarget, 1.0f * o->AlphaTarget, 1.0f * o->AlphaTarget, vLight);
        RenderTerrainAlphaBitmap(BITMAP_LIGHT_RED, o->Position[0], o->Position[1], 1.8f, 1.8f, vLight);
        Vector(1.0f * o->AlphaTarget, 0.0f * o->AlphaTarget, 0.0f * o->AlphaTarget, vLight);
        RenderTerrainAlphaBitmap(BITMAP_LIGHT, o->Position[0], o->Position[1], 2.0f, 2.0f, vLight);
    }
    return;
#endif  // ASG_ADD_INFLUENCE_GROUND_EFFECT
    return;
}

void GroundDraw::DrawBitmapFlame()
{
    if (o->SubType != 3 && o->SubType != 6)
    {
        Luminosity = (8.f + float((static_cast<unsigned>(WorldTime / 40.) + slot) % 4)) * 0.1f;
        Vector(Luminosity, Luminosity, Luminosity, Light);
        RenderTerrainAlphaBitmap(BITMAP_FLAME, o->Position[0], o->Position[1], 2.f, 2.f, Light, -o->Angle[2]);
    }
    return;
}

void GroundDraw::DrawBitmapLightning1()
{
    o->Scale += (0.2f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) * 0.1f;
    Vector(Luminosity, Luminosity, Luminosity, Light);
    RenderTerrainAlphaBitmap(BITMAP_LIGHTNING + 1, o->Position[0], o->Position[1], o->Scale, o->Scale, Light,
                             -o->Angle[2]);
    return;
}

void GroundDraw::DrawBitmapTwlight()
{
    if (o->Type == BITMAP_SHOCK_WAVE && gMapManager.InHellas() && o->SubType != 6)
    {
        DisableDepthMask();
        RenderWaterTerrain(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
        EnableDepthMask();
    }
    else
    {
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
    }
    return;
}

void GroundDraw::DrawBitmapDamage01Mono()
{
    if (o->SubType == 0)
    {
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
    }
    else if (o->SubType == 1)
    {
        RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light, -o->Angle[2]);
    }
    return;
}

void GroundDraw::DrawBitmapCrater()
{
    EnableAlphaTest();
    RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->StartPosition[0], o->StartPosition[1],
                             o->Light);
    return;
}

void GroundDraw::DrawModelBlowOfDestruction()
{
    if (o->SubType == 0)
    {
        if (o->LifeTime <= 24)
        {
            RenderTerrainAlphaBitmap(BITMAP_FLARE_BLUE, o->Position[0], o->Position[1], 4.f, 4.f, o->Light,
                                     -o->Angle[2]);
        }
    }
    else if (o->SubType == 1)
    {
        if (o->LifeTime <= 24)
        {
            RenderTerrainAlphaBitmap(BITMAP_FLARE_BLUE, o->Position[0], o->Position[1], 6.f, 6.f, o->Light,
                                     -o->Angle[2]);
        }
    }
    return;
}

void GroundDraw::DrawBitmapChromeEnergy2()
{
    EnableAlphaBlend();
    RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->StartPosition[0], o->StartPosition[1],
                             o->Light);
    return;
}

void GroundDraw::DrawBitmapTargetPositionEffect1()
{
    {
        if (o->SubType == 0)
        {
            RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light);
        }
    }
    return;
}

void GroundDraw::DrawBitmapTargetPositionEffect2()
{
    {
        if (o->SubType == 0)
        {
            RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light);
        }
    }
    return;
}

void GroundDraw::DrawBitmapRingOfGradation()
{
    {
        if (o->SubType == 0)
        {
            RenderTerrainAlphaBitmap(o->Type, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light);
        }
    }
    return;
}

void GroundDraw::Draw()
{
    using Entry                    = std::pair<int, void (GroundDraw::*)()>;
    static constexpr Entry rules[] = {
        {BITMAP_MAGIC, &GroundDraw::DrawBitmapMagic},
        {BITMAP_MAGIC + 1, &GroundDraw::DrawBitmapMagic1},
        {BITMAP_FIRE_HIK2_MONO, &GroundDraw::DrawBitmapFireHik2Mono},
        {BITMAP_CLOUD, &GroundDraw::DrawBitmapCloud},
        {MODEL_RAKLION_BOSS_MAGIC, &GroundDraw::DrawModelRaklionBossMagic},
        {MODEL_EFFECT_BROKEN_ICE0, &GroundDraw::DrawModelEffectBrokenIce0},
        {MODEL_EFFECT_BROKEN_ICE1, &GroundDraw::DrawModelEffectBrokenIce0},
        {MODEL_EFFECT_BROKEN_ICE2, &GroundDraw::DrawModelEffectBrokenIce0},
        {MODEL_EFFECT_BROKEN_ICE3, &GroundDraw::DrawModelEffectBrokenIce0},
        {BITMAP_MAGIC + 2, &GroundDraw::DrawBitmapMagic2},
        {BITMAP_MAGIC_ZIN, &GroundDraw::DrawBitmapMagicZin},
#ifdef ASG_ADD_INFLUENCE_GROUND_EFFECT
        {BITMAP_OUR_INFLUENCE_GROUND, &GroundDraw::DrawBitmapOurInfluenceGround},
#endif
#ifdef ASG_ADD_INFLUENCE_GROUND_EFFECT
        {BITMAP_ENEMY_INFLUENCE_GROUND, &GroundDraw::DrawBitmapEnemyInfluenceGround},
#endif
        {BITMAP_FLAME, &GroundDraw::DrawBitmapFlame},
        {BITMAP_LIGHTNING + 1, &GroundDraw::DrawBitmapLightning1},
        {BITMAP_TWLIGHT, &GroundDraw::DrawBitmapTwlight},
        {BITMAP_SHOCK_WAVE, &GroundDraw::DrawBitmapTwlight},
        {BITMAP_DAMAGE_01_MONO, &GroundDraw::DrawBitmapDamage01Mono},
        {BITMAP_CRATER, &GroundDraw::DrawBitmapCrater},
        {MODEL_BLOW_OF_DESTRUCTION, &GroundDraw::DrawModelBlowOfDestruction},
        {BITMAP_CHROME_ENERGY2, &GroundDraw::DrawBitmapChromeEnergy2},
        {BITMAP_TARGET_POSITION_EFFECT1, &GroundDraw::DrawBitmapTargetPositionEffect1},
        {BITMAP_TARGET_POSITION_EFFECT2, &GroundDraw::DrawBitmapTargetPositionEffect2},
        {BITMAP_RING_OF_GRADATION, &GroundDraw::DrawBitmapRingOfGradation},
    };
    static constexpr auto index = [] {
        auto result = std::to_array(rules);
        std::sort(result.begin(), result.end(), [](const Entry& a, const Entry& b) { return a.first < b.first; });
        return result;
    }();
    auto it = std::lower_bound(index.begin(), index.end(), o->Type,
                               [](const Entry& item, int value) { return item.first < value; });
    if (it == index.end() || it->first != o->Type)
        return;
    (this->*it->second)();
}
}

void RenderEffectShadows()
{
    if (!Render::Effects::EffectsEnabled())
        return;
    thread_local OBJECT view;
    for (int i : Render::Effects::Pools::effects.Visit(Effects, g_SkillEffects.GetSize()))
    {
        if (!Render::Effects::SampleEffectDraw(i, WorldTime, view) || !Render::Effects::VisibleForCamera(view))
            continue;
        GroundDraw draw{&view};
        draw.slot            = static_cast<unsigned>(i);
        const auto fixedTick = static_cast<unsigned>(WorldTime / 40.);
        draw.Luminosity      = (8.f + float((fixedTick + static_cast<unsigned>(i)) % 4)) * 0.1f;
        EnableAlphaBlend();
        draw.Draw();
    }
}
