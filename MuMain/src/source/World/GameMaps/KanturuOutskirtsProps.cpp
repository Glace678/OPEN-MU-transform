// Purpose: Kanturu outskirts environment mesh and visual hooks.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kanturu map hooks and encounter state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "UI/Legacy/UIWindows.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Effects/ZzzEffect.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "Render/Models/BoneManager.h"
#include "Audio/DSPlaySound.h"

using namespace M37Kanturu1st;

namespace
{
void EmitButterflySpawnerProp(OBJECT* pObject)
{
    const int timeSlice = timeGetTime() % 1024;
    if (timeSlice >= 0 && timeSlice < 10)
    {
        vec3_t light;
        Vector(1.f, 1.f, 1.f, light);
        CreateEffect(MODEL_BUTTERFLY01, pObject->Position, pObject->Angle, light, 3, pObject);
    }
    pObject->HiddenMesh = -2;
}

void EmitOutskirtsCloudProp(OBJECT* pObject, float intensity, int subType)
{
    if (pObject->HiddenMesh == -2)
        return;

    vec3_t light;
    Vector(intensity, intensity, intensity, light);
    for (int i = 0; i < 20; ++i)
        CreateParticleFpsChecked(BITMAP_CLOUD, pObject->Position, pObject->Angle, light, subType, pObject->Scale,
                                 pObject);
}

void RenderBoneSparkProp70(OBJECT* pObject, BMD* pModel)
{
    vec3_t localOrigin, position, light;
    Vector(0.0f, 0.0f, 0.0f, localOrigin);
    pModel->TransformPosition(BoneTransform[6], localOrigin, position, false);

    const float luminosity = sinf(WorldTime * 0.002f) + 1.8f;
    Vector(0.8f, 0.4f, 0.2f, light);
    CreateSprite(BITMAP_SPARK + 1, position, luminosity * 7.0f, light, pObject);
    Vector(0.65f, 0.65f, 0.65f, light);
    CreateSprite(BITMAP_SPARK + 1, position, luminosity * 4.0f, light, pObject);
}

void EmitOutskirtsWaterfallOrFlameProp(OBJECT* pObject, BMD* pModel)
{
    vec3_t light;
    Vector(1.f, 1.f, 1.f, light);
    switch (pObject->Type)
    {
        case 59:
            if (rand_fps_check(3))
                CreateParticle(BITMAP_SMOKE, pObject->Position, pObject->Angle, light, 21, pObject->Scale);
            break;
        case 61:
            if (rand_fps_check(3))
                CreateParticle(BITMAP_TRUE_FIRE, pObject->Position, pObject->Angle, light, 0, pObject->Scale);
            break;
        case 81:
            if (rand_fps_check(2))
                CreateParticle(BITMAP_WATERFALL_1, pObject->Position, pObject->Angle, light, 2, pObject->Scale);
            break;
        case 82:
            CreateParticleFpsChecked(BITMAP_WATERFALL_3, pObject->Position, pObject->Angle, light, 4, pObject->Scale);
            break;
        case 83:
            if (rand_fps_check(3))
                CreateParticle(BITMAP_WATERFALL_2, pObject->Position, pObject->Angle, light, 2, pObject->Scale);
            break;
        case 98:
            if (rand_fps_check(3))
            {
                vec3_t localOrigin, position;
                Vector(0.0f, 0.0f, 0.0f, localOrigin);
                pModel->TransformPosition(BoneTransform[1], localOrigin, position, false);
                Vector(0.5f, 0.6f, 0.1f, light);
                CreateParticle(BITMAP_TWINTAIL_WATER, position, pObject->Angle, light, 2);
            }
            break;
    }
}

void RenderChromeProp85(OBJECT* pObject, BMD* pModel)
{
    pModel->BeginRender(pObject->Alpha);
    pModel->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, pObject->Alpha, pObject->BlendMesh, pObject->BlendMeshLight,
                       pObject->BlendMeshTexCoordU, pObject->BlendMeshTexCoordV);
    pModel->RenderMesh(3, RENDER_CHROME | RENDER_DARK, pObject->Alpha, pObject->BlendMesh, pObject->BlendMeshLight,
                       pObject->BlendMeshTexCoordU, pObject->BlendMeshTexCoordV, BITMAP_CHROME);
    pModel->EndRender();
}

void EmitThunderBridgeProp92(OBJECT* pObject, BMD* pModel)
{
    vec3_t localOrigin, startPos, endPos;
    Vector(0.f, 0.f, 0.f, localOrigin);
    pModel->TransformPosition(BoneTransform[1], localOrigin, startPos, false);
    pModel->TransformPosition(BoneTransform[2], localOrigin, endPos, false);
    if (rand() % 30 == 1)
        CreateJoint(BITMAP_JOINT_THUNDER, startPos, endPos, pObject->Angle, 18, NULL, 50.f);
}

