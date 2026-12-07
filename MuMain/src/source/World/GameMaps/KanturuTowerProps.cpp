// Purpose: Kanturu tower environment mesh and visual hooks.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kanturu map hooks and encounter state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Render/Models/BoneManager.h"
#include "Core/Time/CTimCheck.h"
#include "Audio/DSPlaySound.h"
#include "World/MapInfra/MapManager.h"

#include "World/GameMaps/KanturuTowerState.h"

extern unsigned int WindowWidth;

bool M39Kanturu3rd::RenderKanturu3rdObjectVisual(OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return false;

    vec3_t Position, Light;

    switch (o->Type)
    {
        case 0: {
            vec3_t p, Pos, Light;

            if (!g_Direction.m_CKanturu.GetMayaExplotion())
                o->HiddenMesh = 0;

            if (g_Direction.m_CKanturu.m_iMayaState >= KANTURU_MAYA_DIRECTION_MONSTER1 &&
                g_Direction.m_CKanturu.m_iMayaState <= KANTURU_MAYA_DIRECTION_ENDCYCLE)
                o->Position[2] = -749.5f;

            if (g_Direction.m_CKanturu.GetMayaAppear())
            {
                if (o->Position[2] >= -749.5f)
                {
                    g_Direction.m_CKanturu.SetMayaAppear(false);
                    o->Position[2] = -749.5f;
                }

                EarthQuake = (float)(rand() % 6 - 3) * 2.0f;
                o->Position[2] += 13.0f;

                PlayBuffer(SOUND_KANTURU_3RD_MAYA_INTRO);
            }
            else
            {
                Vector(0.08f, 0.08f, 0.08f, Light);
                Vector(rand() % 20 - 30.0f, rand() % 20 - 30.0f, 0.0f, p);
                b->TransformPosition(BoneTransform[34], p, Pos, false);
                if (o->AnimationFrame >= 5.0f && o->AnimationFrame < 12.5f)
                    CreateParticleFpsChecked(BITMAP_SMOKE, Pos, o->Angle, Light, 43, 1.5f);
            }

            if (g_Direction.m_CKanturu.m_iMayaState == KANTURU_MAYA_DIRECTION_ENDCYCLE ||
                g_Direction.m_CKanturu.m_iKanturuState == KANTURU_STATE_STANDBY)
            {
                //KanturuDirection.SetMayaAppear(false);
                o->Position[2] = -2749.5f;
            }

            MayaAction(o, b);
        }
        break;
        case 1: {
            if (o->HiddenMesh != -2)
            {
                vec3_t Light;
                Vector(0.0f, 0.03f, 0.04f, Light);
                for (int i = 0; i < 10; ++i)
                {
                    CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 1, o->Scale, o);
                }
            }
            o->HiddenMesh = -2;
        }
        break;
        case 5: {
            float fLumi = (sinf(WorldTime * 0.002f) + 2.0f) * 0.5f;
            Vector(fLumi * 0.3f, fLumi * 0.5f, fLumi * 1.0f, Light);
            vec3_t vPos;
            Vector(-1.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[1], vPos, Position, false);
            CreateSprite(BITMAP_LIGHT, Position, fLumi / 2.4, Light, o);
            CreateSprite(BITMAP_SHINY + 1, Position, fLumi / 2.4, Light, o, (float)((int)(WorldTime / 2) % 360));
            CreateSprite(BITMAP_SHINY + 1, Position, fLumi / 2.4, Light, o, (float)((int)(WorldTime / 4) % 360));
        }
        break;
        case 11: {
            if (o->HiddenMesh != -2)
            {
                vec3_t Light;
                Vector(0.1f, 0.1f, 0.1f, Light);
                for (int i = 0; i < 10; ++i)
                {
                    CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 3, o->Scale, o);
                }
            }
            o->HiddenMesh = -2;
        }
        break;
        case 32: {
            if (rand_fps_check(3))
            {
                Vector(0.4f, 0.6f, 0.7f, Light);
                CreateParticle(BITMAP_TWINTAIL_WATER, o->Position, o->Angle, Light, 1);
            }
        }
        break;
        case 46: {
            if (o->HiddenMesh != -2)
            {
                vec3_t Light;
                Vector(0.25f, 0.25f, 0.25f, Light);
                for (int i = 0; i < 20; ++i)
                {
                    CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 7, o->Scale, o);
                }
            }
            o->HiddenMesh = -2;
        }
        break;
        case 74: {
            if (KanturuSuccessMap)
                o->HiddenMesh = -2;
            else
            {
                if (rand_fps_check(5))
                    CreateJoint(BITMAP_JOINT_THUNDER + 1, o->Position, o->Position, o->Angle, 11, NULL,
                                o->Scale * 15.0f);
            }
        }
        break;
        case 47: {
            if (rand_fps_check(5))
                CreateJoint(BITMAP_JOINT_THUNDER + 1, o->Position, o->Position, o->Angle, 11, NULL, o->Scale * 15.0f);
        }
        break;
        case 48: {
            if (rand_fps_check(3))
            {
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, o->Light, 10, o->Scale, o);
            }
        }
        break;
        case 49: {
            if (o->HiddenMesh != -2)
            {
                vec3_t Light;
                Vector(0.0f, 0.06f, 0.10f, Light);
                for (int i = 0; i < 10; ++i)
                {
                    CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 1, o->Scale, o);
                }
            }
            o->HiddenMesh = -2;
        }
        break;
        case 50: {
            if (o->HiddenMesh != -2)
            {
                vec3_t Light;
                Vector(0.1f, 0.1f, 0.1f, Light);
                for (int i = 0; i < 10; ++i)
                {
                    CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 4, o->Scale, o);
                }
            }
            o->HiddenMesh = -2;
        }
        break;
        case 52: {
            if (rand_fps_check(3))
            {
                Vector(0.5f, 1.f, 0.7f, o->Light);
                CreateParticle(BITMAP_TRUE_BLUE, o->Position, o->Angle, o->Light, 1, o->Scale);
            }
        }
        break;
        case 53: {
            if (rand_fps_check(3))
            {
                Vector(0.3f, 0.3f, 0.3f, o->Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 46, o->Scale);
            }
        }
        break;
        case 54: {
            if (rand_fps_check(3))
            {
                o->HiddenMesh = -1;
                CreateJoint(BITMAP_JOINT_THUNDER, o->Position, o->Position, o->Angle, 19, NULL, o->Scale * 10.0f);
            }
        }
        break;
    }
    return true;
}

