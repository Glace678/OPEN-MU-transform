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

namespace
{
void RenderMayaBossPropVisual(OBJECT* o, BMD* b)
{
    if (!g_Direction.m_CKanturu.GetMayaExplotion())
        o->HiddenMesh = 0;

    if (g_Direction.m_CKanturu.m_iMayaState >= KANTURU_MAYA_DIRECTION_MONSTER1 &&
        g_Direction.m_CKanturu.m_iMayaState <= KANTURU_MAYA_DIRECTION_ENDCYCLE)
    {
        o->Position[2] = -749.5f;
    }

    if (g_Direction.m_CKanturu.GetMayaAppear())
    {
        if (o->Position[2] >= -749.5f)
        {
            g_Direction.m_CKanturu.SetMayaAppear(false);
            o->Position[2] = -749.5f;
        }

        EarthQuake = static_cast<float>(rand() % 6 - 3) * 2.0f;
        o->Position[2] += 13.0f;
        PlayBuffer(SOUND_KANTURU_3RD_MAYA_INTRO);
    }
    else
    {
        vec3_t offset, worldPos, light;
        Vector(0.08f, 0.08f, 0.08f, light);
        Vector(rand() % 20 - 30.0f, rand() % 20 - 30.0f, 0.0f, offset);
        b->TransformPosition(BoneTransform[34], offset, worldPos, false);
        if (o->AnimationFrame >= 5.0f && o->AnimationFrame < 12.5f)
            CreateParticleFpsChecked(BITMAP_SMOKE, worldPos, o->Angle, light, 43, 1.5f);
    }

    if (g_Direction.m_CKanturu.m_iMayaState == KANTURU_MAYA_DIRECTION_ENDCYCLE ||
        g_Direction.m_CKanturu.m_iKanturuState == KANTURU_STATE_STANDBY)
    {
        o->Position[2] = -2749.5f;
    }

    M39Kanturu3rd::MayaAction(o, b);
}

void EmitHiddenTowerCloudProp(OBJECT* o, float lightR, float lightG, float lightB, int subType, int count)
{
    if (o->HiddenMesh != -2)
    {
        vec3_t light;
        Vector(lightR, lightG, lightB, light);
        for (int i = 0; i < count; ++i)
            CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, light, subType, o->Scale, o);
    }
    o->HiddenMesh = -2;
}

void RenderTowerCrystalProp5(OBJECT* o, BMD* b)
{
    const float lumi = (sinf(WorldTime * 0.002f) + 2.0f) * 0.5f;
    vec3_t      localPos, position, light;
    Vector(lumi * 0.3f, lumi * 0.5f, lumi * 1.0f, light);
    Vector(-1.0f, 0.0f, 0.0f, localPos);
    b->TransformPosition(BoneTransform[1], localPos, position, false);
    const float fastAngle = static_cast<float>(static_cast<int>(WorldTime / 2) % 360);
    const float slowAngle = static_cast<float>(static_cast<int>(WorldTime / 4) % 360);
    CreateSprite(BITMAP_LIGHT, position, lumi / 2.4, light, o);
    CreateSprite(BITMAP_SHINY + 1, position, lumi / 2.4, light, o, fastAngle);
    CreateSprite(BITMAP_SHINY + 1, position, lumi / 2.4, light, o, slowAngle);
}

void EmitTowerAmbientPropEffect(OBJECT* o)
{
    switch (o->Type)
    {
        case 32:
            if (rand_fps_check(3))
            {
                vec3_t light;
                Vector(0.4f, 0.6f, 0.7f, light);
                CreateParticle(BITMAP_TWINTAIL_WATER, o->Position, o->Angle, light, 1);
            }
            break;
        case 74:
            if (KanturuSuccessMap)
            {
                o->HiddenMesh = -2;
            }
            else if (rand_fps_check(5))
            {
                CreateJoint(BITMAP_JOINT_THUNDER + 1, o->Position, o->Position, o->Angle, 11, NULL, o->Scale * 15.0f);
            }
            break;
        case 47:
            if (rand_fps_check(5))
                CreateJoint(BITMAP_JOINT_THUNDER + 1, o->Position, o->Position, o->Angle, 11, NULL, o->Scale * 15.0f);
            break;
        case 48:
            if (rand_fps_check(3))
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, o->Light, 10, o->Scale, o);
            break;
        case 52:
            if (rand_fps_check(3))
            {
                Vector(0.5f, 1.f, 0.7f, o->Light);
                CreateParticle(BITMAP_TRUE_BLUE, o->Position, o->Angle, o->Light, 1, o->Scale);
            }
            break;
        case 53:
            if (rand_fps_check(3))
            {
                Vector(0.3f, 0.3f, 0.3f, o->Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 46, o->Scale);
            }
            break;
        case 54:
            if (rand_fps_check(3))
            {
                o->HiddenMesh = -1;
                CreateJoint(BITMAP_JOINT_THUNDER, o->Position, o->Position, o->Angle, 19, NULL, o->Scale * 10.0f);
            }
            break;
    }
}

