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

namespace
{
void EmitBoneDualFlare(OBJECT* o, const wchar_t* boneName, float lightScale, float blueScale, vec3_t light)
{
    vec3_t position;
    BoneManager::GetBonePosition(o, boneName, position);
    CreateSprite(BITMAP_LIGHT, position, lightScale, light, o);
    CreateSprite(BITMAP_FLARE_BLUE, position, blueScale, light, o);
}

void EmitOffsetBoneDualFlare(OBJECT* o, const wchar_t* boneName, float offsetX, float lightScale, float blueScale,
                             vec3_t light)
{
    vec3_t position;
    Vector(offsetX, 0.0f, 0.0f, position);
    BoneManager::GetBonePosition(o, boneName, position, position);
    CreateSprite(BITMAP_LIGHT, position, lightScale, light, o);
    CreateSprite(BITMAP_FLARE_BLUE, position, blueScale, light, o);
}

void EmitNightmareBodyFlares(OBJECT* o, vec3_t light)
{
    EmitBoneDualFlare(o, L"Body_Bone1", 0.3f, 0.5f, light);
    EmitBoneDualFlare(o, L"Body_Bone2", 0.3f, 0.5f, light);
    EmitBoneDualFlare(o, L"Body_Bone3", 0.3f, 0.5f, light);
    EmitBoneDualFlare(o, L"Body_Bone4", 0.3f, 0.5f, light);
    EmitOffsetBoneDualFlare(o, L"Body_Bone5", 5.0f, 0.3f, 0.5f, light);
    EmitOffsetBoneDualFlare(o, L"Body_Bone6", 9.0f, 0.3f, 0.5f, light);
    EmitOffsetBoneDualFlare(o, L"Body_Bone7", 6.0f, 0.4f, 0.7f, light);
    EmitBoneDualFlare(o, L"Body_Bone8", 0.4f, 0.7f, light);
    EmitBoneDualFlare(o, L"Body_Bone9", 0.4f, 0.7f, light);
    EmitBoneDualFlare(o, L"Body_Bone10", 0.4f, 0.7f, light);
    EmitOffsetBoneDualFlare(o, L"Body_Bone11", 10.0f, 0.4f, 0.7f, light);
    EmitBoneDualFlare(o, L"Body_Bone12", 0.4f, 0.7f, light);
}

void RenderNightmareMonsterVisual(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
        return;

    MoveEye(o, b, 9, 10, 39, 40);

    vec3_t position, light;
    Vector(1.0f, 1.0f, 1.0f, light);
    EmitNightmareBodyFlares(o, light);

    BoneManager::GetBonePosition(o, L"Body_Bone13", position);
    CreateParticleFpsChecked(BITMAP_FIRE + 1, position, o->Angle, light, 3, 1.7f);

    EmitOffsetBoneDualFlare(o, L"Sword_Bone1", 3.0f, 0.3f, 0.6f, light);
    EmitOffsetBoneDualFlare(o, L"Sword_Bone2", 3.0f, 0.3f, 0.6f, light);

    Vector(0.0f, -2.0f, 0.0f, position);
    BoneManager::GetBonePosition(o, L"Eye_Bone1", position, position);
    CreateSprite(BITMAP_FLARE_BLUE, position, 0.3f, light, o);
    Vector(4.0f, -4.0f, 0.0f, position);
    BoneManager::GetBonePosition(o, L"Eye_Bone2", position, position);
    CreateSprite(BITMAP_FLARE_BLUE, position, 0.3f, light, o);

    BoneManager::GetBonePosition(o, L"Windmill_Bone1", position);
    if (rand_fps_check(2))
        CreateParticle(BITMAP_SPARK + 1, position, o->Angle, light, 16, 1.0f);
}

void EmitOffsetHandFlare(OBJECT* o, const wchar_t* boneName, int bitmapId, float offsetX, float offsetY, float offsetZ,
                         float scale, vec3_t light)
{
    vec3_t position;
    Vector(offsetX, offsetY, offsetZ, position);
    BoneManager::GetBonePosition(o, boneName, position, position);
    CreateSprite(bitmapId, position, scale, light, o);
}

void RenderMayaLeftHandVisual(OBJECT* o, BMD* b)
{
    o->m_bRenderShadow = false;
    if (o->CurrentAction == MONSTER01_DIE)
        return;

    MoveEye(o, b, 5, 11, 17, 29, 23);

    vec3_t light;
    Vector(0.5f, 0.5f, 0.8f, light);

    EmitOffsetHandFlare(o, L"L_Hand01", BITMAP_FLARE_BLUE, 0.0f, 0.0f, 0.0f, 1.3f, light);
    EmitOffsetHandFlare(o, L"L_Hand01", BITMAP_FLARE_BLUE, -10.0f, 0.0f, 3.0f, 0.7f, light);
    EmitOffsetHandFlare(o, L"L_Hand02", BITMAP_FLARE_BLUE, 0.0f, 0.0f, 0.0f, 1.3f, light);
    EmitOffsetHandFlare(o, L"L_Hand02", BITMAP_FLARE_BLUE, -12.0f, 5.0f, 0.0f, 0.7f, light);
    EmitOffsetHandFlare(o, L"L_Hand03", BITMAP_FLARE_BLUE, 0.0f, 0.0f, 0.0f, 1.3f, light);
    EmitOffsetHandFlare(o, L"L_Hand03", BITMAP_FLARE_BLUE, -12.0f, 5.0f, 0.0f, 0.7f, light);
    EmitOffsetHandFlare(o, L"L_Hand04", BITMAP_FLARE_BLUE, 0.0f, 0.0f, 0.0f, 1.3f, light);
    EmitOffsetHandFlare(o, L"L_Hand04", BITMAP_FLARE_BLUE, -10.0f, 5.0f, 0.0f, 0.7f, light);
    EmitOffsetHandFlare(o, L"L_Hand05", BITMAP_FLARE_BLUE, 0.0f, 0.0f, 0.0f, 1.3f, light);
    EmitOffsetHandFlare(o, L"L_Hand05", BITMAP_FLARE_BLUE, -8.0f, 9.0f, 0.0f, 0.7f, light);

    const wchar_t* const knuckleBones[5] = {L"L_Hand21", L"L_Hand22", L"L_Hand23", L"L_Hand24", L"L_Hand25"};
    for (const wchar_t* boneName : knuckleBones)
        EmitOffsetHandFlare(o, boneName, BITMAP_FLARE_BLUE, 0.0f, 0.0f, 0.0f, 1.0f, light);
}

void RenderMayaRightHandVisual(OBJECT* o, BMD* b)
{
    o->m_bRenderShadow = false;
    if (o->CurrentAction == MONSTER01_DIE)
        return;

    MoveEye(o, b, 5, 20, 31, 42, 53);

    vec3_t light;
    Vector(0.5f, 0.3f, 0.3f, light);

    EmitOffsetHandFlare(o, L"R_Hand01", BITMAP_FLARE_RED, -2.0f, 0.0f, 4.0f, 1.5f, light);
    EmitOffsetHandFlare(o, L"R_Hand01", BITMAP_FLARE_RED, -10.0f, -3.0f, 3.0f, 0.7f, light);
    EmitOffsetHandFlare(o, L"R_Hand02", BITMAP_FLARE_RED, -1.0f, -2.0f, 4.0f, 1.5f, light);
    EmitOffsetHandFlare(o, L"R_Hand02", BITMAP_FLARE_RED, -10.0f, -3.0f, 5.0f, 0.7f, light);
    EmitOffsetHandFlare(o, L"R_Hand03", BITMAP_FLARE_RED, 0.0f, 0.0f, 4.0f, 1.3f, light);
    EmitOffsetHandFlare(o, L"R_Hand03", BITMAP_FLARE_RED, -10.0f, 0.0f, 4.0f, 0.7f, light);
    EmitOffsetHandFlare(o, L"R_Hand04", BITMAP_FLARE_RED, 0.0f, 0.0f, 4.0f, 1.3f, light);
    EmitOffsetHandFlare(o, L"R_Hand04", BITMAP_FLARE_RED, -10.0f, 1.0f, 4.0f, 0.7f, light);
    EmitOffsetHandFlare(o, L"R_Hand05", BITMAP_FLARE_RED, 6.0f, 3.0f, 3.0f, 1.3f, light);
    EmitOffsetHandFlare(o, L"R_Hand05", BITMAP_FLARE_RED, -5.0f, 10.0f, 5.0f, 0.7f, light);

    EmitOffsetHandFlare(o, L"R_Hand11", BITMAP_FLARE_RED, 0.0f, 0.0f, -5.0f, 1.0f, light);
    EmitOffsetHandFlare(o, L"R_Hand12", BITMAP_FLARE_RED, 0.0f, 0.0f, -2.0f, 1.0f, light);
    EmitOffsetHandFlare(o, L"R_Hand13", BITMAP_FLARE_RED, 0.0f, 0.0f, -5.0f, 1.0f, light);
    EmitOffsetHandFlare(o, L"R_Hand14", BITMAP_FLARE_RED, 0.0f, 0.0f, -5.0f, 1.0f, light);
    EmitOffsetHandFlare(o, L"R_Hand15", BITMAP_FLARE_RED, 10.0f, -4.0f, 0.0f, 1.0f, light);
}

void RenderSmeltingNpcVisual(OBJECT* o)
{
    vec3_t position, light;
    o->Scale    = 2.5f;
    position[0] = o->Position[0] + static_cast<float>(rand() % 250 - 125);
    position[1] = o->Position[1] + static_cast<float>(rand() % 250 - 125);
    position[2] = o->Position[2] - static_cast<float>(rand() % 100) + 50.0f;

    if (rand_fps_check(10))
    {
        Vector(0.5f, 1.0f, 0.8f, light);
        CreateParticle(BITMAP_SPARK + 1, position, o->Angle, light, 17, 0.6f);
    }
}

void RenderPersonaObjectMesh(OBJECT* o, BMD* b)
{
    const float lumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, lumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  BITMAP_PRSONA_EFFECT);
    b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 2, lumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  BITMAP_PRSONA_EFFECT2);
}

