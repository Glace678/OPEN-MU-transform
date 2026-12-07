// Purpose: Kanturu outskirts creature mesh and visual hooks.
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

bool M37Kanturu1st::RenderKanturu1stMonsterObjectMesh(OBJECT* o, BMD* b, int ExtraMon)
{
    switch (o->Type)
    {
        case MODEL_BERSERK: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);

            if (o->CurrentAction == MONSTER01_DIE)
                return true;

            float fLumi = sinf(WorldTime * 0.002f) + 1.0f;
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_BERSERK_EFFECT);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_BERSERK_WP_EFFECT);

            return true;
        }
        break;
        case MODEL_GIGANTIS: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            if (o->CurrentAction != MONSTER01_DIE)
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            return true;
        }
        break;
        case MODEL_GENOCIDER: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        }
        break;
        case MODEL_SPLINTER_WOLF: {
            float fLumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE);
            b->RenderMesh(1, RENDER_TEXTURE);
            b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 2, fLumi);
            b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 3, fLumi);
            b->RenderMesh(4, RENDER_TEXTURE);
            return true;
        }
        break;

        case MODEL_IRON_RIDER: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        }
        break;
        case MODEL_BLADE_HUNTER: {
            if (o->CurrentAction != MONSTER01_DIE)
            {
                float fLumi = sinf(WorldTime * 0.002f) + 1.0f;
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, BITMAP_BLADEHUNTER_EFFECT);
            }
            else
            {
                if (o->Alpha < 0.f)
                    o->Alpha = 0.f;
                o->m_bRenderShadow = false;

                if (o->Alpha > 0.8f)
                {
                    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV, o->HiddenMesh);
                }
                else
                    b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
                b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            }
            return true;
        }
        break;
        case MODEL_SATYROS: {
            vec3_t Light;
            VectorCopy(b->BodyLight, Light);
            b->BeginRender(1.f);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->StreamMesh = 1;
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          WorldTime * 0.0005f);
            b->RenderMesh(3, RENDER_CHROME | RENDER_BRIGHT, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          WorldTime * 0.001f, BITMAP_CHROME);

            float Luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
            Vector(Light[0] * Luminosity, Light[0] * Luminosity, Light[0] * Luminosity, b->BodyLight);
            b->RenderMesh(4, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 2, o->BlendMeshLight, WorldTime * 0.0001f,
                          -WorldTime * 0.0005f);
            b->EndRender();
            return true;
        }
        break;
        case MODEL_KENTAUROS: {
            float fLumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, fLumi);
            b->RenderMesh(1, RENDER_CHROME2 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
        }
        break;
        case MODEL_BERSERKER_WARRIOR: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);

            if (o->CurrentAction == MONSTER01_DIE)
                return true;

            float fLumi = sinf(WorldTime * 0.002f) + 1.0f;
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_BERSERK_EFFECT);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_BERSERK_WP_EFFECT);

            return true;
        }
        break;
        case MODEL_KENTAUROS_WARRIOR: {
            float fLumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, fLumi);
            b->RenderMesh(1, RENDER_CHROME2 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
        }
        break;
        case MODEL_GIGANTIS_WARRIOR: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            if (o->CurrentAction != MONSTER01_DIE)
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            return true;
        }
        break;
        case MODEL_SOCCERBALL: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        }
        break;
    }

    return false;
}

