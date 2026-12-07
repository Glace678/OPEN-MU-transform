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

bool  KanturuSuccessMap       = false;
bool  KanturuSuccessMapBackup = false;
int   iMayaAction             = -1;
bool  bMayaSkill2             = false;
int   iMayaSkill2_Counter     = 0;
int   iMayaDie_Counter        = 0;
int   iKanturuResult          = -1;
float fAlpha                  = 0.1f;
int   UserCount               = 0;
int   MonsterCount            = 0;

bool M39Kanturu3rd::IsInKanturu3rd()
{
    return (gMapManager.WorldActive == WD_39KANTURU_3RD) ? true : false;
}

void M39Kanturu3rd::Kanturu3rdInit()
{
    KanturuSuccessMap       = false;
    KanturuSuccessMapBackup = false;
    iMayaAction             = -1;
    bMayaSkill2             = false;
    iMayaSkill2_Counter     = 0;
    iMayaDie_Counter        = 0;
    iKanturuResult          = -1;
    fAlpha                  = 0.1f;
    UserCount               = 0;
    MonsterCount            = 0;
}

bool M39Kanturu3rd::IsSuccessBattle()
{
    if (KanturuSuccessMap)
        return true;
    return false;
}

void M39Kanturu3rd::CheckSuccessBattle(BYTE State, BYTE DetailState)
{
    if (State == KANTURU_STATE_TOWER &&
        (DetailState == KANTURU_TOWER_REVITALIXATION || DetailState == KANTURU_TOWER_NOTIFY))
        KanturuSuccessMap = true;
    else
        KanturuSuccessMap = false;

    if (KanturuSuccessMap == KanturuSuccessMapBackup)
        return;

    KanturuSuccessMapBackup = KanturuSuccessMap;

    if (gMapManager.WorldActive != WD_39KANTURU_3RD)
        return;

    wchar_t FileName[64];
    wchar_t WorldName[32];
    mu_swprintf(WorldName, L"World%d", gMapManager.WorldActive + 1);

    //
    if (KanturuSuccessMap)
    {
        PlayBuffer(SOUND_KANTURU_3RD_MAP_SOUND02);
        mu_swprintf(FileName, L"Data\\%ls\\EncTerrain%d.att", WorldName, (gMapManager.WorldActive + 1) * 10 + 1);
    }
    else
    {
        mu_swprintf(FileName, L"Data\\%ls\\EncTerrain%d.att", WorldName, gMapManager.WorldActive + 1);
    }

    OpenTerrainAttribute(FileName);
}

bool M39Kanturu3rd::CreateKanturu3rdObject(OBJECT* o)
{
    if (!IsInKanturu3rd())
        return false;

    switch (o->Type)
    {
        case 0:
            o->Position[2] -= 2000.0f;
            break;
        case 32:
        case 47:
        case 51:
        case 52:
        case 53:
        case 54:
        case 57:
        case 58:
        case 70:
            o->HiddenMesh = -2;
            break;
    }

    return true;
}

bool M39Kanturu3rd::MoveKanturu3rdObject(OBJECT* o)
{
    if (!IsInKanturu3rd())
        return false;

    float  Luminosity;
    vec3_t Light;

    switch (o->Type)
    {
        case 0: {
        }
        break;
        case 25: {
            PlayBuffer(SOUND_KANTURU_3RD_MAP_SOUND05);
        }
        break;
        case 40:
        case 41:
        case 42: {
            PlayBuffer(SOUND_KANTURU_3RD_MAP_SOUND01);
        }
        break;
        case 45: {
            if (rand_fps_check(3))
            {
                o->HiddenMesh = -2;
                Luminosity    = (float)(rand() % 4 + 3) * 0.3f;
                Vector(Luminosity, Luminosity, Luminosity, Light);
                AddTerrainLight(o->Position[0], o->Position[1], Light, 1 + o->Scale / 2.0f, PrimaryTerrainLight);
            }
        }
        break;
        case 48: {
            o->HiddenMesh = -2;
        }
        break;
        case 50: {
            if (rand_fps_check(3))
            {
                Luminosity = (float)(rand() % 10) * 0.2f;
                Vector(Luminosity, Luminosity, Luminosity, Light);
                AddTerrainLight(o->Position[0], o->Position[1], Light, 1 + o->Scale, PrimaryTerrainLight);
            }
        }
        break;
        case 54: {
            if (o->HiddenMesh == -1)
            {
                o->HiddenMesh = -2;
                Luminosity    = (float)(rand() % 4 + 3) * 0.3f;
                Vector(Luminosity, Luminosity, Luminosity, Light);
                AddTerrainLight(o->Position[0], o->Position[1], Light, 1 + o->Scale / 2.0f, PrimaryTerrainLight);
            }
        }
        break;
        case 71: {
            PlayBuffer(SOUND_KANTURU_3RD_MAP_SOUND04);
        }
        break;
        case 73: {
            PlayBuffer(SOUND_KANTURU_3RD_MAP_SOUND03);
        }
        break;
    }

    PlayBuffer(SOUND_KANTURU_3RD_AMBIENT);

    return true;
}

