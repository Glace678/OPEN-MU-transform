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
        case MODEL_ICE_WALKER: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

            return true;
        }
        break;
        case MODEL_GIANT_MAMMOTH: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);

            //b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            //b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            //b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

            b->RenderMesh(1, RENDER_CHROME6 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

            return true;
        }
        break;

        case MODEL_ICE_GIANT:
            if (o->CurrentAction != MONSTER01_DIE)
            {
                Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME7, o->Alpha, o->BlendMesh,
                              o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                              o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

                return true;
            }
            break;

        case MODEL_COOLUTIN: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

            return true;
        }
        break;

        case MODEL_IRON_KNIGHT:
            if (o->CurrentAction == MONSTER01_DIE)
            {
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
            else
            {
                float fLumi = (sinf(WorldTime * 0.01f) + 1.0f) * 0.4f + 0.2f;
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, BITMAP_IRONKNIGHT_BODY_BRIGHT);
                b->RenderMesh(1, RENDER_TEXTURE, 0.4f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, 0.7f, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 0.5f, 1, 0.5f, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }

            return true;

        case MODEL_SELUPAN: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);

            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);

            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);

            b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

            b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);

            b->RenderMesh(5, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 5, o->BlendMeshLight,
                          (int)WorldTime % 10000 * 0.0002f, (int)WorldTime % 10000 * 0.0002f, o->HiddenMesh);

            float fLumi2 = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;

            b->RenderMesh(4, RENDER_TEXTURE | RENDER_CHROME4 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi2, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_SERUFAN_ARM_R);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi2, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_SERUFAN_ARM_R);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi2, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_SERUFAN_ARM_R);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi2, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_SERUFAN_ARM_R);

            if (m_byDetailState >= BATTLE_OF_SELUPAN_PATTERN_2)
            {
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_CHROME6 | RENDER_BRIGHT, o->Alpha, o->BlendMesh,
                              o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_MAGIC_EMBLEM);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_CHROME4 | RENDER_BRIGHT, o->Alpha, o->BlendMesh,
                              o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }

            b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

            return true;
        }
        break;
        case MODEL_SPIDER_EGGS_1:
        case MODEL_SPIDER_EGGS_2:
        case MODEL_SPIDER_EGGS_3: {
            if (o->CurrentAction == MONSTER01_DIE)
            {
                float fBlendLight = 20.f - o->AnimationFrame;
                fBlendLight *= pow(1.0f / (15), FPS_ANIMATION_FACTOR);
                vec3_t vOriginPos;
                VectorCopy(o->Position, vOriginPos);

                for (int i = 0; i < 3; ++i)
                {
                    if (i == 0)
                    {
                        if (o->Type == MODEL_SPIDER_EGGS_1)
                            o->Position[0] += 60;
                        else
                            o->Position[0] += 100;
                    }
                    else if (i == 1)
                    {
                        if (o->Type == MODEL_SPIDER_EGGS_1)
                            o->Position[1] += 60;
                        else
                            o->Position[1] += 100;
                    }
                    else
                    {
                        VectorCopy(vOriginPos, o->Position);
                    }

                    Calc_RenderObject(o, true, false, 0);
                    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV, o->HiddenMesh);
                    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV, o->HiddenMesh);
                    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV, o->HiddenMesh);
                    b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 3, fBlendLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV, o->HiddenMesh);
                }

                //b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight,o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
            }
            else
            {
                //b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight,o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);

                vec3_t vOriginPos;
                VectorCopy(o->Position, vOriginPos);

                for (int i = 0; i < 3; ++i)
                {
                    if (i == 0)
                    {
                        if (o->Type == MODEL_SPIDER_EGGS_1)
                            o->Position[0] += 60;
                        else
                            o->Position[0] += 100;
                    }
                    else if (i == 1)
                    {
                        if (o->Type == MODEL_SPIDER_EGGS_1)
                            o->Position[1] += 60;
                        else
                            o->Position[1] += 100;
                    }
                    else
                    {
                        VectorCopy(vOriginPos, o->Position);
                    }

                    Calc_RenderObject(o, true, false, 0);
                    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV, o->HiddenMesh);

                    vec3_t vPos, vLight;
                    float  fLumi = (sinf(WorldTime * 0.004f) + 1.2f) * 0.5f + 0.1f;
                    Vector(0.1f * fLumi, 0.6f * fLumi, 0.7f * fLumi, vLight);
                    if (o->Type == MODEL_SPIDER_EGGS_1)
                    {
                        b->TransformByObjectBone(vPos, o, 57);
                        CreateSprite(BITMAP_LIGHT, vPos, 3.f, vLight, o);
                        if (rand_fps_check(100))
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 33, 1.f);
                    }
                    else if (o->Type == MODEL_SPIDER_EGGS_2)
                    {
                        b->TransformByObjectBone(vPos, o, 95);
                        CreateSprite(BITMAP_LIGHT, vPos, 3.f, vLight, o);
                        if (rand_fps_check(100))
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 33, 1.f);
                        b->TransformByObjectBone(vPos, o, 115);
                        CreateSprite(BITMAP_LIGHT, vPos, 3.f, vLight, o);
                        if (rand_fps_check(100))
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 33, 1.f);
                    }
                    else
                    {
                        b->TransformByObjectBone(vPos, o, 95);
                        CreateSprite(BITMAP_LIGHT, vPos, 3.f, vLight, o);
                        if (rand_fps_check(100))
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 33, 1.f);
                        b->TransformByObjectBone(vPos, o, 115);
                        CreateSprite(BITMAP_LIGHT, vPos, 3.f, vLight, o);
                        if (rand_fps_check(100))
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 33, 1.f);
                        b->TransformByObjectBone(vPos, o, 173);
                        CreateSprite(BITMAP_LIGHT, vPos, 3.f, vLight, o);
                        if (rand_fps_check(100))
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 33, 1.f);
                    }
                }
            }

            return true;
        }
        break;
        case MODEL_DARK_MAMMOTH: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(1, RENDER_CHROME6 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

            return true;
        }
        break;
        case MODEL_DARK_GIANT: {
            if (o->CurrentAction != MONSTER01_DIE)
            {
                Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME7, o->Alpha, o->BlendMesh,
                              o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                              o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

                return true;
            }
        }
        break;
        case MODEL_DARK_COOLUTIN: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        break;
        case MODEL_DARK_IRON_KNIGHT: {
            if (o->CurrentAction == MONSTER01_DIE)
            {
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
            else
            {
                float fLumi = (sinf(WorldTime * 0.01f) + 1.0f) * 0.4f + 0.2f;
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, BITMAP_IRONKNIGHT_BODY_BRIGHT);
                b->RenderMesh(1, RENDER_TEXTURE, 0.4f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, 0.7f, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 0.5f, 1, 0.5f, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }

            return true;
        }
        break;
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
