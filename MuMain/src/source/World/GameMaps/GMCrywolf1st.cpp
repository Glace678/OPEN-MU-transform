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
#include "Engine/Object/ZzzInterface.h"
#include "Audio/DSPlaySound.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/Cinematic/CMVP1stDirection.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "I18N/All.h"

extern void MonsterMoveSandSmoke(OBJECT* o);
extern void MonsterDieSandSmoke(OBJECT* o);
#include "UI/Legacy/UIControls.h"
#include "World/GameMaps/CrywolfState.h"

BYTE m_AltarState[5] = {2, 2, 2, 2, 2};

bool    View_Bal           = false;
char    Suc_Or_Fail        = -1;
char    View_Suc_Or_Fail   = -1;
float   Deco_Insert        = 0.f;
char    Message_Box        = 0;
wchar_t Box_String[2][200] = {};
int     Dark_elf_Num       = 0;
int     Button_Down        = 0;
int     BackUp_Key         = 0;
int     Val_Hp             = 100;
int     m_iHour = 0, m_iMinute = 0;
DWORD   m_dwSyncTime;
int     Delay          = 1;
int     Add_Num        = 10;
bool    Dark_Elf_Check = false;
int     iNextNotice    = -1;

BYTE       Rank = 0;
int        Exp  = 0;
BYTE       Ranking[5];
CLASS_TYPE HeroClass[5];
int        HeroScore[5] = {-1, -1, -1, -1, -1};
wchar_t    HeroName[5][MAX_USERNAME_SIZE + 1];

int  BackUpMin       = 0;
bool TimeStart       = false;
int  Delay_Add_inter = 390;
bool View_End_Result = false;
int  nPastTick       = 0;
int  BackUpTick      = 0;

BYTE m_OccupationState = 0;
BYTE m_CrywolfState    = 0;
int  m_StatueHP        = 0;

namespace
{
bool SupportedOccupation(BYTE state)
{
    return state == CRYWOLF_OCCUPATION_STATE_PEACE || state == CRYWOLF_OCCUPATION_STATE_OCCUPIED ||
           state == CRYWOLF_OCCUPATION_STATE_WAR;
}

void ReloadOccupationTerrain(BYTE occupationState)
{
    wchar_t FileName[64];
    wchar_t WorldName[32];

    mu_swprintf(WorldName, L"World%d", gMapManager.WorldActive + 1);

    switch (occupationState)
    {
        case CRYWOLF_OCCUPATION_STATE_PEACE:
            mu_swprintf(FileName, L"%ls\\TerrainLight.jpg", WorldName);
            break;
        case CRYWOLF_OCCUPATION_STATE_OCCUPIED:
            mu_swprintf(FileName, L"%ls\\TerrainLight1.jpg", WorldName);
            break;
        case CRYWOLF_OCCUPATION_STATE_WAR:
            mu_swprintf(FileName, L"%ls\\TerrainLight2.jpg", WorldName);
            break;
        default:
            return;
    }
    OpenTerrainLight(FileName);

    switch (occupationState)
    {
        case CRYWOLF_OCCUPATION_STATE_PEACE:
            mu_swprintf(FileName, L"Data\\%ls\\EncTerrain%d.att", WorldName, gMapManager.WorldActive + 1);
            break;
        case CRYWOLF_OCCUPATION_STATE_OCCUPIED:
            mu_swprintf(FileName, L"Data\\%ls\\EncTerrain%d.att", WorldName, (gMapManager.WorldActive + 1) * 10 + 1);
            break;
        case CRYWOLF_OCCUPATION_STATE_WAR:
            mu_swprintf(FileName, L"Data\\%ls\\EncTerrain%d.att", WorldName, (gMapManager.WorldActive + 1) * 10 + 2);
            break;
        default:
            return;
    }
    OpenTerrainAttribute(FileName);
}

struct CrywolfVisualState
{
    double weatherEpochMs = -1.0;
};

CrywolfVisualState visualState;

void AdvanceCrywolfWeather(double nowMs)
{
    constexpr double weatherIntervalMs = 70000.0 * 40.0;
    if (visualState.weatherEpochMs < 0.0 || nowMs < visualState.weatherEpochMs)
    {
        visualState.weatherEpochMs = nowMs;
        return;
    }

    if (nowMs - visualState.weatherEpochMs >= weatherIntervalMs)
    {
        weather = rand() % 3;
        visualState.weatherEpochMs = nowMs;
    }
}
}

