// Purpose: Kanturu tower creature detail and trail hooks.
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

void M39Kanturu3rd::MoveKanturu3rdBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return;

    switch (o->Type)
    {
        case MODEL_DARK_SKULL_SOLDIER_5: {
            if ((o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK4) &&
                o->AnimationFrame <= 5.9f)
            {
                vec3_t Light;
                Vector(1.0f, 1.0f, 1.0f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    fAnimationFrame += fSpeedPerFrame;

                    Vector(10.f, 0.f, 0.f, StartRelative);
                    Vector(10.f, -10.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[32], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[38], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 80);
                }
            }
        }
        break;
        case MODEL_MAYA_HAND_LEFT: {
        }
        break;
        case MODEL_MAYA_HAND_RIGHT: {
        }
        break;
        case MODEL_MAYA: {
        }
        break;
    }
}

bool M39Kanturu3rd::RenderKanturu3rdMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return false;

    vec3_t Position, Light;

    switch (o->Type)
    {
        case MODEL_DARK_SKULL_SOLDIER_5: {
            if (o->CurrentAction == MONSTER01_DIE)
                return true;

            MoveEye(o, b, 9, 10, 39, 40);

            Vector(1.0f, 1.0f, 1.0f, Light);
            Vector(0.0f, 0.0f, 0.0f, Position);

            BoneManager::GetBonePosition(o, L"Body_Bone1", Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.5f, Light, o);
            BoneManager::GetBonePosition(o, L"Body_Bone2", Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.5f, Light, o);
            BoneManager::GetBonePosition(o, L"Body_Bone3", Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.5f, Light, o);
            BoneManager::GetBonePosition(o, L"Body_Bone4", Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.5f, Light, o);
            Vector(5.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"Body_Bone5", Position, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.5f, Light, o);
            Vector(9.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"Body_Bone6", Position, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.5f, Light, o);
            Vector(6.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"Body_Bone7", Position, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);
            BoneManager::GetBonePosition(o, L"Body_Bone8", Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);
            BoneManager::GetBonePosition(o, L"Body_Bone9", Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);
            BoneManager::GetBonePosition(o, L"Body_Bone10", Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);
            Vector(10.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"Body_Bone11", Position, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);
            BoneManager::GetBonePosition(o, L"Body_Bone12", Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);

            BoneManager::GetBonePosition(o, L"Body_Bone13", Position);
            CreateParticleFpsChecked(BITMAP_FIRE + 1, Position, o->Angle, Light, 3, 1.7f);

            Vector(3.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"Sword_Bone1", Position, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.6f, Light, o);
            Vector(3.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"Sword_Bone2", Position, Position);
            CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.6f, Light, o);

            Vector(0.0f, -2.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"Eye_Bone1", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.3f, Light, o);
            Vector(4.0f, -4.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"Eye_Bone2", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.3f, Light, o);

            BoneManager::GetBonePosition(o, L"Windmill_Bone1", Position);
            if (rand_fps_check(2))
                CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 16, 1.0f);
        }
            return true;
        case MODEL_MAYA_HAND_LEFT: {
            o->m_bRenderShadow = false;

            if (o->CurrentAction == MONSTER01_DIE)
                return true;

            MoveEye(o, b, 5, 11, 17, 29, 23);

            Vector(0.5f, 0.5f, 0.8f, Light);

            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand01", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.3f, Light, o);
            Vector(-10.0f, 0.0f, 3.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand01", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);

            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand02", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.3f, Light, o);
            Vector(-12.0f, 5.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand02", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);

            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand03", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.3f, Light, o);
            Vector(-12.0f, 5.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand03", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);

            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand04", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.3f, Light, o);
            Vector(-10.0f, 5.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand04", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);

            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand05", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.3f, Light, o);
            Vector(-8.0f, 9.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand05", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 0.7f, Light, o);

            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand21", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.0f, Light, o);
            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand22", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.0f, Light, o);
            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand23", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.0f, Light, o);
            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand24", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.0f, Light, o);
            Vector(0.0f, 0.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"L_Hand25", Position, Position);
            CreateSprite(BITMAP_FLARE_BLUE, Position, 1.0f, Light, o);
        }
            return true;
        case MODEL_MAYA_HAND_RIGHT: {
            o->m_bRenderShadow = false;

            if (o->CurrentAction == MONSTER01_DIE)
                return true;

            MoveEye(o, b, 5, 20, 31, 42, 53);

            Vector(0.5f, 0.3f, 0.3f, Light);

            Vector(-2.0f, 0.0f, 4.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand01", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.5f, Light, o);
            Vector(-10.0f, -3.0f, 3.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand01", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 0.7f, Light, o);

            Vector(-1.0f, -2.0f, 4.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand02", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.5f, Light, o);
            Vector(-10.0f, -3.0f, 5.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand02", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 0.7f, Light, o);

            Vector(0.0f, 0.0f, 4.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand03", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.3f, Light, o);
            Vector(-10.0f, 0.0f, 4.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand03", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 0.7f, Light, o);

            Vector(0.0f, 0.0f, 4.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand04", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.3f, Light, o);
            Vector(-10.0f, 1.0f, 4.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand04", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 0.7f, Light, o);

            Vector(6.0f, 3.0f, 3.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand05", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.3f, Light, o);
            Vector(-5.0f, 10.0f, 5.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand05", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 0.7f, Light, o);

            Vector(0.0f, 0.0f, -5.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand11", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.0f, Light, o);
            Vector(0.0f, 0.0f, -2.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand12", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.0f, Light, o);
            Vector(0.0f, 0.0f, -5.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand13", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.0f, Light, o);
            Vector(0.0f, 0.0f, -5.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand14", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.0f, Light, o);
            Vector(10.0f, -4.0f, 0.0f, Position);
            BoneManager::GetBonePosition(o, L"R_Hand15", Position, Position);
            CreateSprite(BITMAP_FLARE_RED, Position, 1.0f, Light, o);
        }
            return true;
        case MODEL_MAYA: {
        }
            return true;
        case MODEL_SMELTING_NPC: {
            o->Scale    = 2.5f;
            Position[0] = o->Position[0] + (float)(rand() % 250 - 125);
            Position[1] = o->Position[1] + (float)(rand() % 250 - 125);
            Position[2] = o->Position[2] - (float)(rand() % 100) + 50.0f;

            if (rand_fps_check(10))
            {
                Vector(0.5f, 1.0f, 0.8f, Light);
                CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 17, 0.6f);
            }
        }
            return true;
    }

    return false;
}

bool M39Kanturu3rd::RenderKanturu3rdMonsterObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    switch (o->Type)
    {
        case MODEL_PERSONA: {
            float fLumi2 = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi2, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_PRSONA_EFFECT);
            b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 2, fLumi2, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_PRSONA_EFFECT2);
            return true;
        }
        break;
        case MODEL_TWIN_TAIL: {
            float fLumi  = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
            float fLumi2 = (sinf(WorldTime * 0.002f) + 1.f);

            if (o->CurrentAction != MONSTER01_DIE)
            {
                Vector(0.9f, 0.9f, 1.0f, b->BodyLight);
            }
            else
            {
                Vector(0.3f, 1.0f, 0.2f, b->BodyLight);
            }

            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 2, fLumi2, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_TWINTAIL_EFFECT);
            b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 3, fLumi);
            return true;
        }
        break;
        case MODEL_DREADFEAR: {
            if (o->CurrentAction == MONSTER01_DIE)
            {
                o->Alpha -= 0.1f * FPS_ANIMATION_FACTOR;
                if (o->Alpha <= 0.0f)
                {
                    o->Alpha = 0.0f;
                }
            }
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        }
        break;
        case MODEL_DARK_SKULL_SOLDIER_5: {
            b->BeginRender(1.f);

            b->BodyLight[0] = 1.0f;
            b->BodyLight[1] = 1.0f;
            b->BodyLight[2] = 1.0f;

            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            float fLumi = (sinf(WorldTime * 0.003f) + 1.f) * 0.35f;

            b->BodyLight[0] = fLumi;
            b->BodyLight[1] = fLumi;
            b->BodyLight[2] = fLumi;

            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_NIGHTMARE_EFFECT2);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_NIGHTMARE_EFFECT1);

            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                b->BodyLight[0] = 0.7f;
                b->BodyLight[1] = 0.7f;
                b->BodyLight[2] = 1.0f;

                b->RenderMesh(2, RENDER_BRIGHT | RENDER_CHROME2, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME2, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }

            b->EndRender();
        }
            return true;
        case MODEL_MAYA_HAND_LEFT: {
            b->BeginRender(1.f);

            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);

            b->EndRender();
        }
            return true;
        case MODEL_MAYA_HAND_RIGHT: {
            b->BeginRender(1.f);

            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

            b->EndRender();
        }
            return true;
        case MODEL_SUMMON:
        case MODEL_STORM2: {
            VectorCopy(o->Light, b->BodyLight)
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
        }
            return true;
    }
    return false;
}
