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

namespace
{
void RenderBerserkMonsterMesh(OBJECT* o, BMD* b)
{
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);

    if (o->CurrentAction == MONSTER01_DIE)
        return;

    const float lumi = sinf(WorldTime * 0.002f) + 1.0f;
    b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, lumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  BITMAP_BERSERK_EFFECT);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, lumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  BITMAP_BERSERK_WP_EFFECT);
}

void RenderGigantisMonsterMesh(OBJECT* o, BMD* b)
{
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);

    if (o->CurrentAction != MONSTER01_DIE)
    {
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }

    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void RenderSplinterWolfMesh(OBJECT* o, BMD* b)
{
    const float lumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE);
    b->RenderMesh(1, RENDER_TEXTURE);
    b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 2, lumi);
    b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 3, lumi);
    b->RenderMesh(4, RENDER_TEXTURE);
}

void RenderBladeHunterMesh(OBJECT* o, BMD* b)
{
    if (o->CurrentAction != MONSTER01_DIE)
    {
        const float lumi = sinf(WorldTime * 0.002f) + 1.0f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, lumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_BLADEHUNTER_EFFECT);
        return;
    }

    if (o->Alpha < 0.f)
        o->Alpha = 0.f;
    o->m_bRenderShadow = false;

    if (o->Alpha > 0.8f)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    else
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);
    }
    b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, BITMAP_CHROME);
}

void RenderSatyrosMesh(OBJECT* o, BMD* b)
{
    vec3_t savedLight;
    VectorCopy(b->BodyLight, savedLight);
    b->BeginRender(1.f);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->StreamMesh = 1;
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  WorldTime * 0.0005f);
    b->RenderMesh(3, RENDER_CHROME | RENDER_BRIGHT, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  WorldTime * 0.001f, BITMAP_CHROME);

    const float luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
    Vector(savedLight[0] * luminosity, savedLight[0] * luminosity, savedLight[0] * luminosity, b->BodyLight);
    b->RenderMesh(4, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 2, o->BlendMeshLight, WorldTime * 0.0001f,
                  -WorldTime * 0.0005f);
    b->EndRender();
}

void RenderKentaurosMesh(OBJECT* o, BMD* b)
{
    const float lumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, lumi);
    b->RenderMesh(1, RENDER_CHROME2 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void PlayPairedWalkAttackDieSound(OBJECT* o, ESound walkBaseSound, ESound attackBaseSound, ESound dieSound,
                                  bool resetOnStop)
{
    if (o->CurrentAction == MONSTER01_WALK)
    {
        if (rand_fps_check(15))
            PlayBuffer(static_cast<ESound>(walkBaseSound + rand() % 2));
    }
    else if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
    {
        if (o->SubType == FALSE)
        {
            o->SubType = TRUE;
            PlayBuffer(static_cast<ESound>(attackBaseSound + rand() % 2));
        }
    }
    else if (o->CurrentAction == MONSTER01_DIE)
    {
        if (o->SubType == FALSE)
        {
            o->SubType = TRUE;
            PlayBuffer(dieSound);
        }
    }

    if (resetOnStop && (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2))
        o->SubType = FALSE;
}

void RenderBerserkVisual(OBJECT* o, bool checkFpsForSmoke)
{
    PlayPairedWalkAttackDieSound(o, SOUND_KANTURU_1ST_BER_MOVE1, SOUND_KANTURU_1ST_BER_ATTACK1,
                                 SOUND_KANTURU_1ST_BER_DIE, true);

    if (o->CurrentAction == MONSTER01_DIE || o->CurrentAction == MONSTER01_ATTACK1 ||
        o->CurrentAction == MONSTER01_ATTACK2)
    {
        return;
    }

    vec3_t vPos, vRelative;
    Vector(0.f, 0.f, 0.f, vRelative);
    BoneManager::GetBonePosition(o, L"BERSERK_MOUTH", vRelative, vPos);
    if (checkFpsForSmoke)
    {
        CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, o->Light, 42, o->Scale);
    }
    else
    {
        CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 42, o->Scale);
    }
}

void RenderGigantisVisual(OBJECT* o, BMD* b)
{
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
        return;

    vec3_t endRelative, endPos;
    Vector(19.f, -2.f, 0.f, endRelative);
    b->TransformPosition(o->BoneTransform[7], endRelative, endPos, true);

    Vector(0.4f, 0.6f, 0.8f, o->Light);
    CreateSprite(BITMAP_LIGHT, endPos, 3.0f, o->Light, o, 0.5f);

    const float luminosity = sinf(WorldTime * 0.05f) * 0.4f + 0.9f;
    Vector(luminosity * 0.3f, luminosity * 0.5f, luminosity * 0.8f, o->Light);
    CreateSprite(BITMAP_LIGHT, endPos, 1.0f, o->Light, o);
}

void RenderGenociderVisual(OBJECT* o)
{
    PlayPairedWalkAttackDieSound(o, SOUND_KANTURU_1ST_GENO_MOVE1, SOUND_KANTURU_1ST_GENO_ATTACK1,
                                 SOUND_KANTURU_1ST_GENO_DIE, true);

    if (o->CurrentAction == MONSTER01_WALK && rand_fps_check(1))
    {
        vec3_t vPos, vRelative;
        Vector(0.f, 0.f, 0.f, vRelative);
        BoneManager::GetBonePosition(o, L"GENO_WP", vRelative, vPos);
        CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, o->Scale);
        CreateEffect(MODEL_STONE1 + rand() % 2, vPos, o->Angle, o->Light);
    }
}