void M39Kanturu3rd::Kanturu3rdState(BYTE State, BYTE DetailState)
{
    g_Direction.m_CKanturu.GetKanturuAllState(State, DetailState);
}

void M39Kanturu3rd::Kanturu3rdResult(BYTE Result)
{
    switch (Result)
    {
        case 0:
            iKanturuResult = 0;
            break;
        case 1: {
            if (g_Direction.m_CKanturu.m_iKanturuState != KANTURU_STATE_NIGHTMARE_BATTLE)
                break;

            iKanturuResult = 1;
        }
        break;
    }
}

void M39Kanturu3rd::Kanturu3rdUserandMonsterCount(int Count1, int Count2)
{
    UserCount    = Count2;
    MonsterCount = Count1;
}

void M39Kanturu3rd::RenderKanturu3rdinterface()
{
    if (!IsInKanturu3rd() || iKanturuResult == -1)
    {
        return;
    }

    RenderKanturu3rdResultInterface();
}

void M39Kanturu3rd::RenderKanturu3rdResultInterface()
{
    if (iKanturuResult == 1)
        Kanturu3rdSuccess();
    else if (iKanturuResult == 0)
        Kanturu3rdFailed();
    else
    {
        iKanturuResult = -1;
        fAlpha         = 0.1f;
    }
}

void M39Kanturu3rd::Kanturu3rdSuccess()
{
    float fPosX, fPosY, fWidth, fHeight, tu, tv;

    fWidth  = 372.0f;
    fHeight = 99.0f;
    fPosX   = ((float)REFERENCE_WIDTH - fWidth) / 2.0f;
    fPosY   = ((float)REFERENCE_HEIGHT - fHeight) / 2.0f;
    tu      = fWidth / 512.f;
    tv      = fHeight / 128.f;

    if (fAlpha <= 1.0f)
        fAlpha += 0.01f * FPS_ANIMATION_FACTOR;
    else if (fAlpha >= 0.99f && g_Time.GetTimeCheck(3, 5000))
    {
        fAlpha         = 0.1f;
        iKanturuResult = -1;
    }

    EnableAlphaTest();
    RenderBitmap(BITMAP_KANTURU_SUCCESS, fPosX, fPosY, fWidth, fHeight, 0.f, 0.f, tu, tv, true, true, fAlpha);
}

void M39Kanturu3rd::Kanturu3rdFailed()
{
    float fPosX, fPosY, fWidth, fHeight, tu, tv;

    fWidth  = 372.0f;
    fHeight = 99.0f;
    fPosX   = ((float)REFERENCE_WIDTH - fWidth) / 2.0f;
    fPosY   = ((float)REFERENCE_HEIGHT - fHeight) / 2.0f;
    tu      = fWidth / 512.f;
    tv      = fHeight / 128.f;

    if (fAlpha <= 1.0f)
        fAlpha += 0.01f * FPS_ANIMATION_FACTOR;
    else if (fAlpha >= 0.99f && g_Time.GetTimeCheck(4, 5000))
    {
        fAlpha         = 0.1f;
        iKanturuResult = -1;
    }

    EnableAlphaTest();
    RenderBitmap(BITMAP_KANTURU_FAILED, fPosX, fPosY, fWidth, fHeight, 0.f, 0.f, tu, tv, true, true, fAlpha);
}

void M39Kanturu3rd::ChangeBackGroundMusic(int World)
{
    if (World == WD_39KANTURU_3RD)
    {
        if (g_Direction.m_CKanturu.m_iKanturuState == KANTURU_STATE_MAYA_BATTLE ||
            g_Direction.m_CKanturu.m_iKanturuState == KANTURU_STATE_STANDBY)
        {
            StopMp3(MUSIC_KANTURU_TOWER);
            PlayMp3(MUSIC_KANTURU_MAYA_BATTLE);

            if (IsEndMp3())
                StopMp3(MUSIC_KANTURU_MAYA_BATTLE);
        }
        else if (g_Direction.m_CKanturu.m_iKanturuState == KANTURU_STATE_NIGHTMARE_BATTLE)
        {
            StopMp3(MUSIC_KANTURU_TOWER);
            StopMp3(MUSIC_KANTURU_MAYA_BATTLE);
            PlayMp3(MUSIC_KANTURU_NIGHTMARE_BATTLE);

            if (IsEndMp3())
                StopMp3(MUSIC_KANTURU_NIGHTMARE_BATTLE);
        }
        else
        {
            StopMp3(MUSIC_KANTURU_MAYA_BATTLE);
            StopMp3(MUSIC_KANTURU_NIGHTMARE_BATTLE);
            PlayMp3(MUSIC_KANTURU_TOWER);

            if (IsEndMp3())
                StopMp3(MUSIC_KANTURU_TOWER);
        }
    }
    else
    {
        StopMp3(MUSIC_KANTURU_MAYA_BATTLE);
        StopMp3(MUSIC_KANTURU_NIGHTMARE_BATTLE);
        StopMp3(MUSIC_KANTURU_TOWER);
    }
}