void UpdateMayaPrimaryExplosionLight(OBJECT* o, BMD* b)
{
    if (g_Direction.m_CKanturu.GetMayaExplotion())
    {
        const float decay = static_cast<float>(pow(1.0f / 1.02f, FPS_ANIMATION_FACTOR));
        o->Light[0] *= decay;
        o->Light[1] *= decay;
        o->Light[2] *= decay;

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
    {
        Vector(1.0f, 1.0f, 1.0f, o->Light);
    }
}

void ApplyMayaOverlayBodyLight(OBJECT* o, BMD* b, bool isExplosion)
{
    if (isExplosion)
    {
        VectorCopy(o->Light, b->BodyLight);
    }
    else
    {
        Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
    }
}

void RenderMayaPropObjectMesh(OBJECT* o, BMD* b)
{
    UpdateMayaPrimaryExplosionLight(o, b);

    const int primaryMeshes[8] = {0, 2, 3, 4, 5, 6, 7, 8};
    for (int meshIndex : primaryMeshes)
    {
        b->RenderMesh(meshIndex, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
    }

    ApplyMayaOverlayBodyLight(o, b, g_Direction.m_CKanturu.GetMayaExplotion());
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, BITMAP_CHROME);

    if (g_Direction.m_CKanturu.GetMayaExplotion())
    {
        const float decay = static_cast<float>(pow(1.0f / 1.02f, FPS_ANIMATION_FACTOR));
        o->StartPosition[0] *= decay;
        o->StartPosition[1] *= decay;
        o->StartPosition[2] *= decay;
        VectorCopy(o->StartPosition, b->BodyLight);
    }
    else
    {
        b->BodyLight[0] = sinf(WorldTime * 0.001f) * 0.12f + 0.05f;
        b->BodyLight[1] = sinf(WorldTime * 0.001f) * 0.12f + 0.3f;
        b->BodyLight[2] = sinf(WorldTime * 0.001f) * 0.12f + 0.21f;
        VectorCopy(b->BodyLight, o->StartPosition);
    }

    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, BITMAP_MAYA_BODY);

    ApplyMayaOverlayBodyLight(o, b, g_Direction.m_CKanturu.GetMayaExplotion());
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void RenderTowerProp43Mesh(OBJECT* o, BMD* b)
{
    vec3_t savedLight;
    VectorCopy(b->BodyLight, savedLight);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  -0.1f + static_cast<int>(WorldTime) % 5000 * 0.0001f, BITMAP_KANTURU3RD_OBJECT);
    VectorCopy(savedLight, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);

    const float pulse = sinf(WorldTime * 0.0015f) * 0.2f + 0.4f;
    Vector(pulse, pulse, pulse, b->BodyLight);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void RenderSmeltingNpcPropMesh(OBJECT* o, BMD* b)
{
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    b->RenderMesh(0, RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    Vector(10.f, 10.f, 10.f, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 3, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  static_cast<int>(WorldTime) % 2000 * 0.001f);
}

bool TryRenderTowerEncounterModelMesh(OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_SMELTING_NPC:
            RenderSmeltingNpcPropMesh(o, b);
            return true;
        case MODEL_MAYASTAR:
            VectorCopy(o->Light, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            return true;
        case MODEL_MAYASTONE1:
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
        case MODEL_MAYASTONE2:
        case MODEL_MAYASTONE3:
        case MODEL_MAYASTONE4:
        case MODEL_MAYASTONE5:
        case MODEL_MAYASTONEFIRE:
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
    }

    return false;
}

bool TryRenderTowerLocalPropMesh(OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case 0:
            RenderMayaPropObjectMesh(o, b);
            return true;
        case 2:
            b->RenderMesh(0, RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_CHROME2);
            Vector(0.3f, 0.3f, 0.3f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
        case 15:
        case 16:
        case 17:
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          -static_cast<int>(WorldTime) % 10000 * 0.0005f);
            return true;
        case 33:
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          -static_cast<int>(WorldTime) % 2000 * 0.0005f);
            return true;
        case 40:
        case 41:
        case 42:
            Vector(0.6f, 0.7f, 1.f, b->BodyLight);
            b->RenderMesh(1, RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(0.7f, 0.6f, 0.7f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          -static_cast<int>(WorldTime) % 200000 * 0.00001f);
            return true;
        case 43:
            RenderTowerProp43Mesh(o, b);
            return true;
        case 8:
        case 10:
        case 19:
        case 20:
        case 21:
        case 24:
        case 25:
        case 73:
            o->m_bRenderAfterCharacter = true;
            return true;
    }

    return TryRenderTowerEncounterModelMesh(o, b);
}

void RenderSequencedTextureMeshesWithBrightZero(OBJECT* o, BMD* b, int maxMeshIndex)
{
    for (int meshIndex = 1; meshIndex <= maxMeshIndex; ++meshIndex)
    {
        b->RenderMesh(meshIndex, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
    }
    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void RenderBodyWithScrollingSingleMesh(OBJECT* o, BMD* b, int scrollMesh)
{
    o->HiddenMesh = scrollMesh;
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    o->HiddenMesh = -1;

    b->RenderMesh(scrollMesh, RENDER_TEXTURE, o->Alpha, scrollMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  -static_cast<int>(WorldTime) % 10000 * 0.0001f);
}

void RenderTowerAfterProp24Or25Mesh(OBJECT* o, BMD* b)
{
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void RenderTowerAfterStorm3Mesh(OBJECT* o, BMD* b)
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

bool M39Kanturu3rd::RenderKanturu3rdObjectVisual(OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return false;

    switch (o->Type)
    {
        case 0:
            RenderMayaBossPropVisual(o, b);
            break;
        case 1:
            EmitHiddenTowerCloudProp(o, 0.0f, 0.03f, 0.04f, 1, 10);
            break;
        case 5:
            RenderTowerCrystalProp5(o, b);
            break;
        case 11:
            EmitHiddenTowerCloudProp(o, 0.1f, 0.1f, 0.1f, 3, 10);
            break;
        case 46:
            EmitHiddenTowerCloudProp(o, 0.25f, 0.25f, 0.25f, 7, 20);
            break;
        case 49:
            EmitHiddenTowerCloudProp(o, 0.0f, 0.06f, 0.10f, 1, 10);
            break;
        case 50:
            EmitHiddenTowerCloudProp(o, 0.1f, 0.1f, 0.1f, 4, 10);
            break;
        case 32:
        case 47:
        case 48:
        case 52:
        case 53:
        case 54:
        case 74:
            EmitTowerAmbientPropEffect(o);
            break;
    }
    return true;
}

bool M39Kanturu3rd::RenderKanturu3rdObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (IsInKanturu3rd() && TryRenderTowerLocalPropMesh(o, b))
        return true;

    return RenderKanturu3rdMonsterObjectMesh(o, b, ExtraMon);
}

void M39Kanturu3rd::RenderKanturu3rdAfterObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (!IsInKanturu3rd())
        return;

    switch (o->Type)
    {
        case 8:
            RenderSequencedTextureMeshesWithBrightZero(o, b, 5);
            break;
        case 10:
            RenderSequencedTextureMeshesWithBrightZero(o, b, 7);
            break;
        case 19:
            RenderBodyWithScrollingSingleMesh(o, b, 7);
            break;
        case 20:
            RenderBodyWithScrollingSingleMesh(o, b, 6);
            break;
        case 21: {
            const float pulse = sinf(WorldTime * 0.002f) * 0.2f + 0.5f;
            Vector(pulse, pulse, pulse, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            break;
        }
        case 24:
        case 25:
            RenderTowerAfterProp24Or25Mesh(o, b);
            break;
        case 73:
            if (!KanturuSuccessMap)
            {
                const float scroll = static_cast<int>(WorldTime) % 10000 * 0.0002f;
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              scroll);
                b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, scroll,
                              o->BlendMeshTexCoordV);
            }
            break;
        case MODEL_STORM3:
            RenderTowerAfterStorm3Mesh(o, b);
            break;
        case MODEL_MAYAHANDSKILL: {
            const float scroll = -static_cast<int>(WorldTime) % 2000 * 0.001f;
            VectorCopy(o->Light, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          scroll);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, scroll,
                          o->BlendMeshTexCoordV);
            break;
        }
    }
}
