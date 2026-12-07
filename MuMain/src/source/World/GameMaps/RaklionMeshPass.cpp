// Purpose: Raklion object, monster and overlay meshes.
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
class ScopedRaklionBodyLight
{
public:
    explicit ScopedRaklionBodyLight(BMD& model) : model(model) { VectorCopy(model.BodyLight, saved); }
    ~ScopedRaklionBodyLight() { VectorCopy(saved, model.BodyLight); }

    ScopedRaklionBodyLight(const ScopedRaklionBodyLight&) = delete;
    ScopedRaklionBodyLight& operator=(const ScopedRaklionBodyLight&) = delete;

private:
    BMD& model;
    vec3_t saved;
};

void DrawSnowProp(const OBJECT& object, BMD& model)
{
    // Retain the original flat intensity, including the CPU fallback.
    model.EnsureCpuNormals(-1);
    for (int mesh = 0; mesh < model.NumMeshs; ++mesh)
    {
        for (int normal = 0; normal < model.Meshs[mesh].NumNormals; ++normal)
            IntensityTransform[mesh][normal] = 0.5f;
    }

    model.RenderBody(RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     object.BlendMeshTexCoordU, object.BlendMeshTexCoordV);
}

void DrawFrozenFountain(const OBJECT& object, BMD& model)
{
    const float u = object.BlendMeshTexCoordU;
    const float v = object.BlendMeshTexCoordV;
    model.RenderMesh(0, RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, u, v);
    model.RenderMesh(1, RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, u, v);
    model.RenderMesh(1, RENDER_CHROME2 | RENDER_DARK, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     u, v, BITMAP_CHROME8);
    model.RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight,
                     u, v, BITMAP_CHROME8);
}

void DrawPortal(const OBJECT& object, BMD& model, int recipe, bool bossGate)
{
    const ScopedRaklionBodyLight scopedLight(model);
    if (bossGate)
    {
        Vector(0.5f, 0.6f, 1.0f, model.BodyLight);
    }
    else
    {
        Vector(1.0f, 1.0f, 1.0f, model.BodyLight);
    }

    const float u = object.BlendMeshTexCoordU;
    const float v = object.BlendMeshTexCoordV;
    switch (recipe)
    {
        case 0:
            model.RenderBody(RENDER_TEXTURE, object.Alpha, object.BlendMesh, bossGate ? 0.8f : 1.0f, u, v);
            break;
        case 1:
            model.RenderBody(RENDER_BRIGHT, object.Alpha, object.BlendMesh, object.BlendMeshLight, u, v);
            break;
        case 2:
            model.RenderMesh(0, RENDER_DARK, object.Alpha, object.BlendMesh, object.BlendMeshLight, u, v);
            break;
    }
}

bool IsRaklionMonsterModel(int type) noexcept
{
    return (type >= MODEL_ICE_WALKER && type <= MODEL_SPIDER_EGGS_3) || type == MODEL_DARK_MAMMOTH ||
           type == MODEL_DARK_GIANT || type == MODEL_DARK_IRON_KNIGHT || type == MODEL_DARK_COOLUTIN;
}

void RenderTwoMeshBrightMonster(OBJECT* o, BMD* b)
{
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
}

void RenderMammothMonsterMesh(OBJECT* o, BMD* b)
{
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(1, RENDER_CHROME6 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

bool RenderIceGiantMonsterMesh(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
        return false;

    Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME7, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    return true;
}

void RenderIronKnightMonsterMesh(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return;
    }

    const float lumi = (sinf(WorldTime * 0.01f) + 1.0f) * 0.4f + 0.2f;
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, lumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  BITMAP_IRONKNIGHT_BODY_BRIGHT);
    b->RenderMesh(1, RENDER_TEXTURE, 0.4f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, 0.7f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  o->HiddenMesh);
    b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 0.5f, 1, 0.5f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  o->HiddenMesh);
}

void RenderSelupanMonsterMesh(OBJECT* o, BMD* b, bool showMagicEmblem)
{
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);

    const float scroll = static_cast<int>(WorldTime) % 10000 * 0.0002f;
    b->RenderMesh(5, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 5, o->BlendMeshLight, scroll, scroll, o->HiddenMesh);

    const float armLumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
    b->RenderMesh(4, RENDER_TEXTURE | RENDER_CHROME4 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    for (int pass = 0; pass < 4; ++pass)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, armLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_SERUFAN_ARM_R);
    }

    if (showMagicEmblem)
    {
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_CHROME6 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_MAGIC_EMBLEM);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_CHROME4 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }

    b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
}

void ApplySpiderEggClusterOffset(OBJECT* o, int clusterIndex, const vec3_t originPos)
{
    float step = 100.0f;
    if (o->Type == MODEL_SPIDER_EGGS_1)
        step = 60.0f;

    if (clusterIndex == 0)
    {
        o->Position[0] += step;
    }
    else if (clusterIndex == 1)
    {
        o->Position[1] += step;
    }
    else
    {
        VectorCopy(originPos, o->Position);
    }
}

void EmitSpiderEggBoneGlow(OBJECT* o, BMD* b, int boneIndex, vec3_t light)
{
    vec3_t bonePos;
    b->TransformByObjectBone(bonePos, o, boneIndex);
    CreateSprite(BITMAP_LIGHT, bonePos, 3.f, light, o);
    if (rand_fps_check(100))
        CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, light, 33, 1.f);
}