void RenderTwinTailObjectMesh(OBJECT* o, BMD* b)
{
    const float lumi  = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
    const float lumi2 = sinf(WorldTime * 0.002f) + 1.f;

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
    b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 2, lumi2, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  BITMAP_TWINTAIL_EFFECT);
    b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 3, lumi);
}

void RenderDreadfearObjectMesh(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_DIE)
    {
        o->Alpha -= 0.1f * FPS_ANIMATION_FACTOR;
        if (o->Alpha <= 0.0f)
            o->Alpha = 0.0f;
    }
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
}

void RenderNightmareObjectMesh(OBJECT* o, BMD* b)
{
    b->BeginRender(1.f);

    Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
    for (int meshIndex = 0; meshIndex < 4; ++meshIndex)
    {
        b->RenderMesh(meshIndex, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
    }

    const float lumi = (sinf(WorldTime * 0.003f) + 1.f) * 0.35f;
    Vector(lumi, lumi, lumi, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, BITMAP_NIGHTMARE_EFFECT2);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, BITMAP_NIGHTMARE_EFFECT1);

    if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
    {
        Vector(0.7f, 0.7f, 1.0f, b->BodyLight);
        b->RenderMesh(2, RENDER_BRIGHT | RENDER_CHROME2, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME2, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }

    b->EndRender();
}

void RenderMayaLeftHandObjectMesh(OBJECT* o, BMD* b)
{
    b->BeginRender(1.f);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, BITMAP_CHROME);
    b->EndRender();
}