void M34CryWolf1st::ResetRuntimeState()
{
    CryWolfMVPInit();
    visualState = {};
    std::fill_n(m_AltarState, 5, static_cast<BYTE>(2));
    Suc_Or_Fail = -1;
    View_Suc_Or_Fail = -1;
    Rank = 0;
    Exp = 0;
    std::fill_n(Ranking, 5, static_cast<BYTE>(0));
    std::fill_n(HeroScore, 5, -1);
    memset(HeroClass, 0, sizeof(HeroClass));
    memset(HeroName, 0, sizeof(HeroName));
    BackUpMin = 0;
    TimeStart = false;
    Delay_Add_inter = 390;
    View_End_Result = false;
    nPastTick = 0;
    BackUpTick = 0;
    weather = 0;
}

void M34CryWolf1st::CryWolfMVPInit()
{
    Deco_Insert = 0.f;
    memset(Box_String, 0, sizeof(Box_String));
    Button_Down = 0;
    BackUp_Key  = 0;
    m_iHour = 0, m_iMinute = 0;
    m_dwSyncTime   = -1;
    Add_Num        = 10;
    TargetNpc      = -1;
    Delay          = 1;
    Dark_Elf_Check = false;

    iNextNotice  = -1;
    View_Bal     = false;
    Message_Box  = 0;
    Dark_elf_Num = 0;
    Val_Hp       = 100;

    m_OccupationState = 0;
    m_CrywolfState    = 0;
    m_StatueHP        = 0;
    SelectedNpc       = -1;
}

int M34CryWolf1st::IsCryWolf1stMVPStart()
{
    return m_OccupationState;
}

bool M34CryWolf1st::IsCryWolf1stMVPStatePeace()
{
    if (gMapManager.WorldActive == WD_34CRYWOLF_1ST && m_OccupationState == CRYWOLF_OCCUPATION_STATE_PEACE)
        return true;

    return false;
}

void M34CryWolf1st::CheckCryWolf1stMVP(BYTE btOccupationState, BYTE btCrywolfState)
{
    if (!SupportedOccupation(btOccupationState))
        return;

    if (m_OccupationState == btOccupationState && m_CrywolfState == btCrywolfState)
        return;

    m_CrywolfState = btCrywolfState;

    if (m_CrywolfState >= CRYWOLF_STATE_READY && m_CrywolfState < CRYWOLF_STATE_ENDCYCLE)
    {
        g_pNewUISystem->Show(SEASON3B::INTERFACE_CRYWOLF);
    }

    if (m_CrywolfState == CRYWOLF_STATE_START)
    {
        Dark_Elf_Check = true;

        g_pCryWolfInterface->InitTime();
    }

    if (m_CrywolfState != CRYWOLF_STATE_START)
        View_Bal = false;

    if (m_CrywolfState == CRYWOLF_STATE_END)
    {
        for (int i = 0; i < 5; i++)
            HeroScore[i] = -1;

        if (btOccupationState != CRYWOLF_OCCUPATION_STATE_WAR)
        {
            Suc_Or_Fail = 1;
            //			View_Suc_Or_Fail = 1;
            if (btOccupationState == CRYWOLF_OCCUPATION_STATE_PEACE)
            {
                Add_Num          = 11;
                View_Suc_Or_Fail = 1;
            }
            else
                View_Suc_Or_Fail = -1;
        }
    }

    if (m_OccupationState == btOccupationState)
        return;

    m_OccupationState = btOccupationState;

    ReloadOccupationTerrain(btOccupationState);
}

void M34CryWolf1st::CheckCryWolf1stMVPAltarfInfo(int StatueHP, BYTE AltarState1, BYTE AltarState2, BYTE AltarState3,
                                                 BYTE AltarState4, BYTE AltarState5)
{
    m_StatueHP      = StatueHP;
    m_AltarState[0] = AltarState1;
    m_AltarState[1] = AltarState2;
    m_AltarState[2] = AltarState3;
    m_AltarState[3] = AltarState4;
    m_AltarState[4] = AltarState5;
}

