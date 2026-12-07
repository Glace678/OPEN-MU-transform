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

CGM_RaklionPtr CGM_Raklion::Make()
{
    CGM_RaklionPtr raklion(new CGM_Raklion);
    raklion->Init();
    return raklion;
}

CGM_Raklion::CGM_Raklion() : m_bCanGoBossMap(true)
{
    m_byState       = RAKLION_STATE_IDLE;
    m_byDetailState = BATTLE_OF_SELUPAN_NONE;
    m_Timer.SetTimer(0);
    m_bVisualEffect   = false;
    m_bMusicBossMap   = false;
    m_bBossHeightMove = false;
}

CGM_Raklion::~CGM_Raklion()
{
    Destroy();
}

void CGM_Raklion::Init()
{
    ResetMapRuntimeState();
}

void CGM_Raklion::ResetMapRuntimeState()
{
    m_ambientObjects.clear();
    m_byState = RAKLION_STATE_IDLE;
    m_byDetailState = BATTLE_OF_SELUPAN_NONE;
    m_Timer.SetTimer(0);
    m_bCanGoBossMap = true;
    m_bVisualEffect = false;
    m_bMusicBossMap = false;
    m_bBossHeightMove = false;
}

void CGM_Raklion::Destroy() {}

bool CGM_Raklion::CreateObject(OBJECT* o)
{
    m_ambientObjects.erase(o);
    if (o->Type == 46 || o->Type == 53 || o->Type == 76)
        o->m_bRenderAfterCharacter = true;

    switch (o->Type)
    {
        case MODEL_WARP: {
            /*
        vec3_t Position;
        Vector(o->Position[0], o->Position[1],o->Position[2]+650.f, Position);
        CreateEffect(MODEL_WARP, Position, o->Angle, o->Light, 1);

        Vector(o->Position[0], o->Position[1]+4.0f,o->Position[2]+650.f, Position);
        CreateEffect(MODEL_WARP2, Position, o->Angle, o->Light, 1);

        Vector(o->Position[0], o->Position[1]+20.0f,o->Position[2]+650.f, Position);
        CreateEffect(MODEL_WARP3, Position, o->Angle, o->Light, 1);
        */
        }
            return true;
        case MODEL_WARP4: {
            vec3_t Position;
            Vector(o->Position[0], o->Position[1] - 40.f, o->Position[2] + 520.f, Position);
            CreateEffect(MODEL_WARP4, Position, o->Angle, o->Light, 1);

            Vector(o->Position[0], o->Position[1] - 36.f, o->Position[2] + 520.f, Position);
            CreateEffect(MODEL_WARP5, Position, o->Angle, o->Light, 1);

            Vector(o->Position[0], o->Position[1] - 20.f, o->Position[2] + 520.f, Position);
            CreateEffect(MODEL_WARP6, Position, o->Angle, o->Light, 1);
        }
            return true;
    }

    return false;
}