bool M39Kanturu3rd::RenderKanturu3rdObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (IsInKanturu3rd())
    {
        switch (o->Type)
        {
            case 0:  // Maya
            {
                if (g_Direction.m_CKanturu.GetMayaExplotion())
                {
                    o->Light[0] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
                    o->Light[1] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
                    o->Light[2] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

                    VectorCopy(o->Light, b->BodyLight);

                    if (o->Light[0] <= 0.05f)
                    {
                        o->Light[0]   = 0.05f;
                        o->Light[1]   = 0.05f;
                        o->Light[2]   = 0.05f;
                        o->HiddenMesh = -2;
                    }
                }
                else
                    Vector(1.0f, 1.0f, 1.0f, o->Light);

                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(5, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(6, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(7, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(8, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);

                if (g_Direction.m_CKanturu.GetMayaExplotion())
                {
                    VectorCopy(o->Light, b->BodyLight);
                }
                else
                {
                    Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
                }
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);

                if (g_Direction.m_CKanturu.GetMayaExplotion())
                {
                    o->StartPosition[0] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
                    o->StartPosition[1] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
                    o->StartPosition[2] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

                    VectorCopy(o->StartPosition, b->BodyLight);
                }
                else
                {
                    b->BodyLight[0] = sinf(WorldTime * 0.001f) * 0.12f + 0.05f;
                    b->BodyLight[1] = sinf(WorldTime * 0.001f) * 0.12f + 0.3f;
                    b->BodyLight[2] = sinf(WorldTime * 0.001f) * 0.12f + 0.21f;

                    VectorCopy(b->BodyLight, o->StartPosition);
                }

                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_MAYA_BODY);
                if (g_Direction.m_CKanturu.GetMayaExplotion())
                {
                    VectorCopy(o->Light, b->BodyLight);
                }
                else
                {
                    Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
                }
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
            }
                return true;
            case 2: {
                b->RenderMesh(0, RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, BITMAP_CHROME2);
                Vector(0.3f, 0.3f, 0.3f, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }
                return true;
            case 15:
            case 16:
            case 17: {
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              -(int)WorldTime % 10000 * 0.0005f);
            }
                return true;
            case 33: {
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              -(int)WorldTime % 2000 * 0.0005f);
            }
                return true;
            case 40:
            case 41:
            case 42: {
                Vector(0.6f, 0.7f, 1.f, b->BodyLight);
                b->RenderMesh(1, RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                Vector(0.7f, 0.6, 0.7f, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              -(int)WorldTime % 200000 * 0.00001f);
            }
                return true;
            case 43: {
                vec3_t Light;
                VectorCopy(b->BodyLight, Light);
                b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              -0.1f + (int)WorldTime % 5000 * 0.0001f, BITMAP_KANTURU3RD_OBJECT);
                VectorCopy(Light, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->BodyLight[0] = sinf(WorldTime * 0.0015f) * 0.2f + 0.4f;
                b->BodyLight[1] = sinf(WorldTime * 0.0015f) * 0.2f + 0.4f;
                b->BodyLight[2] = sinf(WorldTime * 0.0015f) * 0.2f + 0.4f;
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
            }
                return true;
            case MODEL_SMELTING_NPC: {
                Vector(1.f, 1.f, 1.f, b->BodyLight);
                b->RenderMesh(0, RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                Vector(10.f, 10.f, 10.f, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 3, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              (int)WorldTime % 2000 * 0.001f);
            }
                return true;
            case MODEL_MAYASTAR: {
                VectorCopy(o->Light, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                Vector(1.f, 1.f, 1.f, b->BodyLight);
            }
                return true;
            case MODEL_MAYASTONE1: {
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
            }
            case MODEL_MAYASTONE2:
            case MODEL_MAYASTONE3:
            case MODEL_MAYASTONE4:
            case MODEL_MAYASTONE5:
            case MODEL_MAYASTONEFIRE: {
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }
                return true;
            case 8:
            case 10:
            case 19:
            case 20:
            case 21:
            case 24:
            case 25:
            case 73: {
                o->m_bRenderAfterCharacter = true;
            }
                return true;
        }
    }

    return RenderKanturu3rdMonsterObjectMesh(o, b, ExtraMon);
}

void M39Kanturu3rd::RenderKanturu3rdAfterObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (IsInKanturu3rd())
    {
        switch (o->Type)
        {
            case 8: {
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(5, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }
            break;
            case 10: {
                b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(5, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(6, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(7, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }
            break;
            case 19: {
                o->HiddenMesh = 7;
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                o->HiddenMesh = -1;

                b->RenderMesh(7, RENDER_TEXTURE, o->Alpha, 7, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              -(int)WorldTime % 10000 * 0.0001f);
            }
            break;
            case 20: {
                o->HiddenMesh = 6;
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                o->HiddenMesh = -1;

                b->RenderMesh(6, RENDER_TEXTURE, o->Alpha, 6, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              -(int)WorldTime % 10000 * 0.0001f);
            }
            break;
            case 21: {
                b->BodyLight[0] = sinf(WorldTime * 0.002f) * 0.2f + 0.5f;
                b->BodyLight[1] = sinf(WorldTime * 0.002f) * 0.2f + 0.5f;
                b->BodyLight[2] = sinf(WorldTime * 0.002f) * 0.2f + 0.5f;
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }
            break;
            case 24:
            case 25: {
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }
            break;
            case 73: {
                if (!KanturuSuccessMap)
                {
                    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight,
                                  o->BlendMeshTexCoordU, (int)WorldTime % 10000 * 0.0002f);
                    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight,
                                  (int)WorldTime % 10000 * 0.0002f, o->BlendMeshTexCoordV);
                }
            }
            break;
            case MODEL_STORM3: {
                VectorCopy(o->Light, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                Vector(1.f, 1.f, 1.f, b->BodyLight);
            }
            break;
            case MODEL_MAYAHANDSKILL: {
                VectorCopy(o->Light, b->BodyLight);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              -(int)WorldTime % 2000 * 0.001f);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight,
                              -(int)WorldTime % 2000 * 0.001f, o->BlendMeshTexCoordV);
            }
            break;
        }
    }
}