void RenderIronRiderVisual(OBJECT* o)
{
    if (o->CurrentAction != MONSTER01_DIE)
    {
        vec3_t vPos, vRelative;
        vec3_t vLight = {0.8f, 1.0f, 0.8f};
        Vector(0.f, 0.f, 0.f, vRelative);
        vRelative[0] = static_cast<float>(4 - rand() % 5);
        vRelative[1] = static_cast<float>(4 - rand() % 5);
        vRelative[2] = static_cast<float>(4 - rand() % 5);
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
        return;
    }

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

void RenderBladeHunterMayaBattleAura(OBJECT* o)
{
    if (gMapManager.WorldActive != WD_39KANTURU_3RD)
        return;
    if (g_Direction.m_CKanturu.m_iKanturuState != KANTURU_STATE_MAYA_BATTLE)
        return;

    o->Distance += 0.05f;
    const float scale = o->Distance;
    if (scale >= 3.0f)
        o->Distance = 0.1f;

    const float angle = (timeGetTime() % 9000) / 10.0f;
    vec3_t      light;
    light[0] = 0.6f - (scale / 5.0f);
    light[1] = 0.6f - (scale / 5.0f);
    light[2] = 0.6f - (scale / 5.0f);

    EnableAlphaBlend();
    RenderTerrainAlphaBitmap(BITMAP_ENERGY_RING, o->Position[0], o->Position[1], scale, scale, light, angle);

    Vector(0.5f, 0.5f, 0.5f, light);
    RenderTerrainAlphaBitmap(BITMAP_ENERGY_FIELD, o->Position[0], o->Position[1], 2.0f, 2.0f, light, angle);
}

void RenderBladeHunterVisual(OBJECT* o)
{
    RenderBladeHunterMayaBattleAura(o);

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

void RenderKentaurosVisual(OBJECT* o)
{
    PlayPairedWalkAttackDieSound(o, SOUND_KANTURU_1ST_KENTA_MOVE1, SOUND_KANTURU_1ST_KENTA_ATTACK1,
                                 SOUND_KANTURU_1ST_KENTA_DIE, false);

    vec3_t vPos, vRelative;
    Vector(0.f, 0.f, 0.f, vRelative);
    if (o->CurrentAction == MONSTER01_DIE && rand_fps_check(1))
    {
        const float scale = 0.3f;
        BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL", vRelative, vPos);
        CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, scale);
        BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL_1", vRelative, vPos);
        CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, scale);
        BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_TAIL_2", vRelative, vPos);
        CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, scale);
        BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_1", vRelative, vPos);
        CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, scale);
        BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_2", vRelative, vPos);
        CreateParticle(BITMAP_SMOKE + 3, vPos, o->Angle, o->Light, 3, scale);
        BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_SPAIN_3", vRelative, vPos);
        CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1, scale);
    }
    else if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
    {
        if (rand_fps_check(10))
            CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, o->Light);
    }
}
}  // namespace

bool M37Kanturu1st::RenderKanturu1stMonsterObjectMesh(OBJECT* o, BMD* b, int ExtraMon)
{
    switch (o->Type)
    {
        case MODEL_BERSERK:
        case MODEL_BERSERKER_WARRIOR:
            RenderBerserkMonsterMesh(o, b);
            return true;
        case MODEL_GIGANTIS:
        case MODEL_GIGANTIS_WARRIOR:
            RenderGigantisMonsterMesh(o, b);
            return true;
        case MODEL_GENOCIDER:
        case MODEL_IRON_RIDER:
        case MODEL_SOCCERBALL:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        case MODEL_SPLINTER_WOLF:
            RenderSplinterWolfMesh(o, b);
            return true;
        case MODEL_BLADE_HUNTER:
            RenderBladeHunterMesh(o, b);
            return true;
        case MODEL_SATYROS:
            RenderSatyrosMesh(o, b);
            return true;
        case MODEL_KENTAUROS:
        case MODEL_KENTAUROS_WARRIOR:
            RenderKentaurosMesh(o, b);
            return true;
    }

    return false;
}

bool M37Kanturu1st::RenderKanturu1stMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_BERSERK:
            RenderBerserkVisual(o, false);
            return true;
        case MODEL_BERSERKER_WARRIOR:
            RenderBerserkVisual(o, true);
            return true;
        case MODEL_GIGANTIS:
        case MODEL_GIGANTIS_WARRIOR:
            RenderGigantisVisual(o, b);
            return true;
        case MODEL_GENOCIDER:
        case MODEL_SOCCERBALL:
            RenderGenociderVisual(o);
            return true;
        case MODEL_SPLINTER_WOLF:
            MoveEye(o, b, 16, 17);
            PlayPairedWalkAttackDieSound(o, SOUND_KANTURU_1ST_SWOLF_MOVE1, SOUND_KANTURU_1ST_SWOLF_ATTACK1,
                                         SOUND_KANTURU_1ST_SWOLF_DIE, false);
            return true;
        case MODEL_IRON_RIDER:
            RenderIronRiderVisual(o);
            return true;
        case MODEL_SATYROS:
            PlayPairedWalkAttackDieSound(o, SOUND_KANTURU_1ST_SATI_MOVE1, SOUND_KANTURU_1ST_SATI_ATTACK1,
                                         SOUND_KANTURU_1ST_SATI_DIE, false);
            return false;
        case MODEL_BLADE_HUNTER:
            RenderBladeHunterVisual(o);
            return false;
        case MODEL_KENTAUROS:
            RenderKentaurosVisual(o);
            return false;
        case MODEL_KENTAUROS_WARRIOR:
            RenderKentaurosVisual(o);
            return true;
    }

    return false;
}