bool M37Kanturu1st::RenderKanturu1stMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_BERSERK: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_BER_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_BER_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_BER_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;

            if (o->CurrentAction == MONSTER01_DIE || o->CurrentAction == MONSTER01_ATTACK1 ||
                o->CurrentAction == MONSTER01_ATTACK2)
                return true;

            vec3_t vPos, vRelative;
            Vector(0.f, 0.f, 0.f, vRelative);
            BoneManager::GetBonePosition(o, L"BERSERK_MOUTH", vRelative, vPos);
            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 42, o->Scale);

            return true;
        }
        break;

        case MODEL_GIGANTIS: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(SOUND_KANTURU_1ST_GIGAN_MOVE1);
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_GIGAN_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_GIGAN_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;

            if (o->CurrentAction == MONSTER01_DIE)
                return true;

            vec3_t EndRelative, EndPos;
            Vector(19.f, -2.f, 0.f, EndRelative);

            b->TransformPosition(o->BoneTransform[7], EndRelative, EndPos, true);

            Vector(0.4f, 0.6f, 0.8f, o->Light);
            CreateSprite(BITMAP_LIGHT, EndPos, 3.0f, o->Light, o, 0.5f);

            float Luminosity;
            Luminosity = sinf(WorldTime * 0.05f) * 0.4f + 0.9f;
            Vector(Luminosity * 0.3f, Luminosity * 0.5f, Luminosity * 0.8f, o->Light);
            CreateSprite(BITMAP_LIGHT, EndPos, 1.0f, o->Light, o);

            return true;
        }
        break;

        case MODEL_GENOCIDER: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_GENO_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_GENO_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_GENO_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;

            if (o->CurrentAction == MONSTER01_WALK && rand_fps_check(1))
            {
                vec3_t vPos, vRelative;
                Vector(0.f, 0.f, 0.f, vRelative);
                BoneManager::GetBonePosition(o, L"GENO_WP", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, o->Scale);

                CreateEffect(MODEL_STONE1 + rand() % 2, vPos, o->Angle, o->Light);
            }
            return true;
        }
        break;
        case MODEL_SPLINTER_WOLF: {
            MoveEye(o, b, 16, 17);

            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_SWOLF_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_SWOLF_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_SWOLF_DIE);
                }
            }
            return true;
        }
        break;
        case MODEL_IRON_RIDER: {
            if (o->CurrentAction != MONSTER01_DIE)
            {
                vec3_t vPos, vRelative;
                vec3_t vLight = {0.8f, 1.0f, 0.8f};
                Vector(0.f, 0.f, 0.f, vRelative);
                vRelative[0] = (float)(4 - rand() % 5);
                vRelative[1] = (float)(4 - rand() % 5);
                vRelative[2] = (float)(4 - rand() % 5);
                BoneManager::GetBonePosition(o, L"IRON_RIDER_BOW_15", vRelative, vPos);
                CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 10, 4.0f);
                BoneManager::GetBonePosition(o, L"IRON_RIDER_BOW_16", vRelative, vPos);
                CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 10, 4.0f);

                if (o->CurrentAction == MONSTER01_WALK)
                {
                    if (rand_fps_check(15))
                        PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_IR_MOVE1 + rand() % 2));
                }
                else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
                {
                    if (o->SubType == FALSE)
                    {
                        o->SubType = TRUE;
                        PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_IR_ATTACK1 + rand() % 2));
                    }
                }
            }
            else
            {
                vec3_t vLight = {1.0f, 1.0f, 1.0f};
                vec3_t vPos, vRelative;
                Vector(0.f, 0.f, 0.f, vRelative);
                BoneManager::GetBonePosition(o, L"IRON_RIDER_BIP01", vRelative, vPos);
                CreateParticleFpsChecked(BITMAP_SMOKE + 3, vPos, o->Angle, vLight, 3, 2.0f);
                CreateParticleFpsChecked(BITMAP_SMOKE + 3, vPos, o->Angle, vLight, 4, 1.0f);
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_IR_DIE);
                }
            }
            return true;
        }
        break;
        case MODEL_SATYROS: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_SATI_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_SATI_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_SATI_DIE);
                }
            }
        }
        break;
        case MODEL_BLADE_HUNTER: {
            if (gMapManager.WorldActive == WD_39KANTURU_3RD &&
                g_Direction.m_CKanturu.m_iKanturuState == KANTURU_STATE_MAYA_BATTLE)
            {
                vec3_t Light;
                float  Scale, Angle;

                o->Distance += 0.05f;
                Scale = o->Distance;

                if (Scale >= 3.0f)
                    o->Distance = 0.1f;

                Angle = (timeGetTime() % 9000) / 10.0f;

                Light[0] = 0.6f - (Scale / 5.0f);
                Light[1] = 0.6f - (Scale / 5.0f);
                Light[2] = 0.6f - (Scale / 5.0f);

                EnableAlphaBlend();
                RenderTerrainAlphaBitmap(BITMAP_ENERGY_RING, o->Position[0], o->Position[1], Scale, Scale, Light,
                                         Angle);

                Vector(0.5f, 0.5f, 0.5f, Light);
                RenderTerrainAlphaBitmap(BITMAP_ENERGY_FIELD, o->Position[0], o->Position[1], 2.0f, 2.0f, Light, Angle);
            }
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(10))
                {
                    if (gMapManager.WorldActive != WD_39KANTURU_3RD)
                        CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, o->Light);

                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_BLADE_MOVE1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_BLADE_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_BLADE_DIE);
                }
            }
        }
        break;
        case MODEL_KENTAUROS: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_KENTA_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_KENTA_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_KENTA_DIE);
                }
            }
            vec3_t vPos, vRelative;
            Vector(0.f, 0.f, 0.f, vRelative);
            if (o->CurrentAction == MONSTER01_DIE && rand_fps_check(1))
            {
                float Scale = 0.3f;
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL_1", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL_2", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_1", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_2", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_3", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, Scale);
            }
            else if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(10))
                {
                    CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, o->Light);
                }
            }
        }
        break;
        case MODEL_BERSERKER_WARRIOR: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_BER_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_BER_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_BER_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;

            if (o->CurrentAction == MONSTER01_DIE || o->CurrentAction == MONSTER01_ATTACK1 ||
                o->CurrentAction == MONSTER01_ATTACK2)
                return true;

            vec3_t vPos, vRelative;
            Vector(0.f, 0.f, 0.f, vRelative);
            BoneManager::GetBonePosition(o, L"BERSERK_MOUTH", vRelative, vPos);
            CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, o->Light, 42, o->Scale);
        }
            return true;
        case MODEL_KENTAUROS_WARRIOR: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_KENTA_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_KENTA_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_KENTA_DIE);
                }
            }
            vec3_t vPos, vRelative;
            Vector(0.f, 0.f, 0.f, vRelative);
            if (o->CurrentAction == MONSTER01_DIE && rand_fps_check(1))
            {
                float Scale = 0.3f;
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL_1", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL_2", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_1", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_2", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, Scale);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_3", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, Scale);
            }
            else
            {
                if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
                {
                    if (rand_fps_check(10))
                    {
                        CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, o->Light);
                    }
                }
            }
        }
            return true;
        case MODEL_GIGANTIS_WARRIOR: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(SOUND_KANTURU_1ST_GIGAN_MOVE1);
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_GIGAN_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_GIGAN_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;

            if (o->CurrentAction == MONSTER01_DIE)
                return true;

            vec3_t EndRelative, EndPos;
            Vector(19.f, -2.f, 0.f, EndRelative);

            b->TransformPosition(o->BoneTransform[7], EndRelative, EndPos, true);

            Vector(0.4f, 0.6f, 0.8f, o->Light);
            CreateSprite(BITMAP_LIGHT, EndPos, 3.0f, o->Light, o, 0.5f);

            float Luminosity;
            Luminosity = sinf(WorldTime * 0.05f) * 0.4f + 0.9f;
            Vector(Luminosity * 0.3f, Luminosity * 0.5f, Luminosity * 0.8f, o->Light);
            CreateSprite(BITMAP_LIGHT, EndPos, 1.0f, o->Light, o);
        }
            return true;
        case MODEL_SOCCERBALL: {
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_GENO_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_1ST_GENO_ATTACK1 + rand() % 2));
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_1ST_GENO_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;

            if (o->CurrentAction == MONSTER01_WALK && rand_fps_check(1))
            {
                vec3_t vPos, vRelative;
                Vector(0.f, 0.f, 0.f, vRelative);
                BoneManager::GetBonePosition(o, L"GENO_WP", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, o->Scale);

                CreateEffect(MODEL_STONE1 + rand() % 2, vPos, o->Angle, o->Light);
            }
        }
            return true;
    }
    return false;
}