void M34CryWolf1st::DoTankerFireFixStartPosition(int SourceX, int SourceY, int PositionX, int PositionY)
{
    vec3_t Position, TargetPosition;

    Vector(PositionX * TERRAIN_SCALE, PositionY * TERRAIN_SCALE, 100.f, TargetPosition);

    int Type = 0;
    if (SourceX == 122 || SourceX == 116)
        Type = 2;
    else if (SourceX == 62)
        Type = 0;
    else if (SourceX == 183)
        Type = 1;

    switch (Type)
    {
        case 0:
            Vector(TargetPosition[0] - 800.0f, TargetPosition[1], 800.0f, Position);
            CreateEffect(MODEL_ARROW_TANKER_HIT, Position, TargetPosition, Hero->Object.Light, 0, &Hero->Object);
            break;
        case 1:
            Vector(TargetPosition[0] + 800.0f, TargetPosition[1], 800.0f, Position);
            CreateEffect(MODEL_ARROW_TANKER_HIT, Position, TargetPosition, Hero->Object.Light, 1, &Hero->Object);
            break;
        case 2:
            Vector(TargetPosition[0], TargetPosition[1] + 800.0f, 800.0f, Position);
            CreateEffect(MODEL_ARROW_TANKER_HIT, Position, TargetPosition, Hero->Object.Light, 2, &Hero->Object);
            break;
    }
}

void M34CryWolf1st::RenderNoticesCryWolf()
{
    if (m_CrywolfState != CRYWOLF_STATE_READY)
    {
        return;
    }

    int iTemp = 0;

    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetBgColor(0, 0, 0, 170);

    if (GetTimeCheck(10000))
    {
        iNextNotice++;
        if (iNextNotice >= 4)
            iNextNotice = 0;
    }
    iTemp = 4 * iNextNotice;

    wchar_t szText[256];
    int     nText = 0;

    for (int i = 0; i < 4; i++)
    {
        if (i == 0)
        {
            g_pRenderText->SetTextColor(100, 200, 255, 255);
        }
        else
        {
            g_pRenderText->SetTextColor(100, 150, 255, 255);
        }
        nText = 1957 + i + iTemp;
        if (1966 == nText || 1967 == nText)
        {
            const wchar_t* text = I18N::Game::Lookup(nText);
            wcsncpy_s(szText, _countof(szText), text ? text : L"", _TRUNCATE);
            g_pRenderText->RenderText(190, 63 + i * 13, szText);
        }
        else
            g_pRenderText->RenderText(190, 63 + i * 13, I18N::Game::Lookup(nText));
    }
}

void M34CryWolf1st::ChangeBackGroundMusic(int World)
{
    if (World == WD_34CRYWOLF_1ST)
    {
        if (m_CrywolfState == CRYWOLF_STATE_NOTIFY_2)
        {
            StopMp3(MUSIC_BC_CRYWOLF_1ST);
            PlayMp3(MUSIC_CRYWOLF_BEFORE);

            if (IsEndMp3())
                StopMp3(MUSIC_CRYWOLF_BEFORE);
        }
        else if (m_CrywolfState == CRYWOLF_STATE_READY)
        {
            StopMp3(MUSIC_CRYWOLF_BEFORE);
            PlayMp3(MUSIC_CRYWOLF_READY);

            if (IsEndMp3())
                StopMp3(MUSIC_CRYWOLF_READY);
        }
        else if (m_CrywolfState == CRYWOLF_STATE_START)
        {
            StopMp3(MUSIC_CRYWOLF_READY);
            PlayMp3(MUSIC_CRYWOLF_BACK);

            if (IsEndMp3())
                StopMp3(MUSIC_CRYWOLF_BACK);
        }
        else if (m_CrywolfState == CRYWOLF_STATE_END)
        {
            StopMp3(MUSIC_CRYWOLF_READY);
            StopMp3(MUSIC_CRYWOLF_BACK);

            if (Add_Num == 10)
                PlayBuffer(SOUND_CRY1ST_FAILED);
            else
                PlayBuffer(SOUND_CRY1ST_SUCCESS);
        }
        else
        {
            PlayMp3(MUSIC_BC_CRYWOLF_1ST);

            if (IsEndMp3())
                StopMp3(MUSIC_BC_CRYWOLF_1ST);
        }
    }
    else
    {
        StopMp3(MUSIC_BC_CRYWOLF_1ST);
    }
}

bool M34CryWolf1st::IsCyrWolf1st()
{
    return (gMapManager.WorldActive == WD_34CRYWOLF_1ST) ? true : false;
}

// Crywolf props
bool M34CryWolf1st::CreateCryWolf1stObject(OBJECT* o)
{
    if (!IsCyrWolf1st())
        return false;

    return true;
}

