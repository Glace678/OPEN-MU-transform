// 职责：提交关节飘带的逐段颜色、贴图坐标与面片。
// 入口：DrawJointRibbon。
// 上游：只读的关节绘制遍历。
// 下游：即时顶点、纹理与地形通道。
// 不变量：不推进寿命、不触发精灵、不写回关节。
#include "stdafx.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "RibbonRuntime.h"
#include "JointTrail.h"
namespace RibbonRuntime
{
namespace
{
namespace Tail = Render::Effects::JointTrail;
void BeginRibbonMaterial(JOINT* o)
{
    switch (o->RenderType)
    {
        case RENDER_TYPE_ALPHA_BLEND:
            EnableAlphaBlend();
            break;

        case RENDER_TYPE_ALPHA_TEST:
            EnableAlphaTest();
            break;

        case RENDER_TYPE_ALPHA_BLEND_MINUS:
            EnableAlphaBlendMinus();
            break;

        case RENDER_TYPE_ALPHA_BLEND_OTHER:
            EnableAlphaBlend2();
            break;
    }

    if (o->Type == BITMAP_JOINT_HEALING && o->SubType == 8)
    {
        DisableDepthTest();
    }
}

void SetRibbonHeadTint(JOINT* o)
{
    if (o->Type == MODEL_SPEARSKILL)
    {
        float fAlpha;
        switch (o->SubType)
        {
            case 0:
            case 1:
            case 2:
            case 4:
            case 9:
            case 10:
                fAlpha = (float)std::min<int>(o->LifeTime, 20) * 0.05f;
                IR::Color3f(fAlpha * o->Light[0], fAlpha * o->Light[1], fAlpha * o->Light[2]);
                break;
            case 3:
            case 5:
            case 6:
            case 7:
            case 8:
            case 16:
            case 14:
            case 17:
                IR::Color3f(o->Light[0], o->Light[1], o->Light[2]);
                break;
            case 15:
                IR::Color3f(o->Light[0], o->Light[1], o->Light[2]);
                EnableAlphaBlendMinus();
                break;
        }
    }
    else if (o->Type == BITMAP_FLARE_BLUE && o->SubType == 20)
    {
        EnableAlphaBlend2();
        IR::Color3fv(o->Light);
    }
    else if (o->Type == BITMAP_SMOKE && o->SubType == 0)
    {
        float fAlpha = (float)std::min<int>(o->LifeTime, 20) * 0.1f;
        IR::Color3f(fAlpha * o->Light[0], fAlpha * o->Light[1], fAlpha * o->Light[2]);
    }
    else if (o->Type == BITMAP_JOINT_SPARK)
    {
        IR::Color3fv(o->Light);
        if (o->SubType == 5)
            BindTexture(o->TexType);
    }
    else
    {
        IR::Color3fv(o->Light);
    }
}

void RibbonUVs(JOINT* o, int j, float& Scroll, float& Light1, float& Light2)
{
    const float tailDenom = (float)std::max<int>(o->MaxTails - 1, 1);
    if (o->bTileMapping)
    {
        Light1 = ((int)o->NumTails - (j)) / 16.f;
        Light2 = ((int)o->NumTails - (j + 1)) / 16.f;
    }
    else if (o->m_byReverseUV == 3)
    {
        Light1 = 1.f - (j) / tailDenom;
        Light2 = 1.f - (j + 1) / tailDenom;
    }
    else
    {
        Light1 = ((int)o->NumTails - (j)) / tailDenom;
        Light2 = ((int)o->NumTails - (j + 1)) / tailDenom;
    }

    if (o->Type == BITMAP_JOINT_THUNDER || o->Type == BITMAP_JOINT_THUNDER + 1)
    {
        Light1 *= 2.f;
        Light2 *= 2.f;
        Light1 -= Scroll;
        Light2 -= Scroll;
    }
    if (o->Type == BITMAP_FLARE_FORCE &&
        ((o->SubType >= 0 && o->SubType <= 4) || (o->SubType >= 11 && o->SubType <= 13)))
    {
        const float flareDenom = std::max<float>((float)((o->MaxTails - 1) / 2), 1.f);
        Light1                 = ((int)o->NumTails - (j)) / flareDenom;
        Light2                 = ((int)o->NumTails - (j + 1)) / flareDenom;
        Light1 -= Scroll;
        Light2 -= Scroll;
    }
    if (o->bTileMapping)
    {
        Scroll *= 2.f;
        Light1 *= 2.f;
        Light2 *= 2.f;
        Light1 -= Scroll;
        Light2 -= Scroll;
    }
}

void WriteForceRibbon(JOINT* o, int j, const JointQuad& currentTail, const JointQuad& nextTail, float Light1,
                      float Light2)
{
    float Luminosity = ((float)((o->MaxTails - j) / (float)(o->MaxTails)) * 2);
    Luminosity *= o->Light[0];

    IR::Color3f(Luminosity, Luminosity, Luminosity);
    IR::TexCoord2f(Light1, 0.f);
    IR::Vertex3fv(currentTail[0]);
    IR::TexCoord2f(Light1, 1.f);
    IR::Vertex3fv(currentTail[1]);
    IR::TexCoord2f(Light2, 1.f);
    IR::Vertex3fv(nextTail[1]);
    IR::TexCoord2f(Light2, 0.f);
    IR::Vertex3fv(nextTail[0]);
}

void ShadeSpearRibbon(JOINT* o, const JointQuad& tail)
{
    if (!o->Target)
    {
        IR::Color3f(1.f, 1.f, 1.f);
        return;
    }
    const float anchor = o->SubType == 9 ? 180.f : 50.f;
    const float height = (tail[0][2] - (o->Target->Position[2] + anchor)) * .01f;
    if (height <= 0.f)
    {
        IR::Color3fv(o->Light);
        return;
    }
    IR::Color3f(o->Light[0] - height, o->Light[1] - height, o->Light[2] - height);
}

void ShadeRibbonSegment(JOINT* o, int j, const JointQuad& currentTail)
{
    if (o->Type == MODEL_SPEARSKILL && (o->SubType == 0 || o->SubType == 4 || o->SubType == 9))
    {
        ShadeSpearRibbon(o, currentTail);
    }
    else if (o->Type == BITMAP_JOINT_HEALING && (o->SubType == 9 || o->SubType == 10))
    {
        if (o->Target != NULL)
        {
            vec3_t Light;
            float  fJointHeight = (j) * 0.01f;
            Vector(o->Light[0] - fJointHeight, o->Light[1] - fJointHeight, o->Light[2] - fJointHeight, Light);
            IR::Color3fv(Light);
        }
    }
    else if (o->Type == BITMAP_JOINT_THUNDER + 1 && o->SubType == 0)
    {
        int tail = (int)(o->Light[2]);
        if (tail == j)
        {
            float l = o->Light[2] - j;
            IR::Color3f(l, l, l);
        }
        else if (tail < j)
        {
            IR::Color3f(0.f, 0.f, 0.f);
        }
        else
        {
            IR::Color3f(0.7f, 0.7f, 0.7f);
        }
    }
    else if (o->Type == BITMAP_FLARE + 1 && (o->SubType == 6 || o->SubType == 8))
    {
        // Head glows are journalled by the simulator, not emitted in this draw pass.
    }
    else if (o->Type == BITMAP_FLARE_FORCE &&
             ((o->SubType >= 0 && o->SubType <= 4) || (o->SubType >= 11 && o->SubType <= 13)))
    {
        float Luminosity = ((float)(((int)o->NumTails - 1 - j) / (float)(o->MaxTails)) * 2);

        IR::Color3f(o->Light[0] * Luminosity, o->Light[1] * Luminosity, o->Light[2] * Luminosity);
    }
    else if (o->Type == BITMAP_JOINT_FORCE && o->SubType == 1)
    {
        float Luminosity = (1.f - ((int)o->NumTails - j) / (float)(o->NumTails)) * 2.f;

        IR::Color3f(o->Light[0] * Luminosity, o->Light[1] * Luminosity, o->Light[2] * Luminosity);
    }
}

void WriteRibbonFaces(JOINT* o, const JointQuad& currentTail, const JointQuad& nextTail, float Light1, float Light2,
                      float Scroll)
{
    float V1 = 0.f;
    float V2 = 1.f;
    float L1 = Light1;
    float L2 = Light2;
    if (o->m_byReverseUV == 1)
    {
        V1 = 1.f;
        V2 = 0.f;
    }
    else if (o->m_byReverseUV == 2)
    {
        L1 = 1.f - L1;
        L2 = 1.f - L2;
    }

    if ((o->RenderFace & RENDER_FACE_ONE) == RENDER_FACE_ONE)
    {
        IR::TexCoord2f(L1, V2);
        IR::Vertex3fv(currentTail[2]);
        IR::TexCoord2f(L1, V1);
        IR::Vertex3fv(currentTail[3]);
        IR::TexCoord2f(L2, V1);
        IR::Vertex3fv(nextTail[3]);
        IR::TexCoord2f(L2, V2);
        IR::Vertex3fv(nextTail[2]);
    }

    if ((o->RenderFace & RENDER_FACE_TWO) == RENDER_FACE_TWO)
    {
        if (o->Type == BITMAP_JOINT_THUNDER || o->Type == BITMAP_JOINT_THUNDER + 1)
        {
            L1 += Scroll * 2.f;
            L2 += Scroll * 2.f;
        }
        IR::TexCoord2f(L1, V1);
        IR::Vertex3fv(currentTail[0]);
        IR::TexCoord2f(L1, V2);
        IR::Vertex3fv(currentTail[1]);
        IR::TexCoord2f(L2, V2);
        IR::Vertex3fv(nextTail[1]);
        IR::TexCoord2f(L2, V1);
        IR::Vertex3fv(nextTail[0]);
    }
}

void DrawRibbonSegment(JOINT* o, int j, float scrollPhase)
{
    if (o->Type == BITMAP_SMOKE && o->SubType == 0 && j < 1)
    {
        return;
    }

    if (o->Type == BITMAP_JOINT_HEALING && (o->SubType == 9 || o->SubType == 10) && j == (int)o->NumTails - 1)
    {
        return;
    }

    const auto& currentTail = At(o, j);
    const auto& nextTail    = At(o, j + 1);
    if (!Tail::SegmentUsable(currentTail, nextTail, o->Velocity))
        return;

    float first{}, second{};
    RibbonUVs(o, j, scrollPhase, first, second);
    if (o->Type == BITMAP_JOINT_FORCE && o->SubType == 0)
        return WriteForceRibbon(o, j, currentTail, nextTail, first, second);
    ShadeRibbonSegment(o, j, currentTail);
    WriteRibbonFaces(o, currentTail, nextTail, first, second, scrollPhase);
}

}
void DrawJointRibbon(JOINT* o, float scrollPhase)
{
    BeginRibbonMaterial(o);
    SetRibbonHeadTint(o);
    BindTexture(o->TexType);
    IR::Begin(GL_QUADS);
    for (int j = 0; j < static_cast<int>(o->NumTails) && j + 1 < MAX_TAILS; ++j)
        DrawRibbonSegment(o, j, scrollPhase);
    IR::End();
    if (o->Type == BITMAP_JOINT_HEALING && o->SubType == 8)
    {
        EnableDepthTest();
    }
    if (o->Type == BITMAP_JOINT_THUNDER + 1 && o->SubType == 6)
    {
        vec3_t Light;
        EnableAlphaBlend();
        Vector(o->Velocity, o->Velocity, o->Velocity, Light);
        RenderTerrainAlphaBitmap(BITMAP_MAGIC + 1, o->TargetPosition[0], o->TargetPosition[1], 2.f, 2.f, Light);
        DisableAlphaBlend();
    }
}

}