void RenderMayaRightHandObjectMesh(OBJECT* o, BMD* b)
{
    b->BeginRender(1.f);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->EndRender();
}

void RenderTowerEffectObjectMesh(OBJECT* o, BMD* b)
{
    VectorCopy(o->Light, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    Vector(1.f, 1.f, 1.f, b->BodyLight);
}
}  // namespace

bool M39Kanturu3rd::RenderKanturu3rdMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return false;

    switch (o->Type)
    {
        case MODEL_DARK_SKULL_SOLDIER_5:
            RenderNightmareMonsterVisual(o, b);
            return true;
        case MODEL_MAYA_HAND_LEFT:
            RenderMayaLeftHandVisual(o, b);
            return true;
        case MODEL_MAYA_HAND_RIGHT:
            RenderMayaRightHandVisual(o, b);
            return true;
        case MODEL_MAYA:
            return true;
        case MODEL_SMELTING_NPC:
            RenderSmeltingNpcVisual(o);
            return true;
    }

    return false;
}

bool M39Kanturu3rd::RenderKanturu3rdMonsterObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    switch (o->Type)
    {
        case MODEL_PERSONA:
            RenderPersonaObjectMesh(o, b);
            return true;
        case MODEL_TWIN_TAIL:
            RenderTwinTailObjectMesh(o, b);
            return true;
        case MODEL_DREADFEAR:
            RenderDreadfearObjectMesh(o, b);
            return true;
        case MODEL_DARK_SKULL_SOLDIER_5:
            RenderNightmareObjectMesh(o, b);
            return true;
        case MODEL_MAYA_HAND_LEFT:
            RenderMayaLeftHandObjectMesh(o, b);
            return true;
        case MODEL_MAYA_HAND_RIGHT:
            RenderMayaRightHandObjectMesh(o, b);
            return true;
        case MODEL_SUMMON:
        case MODEL_STORM2:
            RenderTowerEffectObjectMesh(o, b);
            return true;
    }
    return false;
}