bool M34CryWolf1st::MoveCryWolf1stObject(OBJECT* o)
{
    if (!IsCyrWolf1st())
        return false;

    AdvanceCrywolfWeather(WorldTime);

    float  Luminosity;
    vec3_t Light;

    switch (o->Type)
    {
        case 36: {
        }
        break;
        case 70: {
        }
        break;
        case 41: {
            Vector(0.2f, 0.7f, 0.5f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
        }
        break;
        case 71:
        case 57: {
            Luminosity = (float)(rand() % 4 + 3) * 0.1f;
            Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
        }
        break;
        case 81:
            o->Alpha = 0.2f;
            break;
        case 82:
        case 83:
        case 84:
            o->HiddenMesh = -2;
            break;
    }
    return true;
}
bool M34CryWolf1st::CreateMist(PARTICLE* pParticleObj)
{
    if (!IsCyrWolf1st())
        return false;

    if (rand_fps_check(30))
    {
        vec3_t Light;
        Vector(0.07f, 0.07f, 0.07f, Light);
        int ff = 200.0f;

        vec3_t TargetPosition = {0.f, 0.f, 400.f}, TargetAngle = {0.f, 0.f, 0.f};
        switch (rand() % 8)
        {
            case 0:
                TargetPosition[0] = Hero->Object.Position[0] + (300 - ff + rand() % 250);
                TargetPosition[1] = Hero->Object.Position[1] + (300 - ff + rand() % 250);
                break;
            case 1:
                TargetPosition[0] = Hero->Object.Position[0] + (250 - ff + rand() % 250);
                TargetPosition[1] = Hero->Object.Position[1] - (250 - ff + rand() % 250);
                break;
            case 2:
                TargetPosition[0] = Hero->Object.Position[0] - (200 - ff + rand() % 250);
                TargetPosition[1] = Hero->Object.Position[1] + (200 - ff + rand() % 250);
                break;
            case 3:
                TargetPosition[0] = Hero->Object.Position[0] - (300 - ff + rand() % 250);
                TargetPosition[1] = Hero->Object.Position[1] - (300 - ff + rand() % 250);
                break;
            case 4:
                TargetPosition[0] = Hero->Object.Position[0] + (400 - ff + rand() % 250);
                TargetPosition[1] = Hero->Object.Position[1];
                break;
            case 5:
                TargetPosition[0] = Hero->Object.Position[0] - (400 - ff + rand() % 250);
                TargetPosition[1] = Hero->Object.Position[1];
                break;
            case 6:
                TargetPosition[0] = Hero->Object.Position[0];
                TargetPosition[1] = Hero->Object.Position[1] + (400 - ff + rand() % 250);
                break;
            case 7:
                TargetPosition[0] = Hero->Object.Position[0];
                TargetPosition[1] = Hero->Object.Position[1] - (400 - ff + rand() % 250);
                break;
        }

        if (Hero->Movement)
        {
            float Matrix[3][4];
            AngleMatrix(Hero->Object.Angle, Matrix);
            vec3_t Velocity, Direction;
            Vector(0.f, -45.f * CharacterMoveSpeed(Hero), 0.f, Velocity);
            VectorRotate(Velocity, Matrix, Direction);
            VectorAddScaled(TargetPosition, Direction, TargetPosition, FPS_ANIMATION_FACTOR);
        }
        // Outer spawn gate already normalizes emit rate; the idle coin flip must
        // stay a constant 1/2 instead of re-applying the frame factor.
        if (Hero->Movement || (rand() % 2 == 0))
        {
            CreateParticle(BITMAP_CLOUD, TargetPosition, TargetAngle, Light, 8, 0.4f);
        }
        pParticleObj->Live = false;

        return true;
    }

    return false;
}

void M34CryWolf1st::RenderBaseSmoke(void)
{
    EnableAlphaTest();

    glColor3f(0.4f, 0.4f, 0.45f);
    float WindX2 = (float)((int)WorldTime % 100000) * 0.0005f;
    RenderBitmapUV(BITMAP_CHROME + 3, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f, WindX2, 0.f,
                   3.f, 2.f);
    EnableAlphaBlend();
    float WindX = (float)((int)WorldTime % 100000) * 0.0002f;
    RenderBitmapUV(BITMAP_CHROME + 2, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f, WindX, 0.f,
                   0.3f, 0.3f);
}