void EmitLiveSpiderEggGlows(OBJECT* o, BMD* b)
{
    vec3_t      light;
    const float lumi = (sinf(WorldTime * 0.004f) + 1.2f) * 0.5f + 0.1f;
    Vector(0.1f * lumi, 0.6f * lumi, 0.7f * lumi, light);

    if (o->Type == MODEL_SPIDER_EGGS_1)
    {
        EmitSpiderEggBoneGlow(o, b, 57, light);
    }
    else if (o->Type == MODEL_SPIDER_EGGS_2)
    {
        EmitSpiderEggBoneGlow(o, b, 95, light);
        EmitSpiderEggBoneGlow(o, b, 115, light);
    }
    else
    {
        EmitSpiderEggBoneGlow(o, b, 95, light);
        EmitSpiderEggBoneGlow(o, b, 115, light);
        EmitSpiderEggBoneGlow(o, b, 173, light);
    }
}

void RenderDyingSpiderEggsMesh(OBJECT* o, BMD* b)
{
    float blendLight = 20.f - o->AnimationFrame;
    blendLight *= static_cast<float>(pow(1.0f / 15.0f, FPS_ANIMATION_FACTOR));

    vec3_t originPos;
    VectorCopy(o->Position, originPos);

    for (int i = 0; i < 3; ++i)
    {
        ApplySpiderEggClusterOffset(o, i, originPos);
        Calc_RenderObject(o, true, false, 0);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 3, blendLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
}

void RenderLiveSpiderEggsMesh(OBJECT* o, BMD* b)
{
    vec3_t originPos;
    VectorCopy(o->Position, originPos);

    for (int i = 0; i < 3; ++i)
    {
        ApplySpiderEggClusterOffset(o, i, originPos);
        Calc_RenderObject(o, true, false, 0);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        EmitLiveSpiderEggGlows(o, b);
    }
}
}

bool CGM_Raklion::RenderObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (!IsIceCity())
        return false;

    const auto type = o->Type;
    if (type >= 6 && type <= 12)
    {
        DrawSnowProp(*o, *b);
        return true;
    }

    switch (type)
    {
        case 16:
        case 17:
        case 19:
        case 21:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            return true;
        case 20:
            DrawFrozenFountain(*o, *b);
            return true;
        case 46:
        case 53:
        case 76:
            return true;
        case 57:
        case 82:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        case 68:
        case 69:
        case 71: {
            const float glow = (std::sin(static_cast<float>(WorldTime * 0.001f)) + 1.0f) * 0.5f + 0.3f;
            b->RenderBody(RENDER_TEXTURE, o->Alpha, 0, glow, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
        }
        case MODEL_WARP:
        case MODEL_WARP2:
        case MODEL_WARP3:
            DrawPortal(*o, *b, type - MODEL_WARP, false);
            return true;
        case MODEL_WARP4:
        case MODEL_WARP5:
        case MODEL_WARP6:
            if (m_bCanGoBossMap)
                DrawPortal(*o, *b, type - MODEL_WARP4, true);
            return true;
        default:
            break;
    }

    if (!IsRaklionMonsterModel(type))
        return false;
    RenderMonster(o, b, ExtraMon);
    return true;
}

bool CGM_Raklion::RenderMonster(OBJECT* o, BMD* b, bool ExtraMon)
{
    switch (o->Type)
    {
        case MODEL_ICE_WALKER:
        case MODEL_COOLUTIN:
            RenderTwoMeshBrightMonster(o, b);
            return true;
        case MODEL_DARK_COOLUTIN:
            RenderTwoMeshBrightMonster(o, b);
            return false;
        case MODEL_GIANT_MAMMOTH:
        case MODEL_DARK_MAMMOTH:
            RenderMammothMonsterMesh(o, b);
            return true;
        case MODEL_ICE_GIANT:
        case MODEL_DARK_GIANT:
            return RenderIceGiantMonsterMesh(o, b);
        case MODEL_IRON_KNIGHT:
        case MODEL_DARK_IRON_KNIGHT:
            RenderIronKnightMonsterMesh(o, b);
            return true;
        case MODEL_SELUPAN:
            RenderSelupanMonsterMesh(o, b, m_byDetailState >= BATTLE_OF_SELUPAN_PATTERN_2);
            return true;
        case MODEL_SPIDER_EGGS_1:
        case MODEL_SPIDER_EGGS_2:
        case MODEL_SPIDER_EGGS_3:
            if (o->CurrentAction == MONSTER01_DIE)
            {
                RenderDyingSpiderEggsMesh(o, b);
            }
            else
            {
                RenderLiveSpiderEggsMesh(o, b);
            }
            return true;
    }

    return false;
}

void CGM_Raklion::RenderAfterObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (o->Type == 46 || o->Type == 53)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    else if (o->Type == 76)
    {
        const ScopedRaklionBodyLight scopedLight(*b);
        Vector(static_cast<float>(std::sin(WorldTime * 0.002)) * 0.2f + 0.5f,
               static_cast<float>(std::sin(WorldTime * 0.0015)) * 0.2f + 0.5f,
               static_cast<float>(std::sin(WorldTime * 0.0014)) * 0.2f + 0.5f,
               b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
}
