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

bool M37Kanturu1st::RenderKanturu1stObjectVisual(OBJECT* pObject, BMD* pModel)
{
    if (!(IsKanturu1st() || M40GMArea::IsGmArea()))
        return false;

    vec3_t Light, p, Position;

    switch (pObject->Type)
    {
        case 37: {
            int time = timeGetTime() % 1024;
            if (time >= 0 && time < 10)
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateEffect(MODEL_BUTTERFLY01, pObject->Position, pObject->Angle, Light, 3, pObject);
            }
            pObject->HiddenMesh = -2;  // Hide Object
        }
        break;
        case 59:
            if (rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, pObject->Position, pObject->Angle, Light, 21, pObject->Scale);
            }
            break;
        case 61:
            if (rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_TRUE_FIRE, pObject->Position, pObject->Angle, Light, 0, pObject->Scale);
            }
            break;
        case 62:
            if (pObject->HiddenMesh != -2)
            {
                Vector(0.04f, 0.04f, 0.04f, Light);
                for (int i = 0; i < 20; ++i)
                    CreateParticleFpsChecked(BITMAP_CLOUD, pObject->Position, pObject->Angle, Light, 20, pObject->Scale,
                                             pObject);
            }
            break;
        case 70:
            float Luminosity;
            Vector(0.0f, 0.0f, 0.0f, p);
            pModel->TransformPosition(BoneTransform[6], p, Position, false);
            Luminosity = (float)sinf(WorldTime * 0.002f) + 1.8f;
            Vector(0.8f, 0.4f, 0.2f, Light);
            CreateSprite(BITMAP_SPARK + 1, Position, Luminosity * 7.0f, Light, pObject);
            Vector(0.65f, 0.65f, 0.65f, Light);
            CreateSprite(BITMAP_SPARK + 1, Position, Luminosity * 4.0f, Light, pObject);
            break;
        case 81:
            Vector(1.f, 1.f, 1.f, Light);
            if (rand_fps_check(2))
                CreateParticle(BITMAP_WATERFALL_1, pObject->Position, pObject->Angle, Light, 2, pObject->Scale);
            break;
        case 82:
            Vector(1.f, 1.f, 1.f, Light);
            CreateParticleFpsChecked(BITMAP_WATERFALL_3, pObject->Position, pObject->Angle, Light, 4, pObject->Scale);
            break;
        case 83:
            Vector(1.f, 1.f, 1.f, Light);
            if (rand_fps_check(3))
                CreateParticle(BITMAP_WATERFALL_2, pObject->Position, pObject->Angle, Light, 2, pObject->Scale);
            break;
        case 85:
            pModel->BeginRender(pObject->Alpha);
            pModel->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, pObject->Alpha, pObject->BlendMesh,
                               pObject->BlendMeshLight, pObject->BlendMeshTexCoordU, pObject->BlendMeshTexCoordV);
            pModel->RenderMesh(3, RENDER_CHROME | RENDER_DARK, pObject->Alpha, pObject->BlendMesh,
                               pObject->BlendMeshLight, pObject->BlendMeshTexCoordU, pObject->BlendMeshTexCoordV,
                               BITMAP_CHROME);
            pModel->EndRender();
            break;
        case 92: {
            vec3_t EndRelative, StartPos, EndPos;
            Vector(0.f, 0.f, 0.f, EndRelative);
            pModel->TransformPosition(BoneTransform[1], EndRelative, StartPos, false);
            pModel->TransformPosition(BoneTransform[2], EndRelative, EndPos, false);
            if (rand() % 30 == 1)
                CreateJoint(BITMAP_JOINT_THUNDER, StartPos, EndPos, pObject->Angle, 18, NULL, 50.f);
        }
        break;
        case 96:
            pModel->StreamMesh = 0;
            SetAlphaFuncRef(0.0f);
            pModel->RenderMesh(0, RENDER_TEXTURE, 1.0f, pObject->BlendMesh, pObject->BlendMeshLight,
                               pObject->BlendMeshTexCoordU, -(int)WorldTime % 20000 * 0.00005f);
            SetAlphaFuncRef(0.25f);
            pModel->StreamMesh = -1;
            break;
        case 98:
            if (rand_fps_check(3))
            {
                vec3_t vPos;
                Vector(0.0f, 0.0f, 0.0f, vPos);
                pModel->TransformPosition(BoneTransform[1], vPos, Position, false);
                Vector(0.5f, 0.6f, 0.1f, Light);
                CreateParticle(BITMAP_TWINTAIL_WATER, Position, pObject->Angle, Light, 2);
            }
            break;
        case 105: {
            float  fLumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.5f;
            vec3_t vPos;
            Vector(0.0f, 0.0f, 0.0f, vPos);
            Vector(fLumi, fLumi, fLumi, Light);
            pModel->TransformPosition(BoneTransform[4], vPos, Position, false);
            CreateParticleFpsChecked(BITMAP_ENERGY, Position, pObject->Angle, Light, 0, 1.5f);
            CreateSprite(BITMAP_SPARK + 1, Position, 10.0f, Light, pObject);
            vec3_t StartPos, EndPos;
            VectorCopy(Position, StartPos);
            VectorCopy(Position, EndPos);
            StartPos[0] -= 50.f;
            StartPos[0] -= rand() % 100;
            EndPos[0] += rand() % 80;
            StartPos[1] -= rand() % 50;
            EndPos[1] += rand() % 50;
            StartPos[2] += 10.0f;
            EndPos[2] += 10.f;
            if (rand_fps_check(20))
                CreateJoint(BITMAP_JOINT_THUNDER, StartPos, EndPos, pObject->Angle, 8, NULL, 40.f);
        }
        break;
        case 107:
            if (pObject->HiddenMesh != -2)
            {
                vec3_t Light;
                Vector(0.06f, 0.06f, 0.06f, Light);
                for (int i = 0; i < 20; ++i)
                    CreateParticleFpsChecked(BITMAP_CLOUD, pObject->Position, pObject->Angle, Light, 2, pObject->Scale,
                                             pObject);
            }
            break;
        case 108:
            if (pObject->HiddenMesh != -2)
            {
                vec3_t Light;
                Vector(0.2f, 0.2f, 0.2f, Light);
                for (int i = 0; i < 20; ++i)
                    CreateParticleFpsChecked(BITMAP_CLOUD, pObject->Position, pObject->Angle, Light, 7, pObject->Scale,
                                             pObject);
            }
            break;
        case 110: {
            float fLumi = (sinf(WorldTime * 0.002f) + 1.5f) * 0.5f;
            Vector(fLumi * 0.6f, fLumi * 1.0f, fLumi * 0.8f, Light);
            vec3_t vPos;
            Vector(0.0f, 0.0f, 0.0f, vPos);
            pModel->TransformPosition(BoneTransform[1], vPos, Position, false);
            CreateSprite(BITMAP_LIGHT, Position, 1.1f, Light, pObject);
        }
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