CHARACTER* CGM_Raklion::CreateMonster(int iType, int PosX, int PosY, int Key)
{
    CHARACTER* pCharacter = NULL;
    switch (iType)
    {
        case MONSTER_ICE_WALKER:
            OpenMonsterModel(MONSTER_MODEL_ICE_WALKER);
            pCharacter = CreateCharacter(Key, MODEL_ICE_WALKER, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 1.0f;
            pCharacter->Object.Scale   = 1.2f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            break;

        case MONSTER_GIANT_MAMMOTH:
            OpenMonsterModel(MONSTER_MODEL_GIANT_MAMMOTH);
            pCharacter = CreateCharacter(Key, MODEL_GIANT_MAMMOTH, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 1.7f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_TAIL", 45);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_TAIL_1", 6);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_TAIL_2", 7);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_SPAIN_1", 3);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_SPAIN_2", 4);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_SPAIN_3", 5);
            break;

        case MONSTER_ICE_GIANT:
            OpenMonsterModel(MONSTER_MODEL_ICE_GIANT);
            pCharacter = CreateCharacter(Key, MODEL_ICE_GIANT, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale    = 1.0f;
            pCharacter->Weapon[0].Type  = -1;
            pCharacter->Weapon[1].Type  = -1;
            pCharacter->Object.LifeTime = 100;
            break;

        case MONSTER_COOLUTIN:
            OpenMonsterModel(MONSTER_MODEL_COOLUTIN);
            pCharacter = CreateCharacter(Key, MODEL_COOLUTIN, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 1.0f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            break;

        case MONSTER_IRON_KNIGHT:
            OpenMonsterModel(MONSTER_MODEL_IRON_KNIGHT);
            pCharacter = CreateCharacter(Key, MODEL_IRON_KNIGHT, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 1.5f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            break;

        case MONSTER_SELUPAN: {
            OpenMonsterModel(MONSTER_MODEL_SELUPAN);
            pCharacter = CreateCharacter(Key, MODEL_SELUPAN, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 2.0f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;

            if (m_byState >= RAKLION_STATE_STANDBY && m_byState <= RAKLION_STATE_READY)
            {
                pCharacter->Object.Position[2] = 1000.f;
                m_bBossHeightMove              = true;
            }
        }
        break;
        case MONSTER_SPIDER_EGGS_1: {
            OpenMonsterModel(MONSTER_MODEL_SPIDER_EGGS_1);
            pCharacter = CreateCharacter(Key, MODEL_SPIDER_EGGS_1, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale           = 0.3f;
            pCharacter->Weapon[0].Type         = -1;
            pCharacter->Weapon[1].Type         = -1;
            pCharacter->Object.EnableShadow    = false;
            pCharacter->Object.m_bRenderShadow = false;
        }
        break;
        case MONSTER_SPIDER_EGGS_2: {
            OpenMonsterModel(MONSTER_MODEL_SPIDER_EGGS_2);
            pCharacter = CreateCharacter(Key, MODEL_SPIDER_EGGS_2, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale           = 0.3f;
            pCharacter->Weapon[0].Type         = -1;
            pCharacter->Weapon[1].Type         = -1;
            pCharacter->Object.EnableShadow    = false;
            pCharacter->Object.m_bRenderShadow = false;
        }
        break;
        case MONSTER_SPIDER_EGGS_3: {
            OpenMonsterModel(MONSTER_MODEL_SPIDER_EGGS_3);
            pCharacter = CreateCharacter(Key, MODEL_SPIDER_EGGS_3, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale           = 0.3f;
            pCharacter->Weapon[0].Type         = -1;
            pCharacter->Weapon[1].Type         = -1;
            pCharacter->Object.EnableShadow    = false;
            pCharacter->Object.m_bRenderShadow = false;
        }
        break;

        case MONSTER_DARK_MAMMOTH: {
            OpenMonsterModel(MONSTER_MODEL_DARK_MAMMOTH);
            pCharacter = CreateCharacter(Key, MODEL_DARK_MAMMOTH, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 1.7f;
            pCharacter->Object.Scale   = 1.9f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_TAIL", 45);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_TAIL_1", 6);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_TAIL_2", 7);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_SPAIN_1", 3);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_SPAIN_2", 4);
            BoneManager::RegisterBone(pCharacter, L"GIANT_MAMUD_BIP_SPAIN_3", 5);
        }
        break;
        case MONSTER_DARK_GIANT: {
            OpenMonsterModel(MONSTER_MODEL_DARK_GIANT);
            pCharacter = CreateCharacter(Key, MODEL_DARK_GIANT, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 1.0f;
            pCharacter->Object.Scale    = 1.1f;
            pCharacter->Weapon[0].Type  = -1;
            pCharacter->Weapon[1].Type  = -1;
            pCharacter->Object.LifeTime = 100;
        }
        break;

        case MONSTER_DARK_COOLUTIN: {
            OpenMonsterModel(MONSTER_MODEL_DARK_COOLUTIN);
            pCharacter = CreateCharacter(Key, MODEL_DARK_COOLUTIN, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 1.0f;
            pCharacter->Object.Scale   = 1.3f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_DARK_IRON_KNIGHT: {
            OpenMonsterModel(MONSTER_MODEL_DARK_IRON_KNIGHT);
            pCharacter = CreateCharacter(Key, MODEL_DARK_IRON_KNIGHT, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 1.5f;
            pCharacter->Object.Scale   = 1.8f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
        }
        break;
    }

    return pCharacter;
}

bool CGM_Raklion::MoveObject(OBJECT* o)
{
    if (IsIceCity() == false)
        return false;

    StepAmbientObject(*o);
    if (o->Type == 82 && !m_bCanGoBossMap)
    {
        o->AnimationFrame = 0.0f;
        o->PriorAnimationFrame = 0.0f;
    }

    switch (o->Type)
    {
        case 22: {
            o->BlendMeshLight = (float)sinf(WorldTime * 0.001f) + 1.0f;
            return true;
        }
        break;
        case 70:
        case 80: {
            o->HiddenMesh = -2;
            return true;
        }
        break;
    }

    MoveEffect();

    return false;
}

void CGM_Raklion::PlayObjectSound(OBJECT* o) {}

bool CGM_Raklion::CanGoBossMap()
{
    return m_bCanGoBossMap;
}

void CGM_Raklion::SetCanGoBossMap()
{
    if (m_byState <= RAKLION_STATE_NOTIFY_3)
    {
        m_bCanGoBossMap = true;
    }
    else
    {
        m_bCanGoBossMap = false;
    }
}

void CGM_Raklion::SetState(BYTE byState, BYTE byDetailState)
{
    if (byState == RAKLION_STATE_DETAIL_STATE)
    {
        m_byDetailState = byDetailState;

        if (m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_2 || m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_3 ||
            m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_5 || m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_6)
        {
            PlayBuffer(SOUND_RAKLION_SERUFAN_RAGE);
        }
    }
    else
    {
        m_byState = byState;

        if (m_byState == RAKLION_STATE_NOTIFY_1 || m_byState == RAKLION_STATE_STANDBY)
        {
            PlayBuffer(SOUND_WIND01);
        }
        else if (m_byState == RAKLION_STATE_READY)
        {
            PlayBuffer(SOUND_RAKLION_SERUFAN_WORD1);
            m_bMusicBossMap = true;
        }
        else if (m_byState == RAKLION_STATE_END)
        {
            m_bMusicBossMap = false;
        }

        SetCanGoBossMap();

        SetEffect();
    }
}

void CGM_Raklion::SetEffect()
{
    if (m_byState == RAKLION_STATE_NOTIFY_1)
    {
        m_Timer.SetTimer(500);
        m_bVisualEffect = true;
    }
    else if (m_byState == RAKLION_STATE_STANDBY)
    {
        m_Timer.SetTimer(1000);
        m_bVisualEffect = true;
    }
}

void CGM_Raklion::MoveEffect()
{
    if (m_bVisualEffect == false)
    {
        return;
    }

    if (m_byState <= RAKLION_STATE_STANDBY)
    {
        m_Timer.UpdateTime();

        if (m_Timer.IsTime() == true)
        {
            m_Timer.ResetTimer();
            m_bVisualEffect = false;

            if (m_byState == RAKLION_STATE_STANDBY)
            {
                EarthQuake = 0.f;
            }
        }
        else
        {
            if (rand_fps_check(2))
            {
                CreateMapEffect();
            }
        }
    }
    else
    {
        m_Timer.ResetTimer();
        m_bVisualEffect = false;
        EarthQuake      = 0.f;
    }
}

void CGM_Raklion::CreateMapEffect()
{
    if (m_byState <= RAKLION_STATE_NOTIFY_1)
    {
        float   fScale = 1.f;
        vec3_t  vPos, vLight;
        OBJECT* pObject = &Hero->Object;

        for (int i = 0; i < 5; ++i)
        {
            Vector(1.f, 1.0f, 1.0f, vLight);
            VectorCopy(pObject->Position, vPos);
            vPos[0] += (rand() % 1600 - 800.f);
            vPos[1] += (rand() % 1600 - 800.f);
            vPos[2] = 600.f + rand() % 100;

            fScale     = 2.0f + (rand() % 20) / 5.0f;
            int iIndex = MODEL_EFFECT_BROKEN_ICE0;

            CreateEffect(iIndex, vPos, pObject->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);

            VectorCopy(pObject->Position, vPos);
            vPos[0] += (rand() % 1600 - 800.f);
            vPos[1] += (rand() % 1600 - 800.f);
            vPos[2] = 600.f + rand() % 100;

            fScale = 0.5f + (rand() % 10) / 5.0f;
            iIndex = MODEL_EFFECT_BROKEN_ICE2;

            CreateEffect(iIndex, vPos, pObject->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);

            VectorCopy(pObject->Position, vPos);
            vPos[0] += (rand() % 1600 - 800.f);
            vPos[1] += (rand() % 1600 - 800.f);
            vPos[2] = 600.f + rand() % 100;

            Vector(1.f, 0.8f, 0.8f, vLight);
            fScale = 0.005f + (rand() % 10) / 200.0f;
            CreateEffect(MODEL_FALL_STONE_EFFECT, vPos, pObject->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);

            Vector(0.4f, 0.4f, 0.5f, vLight);
            fScale = 0.5f + (rand() % 10) / 20.0f;
            for (int k = 0; k < 3; ++k)
            {
                VectorCopy(pObject->Position, vPos);
                vPos[0] += (rand() % 1000 - 500.f);
                vPos[1] += (rand() % 1000 - 500.f);
                vPos[2] = 760.f + rand() % 150;
                fScale  = 0.2f + (rand() % 20) / 40.0f;
                CreateParticle(BITMAP_WATERFALL_3 + (rand() % 2), vPos, pObject->Angle, vLight, 13, fScale);
            }
        }
    }
    else if (m_byState == RAKLION_STATE_STANDBY)
    {
        vec3_t  vPos, vLight;
        float   fScale  = 1.f;
        OBJECT* pObject = &Hero->Object;
        Vector(0.3f, 0.5f, 1.f, vLight);

        EarthQuake = (float)(rand() % 2 - 2) * 0.5f;

        VectorCopy(pObject->Position, vPos);
        vPos[0] += (rand() % 2000 - 1000.f);
        vPos[1] += (rand() % 2000 - 1000.f);
        vPos[2] = 500.f + rand() % 100;

        fScale     = 2.0f + (rand() % 20) / 5.0f;
        int iIndex = MODEL_EFFECT_BROKEN_ICE1;

        CreateEffect(iIndex, vPos, pObject->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);

        VectorCopy(pObject->Position, vPos);
        vPos[0] += (rand() % 2000 - 1000.f);
        vPos[1] += (rand() % 2000 - 1000.f);
        vPos[2] = 500.f + rand() % 100;

        fScale = 0.5f + (rand() % 10) / 5.0f;
        iIndex = MODEL_EFFECT_BROKEN_ICE3;

        CreateEffect(iIndex, vPos, pObject->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);

        VectorCopy(pObject->Position, vPos);
        vPos[0] += (rand() % 2000 - 1000.f);
        vPos[1] += (rand() % 2000 - 1000.f);
        vPos[2] = 500.f + rand() % 100;

        Vector(1.f, 0.8f, 0.8f, vLight);
        fScale = 0.05f + (rand() % 10) / 20.0f;
        CreateEffect(MODEL_FALL_STONE_EFFECT, vPos, pObject->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);
    }
}

void CGM_Raklion::PlayBGM()
{
    if (gMapManager.WorldActive == WD_57ICECITY)
    {
        PlayMp3(MUSIC_RAKLION);
    }
    else
    {
        StopMp3(MUSIC_RAKLION);
    }

    if (gMapManager.WorldActive == WD_58ICECITY_BOSS && m_bMusicBossMap == true)
    {
        PlayMp3(MUSIC_RAKLION_BOSS);
    }
    else
    {
        StopMp3(MUSIC_RAKLION_BOSS);
    }
}