void RenderScrollingStreamProp96(OBJECT* pObject, BMD* pModel)
{
    pModel->StreamMesh = 0;
    SetAlphaFuncRef(0.0f);
    pModel->RenderMesh(0, RENDER_TEXTURE, 1.0f, pObject->BlendMesh, pObject->BlendMeshLight,
                       pObject->BlendMeshTexCoordU, -static_cast<int>(WorldTime) % 20000 * 0.00005f);
    SetAlphaFuncRef(0.25f);
    pModel->StreamMesh = -1;
}

void EmitEnergyCoreProp105(OBJECT* pObject, BMD* pModel)
{
    const float lumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.5f;
    vec3_t      localOrigin, position, light;
    Vector(0.0f, 0.0f, 0.0f, localOrigin);
    Vector(lumi, lumi, lumi, light);
    pModel->TransformPosition(BoneTransform[4], localOrigin, position, false);
    CreateParticleFpsChecked(BITMAP_ENERGY, position, pObject->Angle, light, 0, 1.5f);
    CreateSprite(BITMAP_SPARK + 1, position, 10.0f, light, pObject);

    vec3_t startPos, endPos;
    VectorCopy(position, startPos);
    VectorCopy(position, endPos);
    startPos[0] -= 50.f;
    startPos[0] -= rand() % 100;
    endPos[0] += rand() % 80;
    startPos[1] -= rand() % 50;
    endPos[1] += rand() % 50;
    startPos[2] += 10.0f;
    endPos[2] += 10.f;
    if (rand_fps_check(20))
        CreateJoint(BITMAP_JOINT_THUNDER, startPos, endPos, pObject->Angle, 8, NULL, 40.f);
}

void RenderGlowLampProp110(OBJECT* pObject, BMD* pModel)
{
    const float lumi = (sinf(WorldTime * 0.002f) + 1.5f) * 0.5f;
    vec3_t      localOrigin, position, light;
    Vector(lumi * 0.6f, lumi * 1.0f, lumi * 0.8f, light);
    Vector(0.0f, 0.0f, 0.0f, localOrigin);
    pModel->TransformPosition(BoneTransform[1], localOrigin, position, false);
    CreateSprite(BITMAP_LIGHT, position, 1.1f, light, pObject);
}
}  // namespace

bool M37Kanturu1st::RenderKanturu1stObjectVisual(OBJECT* pObject, BMD* pModel)
{
    if (!(IsKanturu1st() || M40GMArea::IsGmArea()))
        return false;

    switch (pObject->Type)
    {
        case 37:
            EmitButterflySpawnerProp(pObject);
            break;
        case 59:
        case 61:
        case 81:
        case 82:
        case 83:
        case 98:
            EmitOutskirtsWaterfallOrFlameProp(pObject, pModel);
            break;
        case 62:
            EmitOutskirtsCloudProp(pObject, 0.04f, 20);
            break;
        case 70:
            RenderBoneSparkProp70(pObject, pModel);
            break;
        case 85:
            RenderChromeProp85(pObject, pModel);
            break;
        case 92:
            EmitThunderBridgeProp92(pObject, pModel);
            break;
        case 96:
            RenderScrollingStreamProp96(pObject, pModel);
            break;
        case 105:
            EmitEnergyCoreProp105(pObject, pModel);
            break;
        case 107:
            EmitOutskirtsCloudProp(pObject, 0.06f, 2);
            break;
        case 108:
            EmitOutskirtsCloudProp(pObject, 0.2f, 7);
            break;
        case 110:
            RenderGlowLampProp110(pObject, pModel);
            break;
    }

    return true;
}

bool M37Kanturu1st::RenderKanturu1stObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (IsKanturu1st() || M40GMArea::IsGmArea())
    {
        switch (o->Type)
        {
            case 103: {
                float fLumi   = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
                o->HiddenMesh = 1;
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

                return true;
            }

            case 76:
            case 77:
            case 91:
            case 92:
            case 95:
            case 105:
                o->m_bRenderAfterCharacter = true;
                return true;
        }
    }

    return RenderKanturu1stMonsterObjectMesh(o, b, ExtraMon);
}

void M37Kanturu1st::RenderKanturu1stAfterObjectMesh(OBJECT* o, BMD* b)
{
    if (!(IsKanturu1st() || M40GMArea::IsGmArea()))
        return;

    switch (o->Type)
    {
        case 76:
            b->BodyLight[0] = 0.52f;
            b->BodyLight[1] = 0.52f;
            b->BodyLight[2] = 0.52f;

            b->StreamMesh = 0;
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          -(int)WorldTime % 100000 * 0.00001f, o->BlendMeshTexCoordV);
            b->StreamMesh = -1;
            break;

        case 95: {
            b->BeginRender(o->Alpha);

            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_CHROME7 | RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            b->EndRender();
            vec3_t Light, p, Position;
            for (int i = 0; i < 10; ++i)
            {
                Vector(0.0f, 0.0f, 0.0f, p);
                b->TransformPosition(BoneTransform[i], p, Position, false);
                Vector(0.1f, 0.1f, 0.3f, Light);
                CreateSprite(BITMAP_SPARK + 1, Position, 7.5f, Light, o);
            }
        }
        break;

        case 105:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            break;

        case 77:
        case 91:
        case 92:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            break;
    }
}
