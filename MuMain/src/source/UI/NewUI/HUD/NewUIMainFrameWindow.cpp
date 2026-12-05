// Main-frame HUD draws player resources, experience, and window shortcuts.
// CNewUISkillList owns the current skill, mouse capture, and the skill tooltip.
// Hit tests and rendering always share the same reference-canvas geometry.
// Cooldown graphics are advisory; the game server still validates casts.
// The render loop reads tooltip state; only fixed input ticks write it.

//////////////////////////////////////////////////////////////////////
// NewUIMainFrameWindow.cpp: implementation of the CNewUIMainFrameWindow class.
//////////////////////////////////////////////////////////////////////

#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"

#include <optional>
#include <cmath>
#include <algorithm>
#include "I18N/All.h"

#include "UI/NewUI/HUD/NewUIMainFrameWindow.h"  // self
#include "UI/NewUI/Widgets/NewUIRenderNumber.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/Widgets/UIBaseDef.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"

#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "UI/NewUI/HUD/Skills/SkillTooltip.h"
#include "Core/Time/CTimCheck.h"
#include "GameLogic/Social/MonkSystem.h"

#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
#include "GameShop/InGameShopSystem.h"
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME

namespace
{
inline float GetHudScaleY()
{
    // Scale down the bottom HUD bar at high resolutions (> 768p, e.g. 1080p fullscreen)
    // so it is compact and well-proportioned instead of oversized.
    return (WindowHeight > 768) ? 0.78f : 1.0f;
}

inline float GetHudScaleX()
{
    const float scaleY = GetHudScaleY();
    // Preserve the 4:3 reference aspect ratio on widescreen (16:9 / 16:10 / 21:9)
    // so the HUD bar is centered at the bottom instead of stretched across 1920px.
    const float aspectCorrection =
        (g_fScreenRate_x > g_fScreenRate_y && g_fScreenRate_x > 0.0f) ? (g_fScreenRate_y / g_fScreenRate_x) : 1.0f;
    return scaleY * aspectCorrection;
}

inline float HudX(float x)
{
    return 320.0f + (x - 320.0f) * GetHudScaleX();
}

inline float HudY(float y)
{
    return static_cast<float>(REFERENCE_HEIGHT) - (static_cast<float>(REFERENCE_HEIGHT) - y) * GetHudScaleY();
}

inline float HudW(float w)
{
    return w * GetHudScaleX();
}

inline float HudH(float h)
{
    return h * GetHudScaleY();
}

inline bool CheckHudMouseIn(float x, float y, float w, float h)
{
    return SEASON3B::CheckMouseIn(static_cast<int>(std::lround(HudX(x))), static_cast<int>(std::lround(HudY(y))),
                                  static_cast<int>(std::lround(HudW(w))), static_cast<int>(std::lround(HudH(h))));
}

inline void RenderHudImage(GLuint uiImageType, float x, float y, float width, float height)
{
    SEASON3B::RenderImageStretch(uiImageType, HudX(x), HudY(y), HudW(width), HudH(height), 0.0f, 0.0f, width, height);
}

inline void RenderHudImageSub(GLuint uiImageType, float x, float y, float width, float height, float su, float sv)
{
    SEASON3B::RenderImageStretch(uiImageType, HudX(x), HudY(y), HudW(width), HudH(height), su, sv, width, height);
}

inline void RenderHudNumber(float baseX, float baseY, int iNum)
{
    (void)SEASON3B::CNewUIRenderNumber::GetInstance();
    EnableAlphaTest();

    const float width  = HudW(8.4f);
    const float height = HudH(11.2f);
    const float y      = HudY(baseY);

    wchar_t strText[32]{};
    _itow(iNum, strText, 10);
    const int iLength = static_cast<int>(wcslen(strText));

    float x = HudX(baseX) - width * static_cast<float>(iLength) * 0.5f;
    for (int i = 0; i < iLength; ++i)
    {
        const float fU = static_cast<float>(strText[i] - L'0') * 12.0f / 128.0f;
        RenderBitmap(SEASON3B::CNewUIRenderNumber::IMAGE_NUMBER1, x, y, width, height, fU, 0.0f, 12.0f / 128.0f,
                     14.0f / 16.0f);
        x += width * 0.8f;
    }
}
}

bool SEASON3B::CNewUIMainFrameWindow::IsMouseInHudBar(int mouseX, int mouseY)
{
    const int left  = static_cast<int>(std::floor(HudX(0.0f)));
    const int right = static_cast<int>(std::ceil(HudX(640.0f)));
    const int top   = static_cast<int>(std::floor(HudY(static_cast<float>(REFERENCE_HEIGHT) - 51.0f)));
    return mouseX >= left && mouseX <= right && mouseY >= top;
}

float SEASON3B::CNewUIMainFrameWindow::MapScreenToHudX(float screenX)
{
    const float scaleX = GetHudScaleX();
    return (scaleX > 0.0f) ? (320.0f + (screenX - 320.0f) / scaleX) : screenX;
}

float SEASON3B::CNewUIMainFrameWindow::MapScreenToHudY(float screenY)
{
    const float scaleY = GetHudScaleY();
    const float refH   = static_cast<float>(REFERENCE_HEIGHT);
    return (scaleY > 0.0f) ? (refH - (refH - screenY) / scaleY) : screenY;
}

float SEASON3B::CNewUIMainFrameWindow::GetHudLeft()
{
    return HudX(0.0f);
}

float SEASON3B::CNewUIMainFrameWindow::GetHudRight()
{
    return HudX(640.0f);
}

float SEASON3B::CNewUIMainFrameWindow::GetHudTop()
{
    return HudY(static_cast<float>(REFERENCE_HEIGHT) - 51.0f);
}

SEASON3B::CNewUIMainFrameWindow::CNewUIMainFrameWindow()
{
    m_bExpEffect      = false;
    m_dwExpEffectTime = 0;
    m_dwPreExp        = 0;
    m_dwGetExp        = 0;
    m_bButtonBlink    = false;
}

SEASON3B::CNewUIMainFrameWindow::~CNewUIMainFrameWindow()
{
    Release();
}

void SEASON3B::CNewUIMainFrameWindow::LoadImages()
{
    LoadBitmap(L"Interface\\newui_menu01.jpg", IMAGE_MENU_1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu02.jpg", IMAGE_MENU_2, GL_LINEAR);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu03.jpg", IMAGE_MENU_3, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu02-03.jpg", IMAGE_MENU_2_1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_blue.jpg", IMAGE_GAUGE_BLUE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_green.jpg", IMAGE_GAUGE_GREEN, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_red.jpg", IMAGE_GAUGE_RED, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_ag.jpg", IMAGE_GAUGE_AG, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_sd.jpg", IMAGE_GAUGE_SD, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_exbar.jpg", IMAGE_GAUGE_EXBAR, GL_LINEAR);
    LoadBitmap(L"Interface\\Exbar_Master.jpg", IMAGE_MASTER_GAUGE_BAR, GL_LINEAR);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt05.jpg", IMAGE_MENU_BTN_CSHOP, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt01.jpg", IMAGE_MENU_BTN_CHAINFO, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt02.jpg", IMAGE_MENU_BTN_MYINVEN, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt03.jpg", IMAGE_MENU_BTN_FRIEND, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt04.jpg", IMAGE_MENU_BTN_WINDOW, GL_LINEAR, GL_CLAMP_TO_EDGE);
}

void SEASON3B::CNewUIMainFrameWindow::UnloadImages()
{
    DeleteBitmap(IMAGE_MENU_1);
    DeleteBitmap(IMAGE_MENU_2);
    DeleteBitmap(IMAGE_MENU_3);
    DeleteBitmap(IMAGE_MENU_2_1);
    DeleteBitmap(IMAGE_GAUGE_BLUE);
    DeleteBitmap(IMAGE_GAUGE_GREEN);
    DeleteBitmap(IMAGE_GAUGE_RED);
    DeleteBitmap(IMAGE_GAUGE_AG);
    DeleteBitmap(IMAGE_GAUGE_SD);
    DeleteBitmap(IMAGE_GAUGE_EXBAR);
    DeleteBitmap(IMAGE_MENU_BTN_CHAINFO);
    DeleteBitmap(IMAGE_MENU_BTN_MYINVEN);
    DeleteBitmap(IMAGE_MENU_BTN_FRIEND);
    DeleteBitmap(IMAGE_MENU_BTN_WINDOW);
}

bool SEASON3B::CNewUIMainFrameWindow::Create(CNewUIManager* pNewUIMng, CNewUI3DRenderMng* pNewUI3DRenderMng)
{
    if (NULL == pNewUIMng || NULL == pNewUI3DRenderMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_MAINFRAME, this);

    m_pNewUI3DRenderMng = pNewUI3DRenderMng;
    m_pNewUI3DRenderMng->Add3DRenderObj(this, ITEMHOTKEYNUMBER_CAMERA_Z_ORDER);

    LoadImages();

    SetButtonInfo();

    Show(true);

    return true;
}

void SEASON3B::CNewUIMainFrameWindow::UpdateButtonPositions()
{
    const float baseY = static_cast<float>(REFERENCE_HEIGHT - 51);
    const float btnW  = 30.0f;
    const float btnH  = 41.0f;
    const int   scaledY = static_cast<int>(std::lround(HudY(baseY)));
    const int   scaledW = std::max(1, static_cast<int>(std::lround(HudW(btnW))));
    const int   scaledH = std::max(1, static_cast<int>(std::lround(HudH(btnH))));

    float x_Next = 489.0f;
    m_BtnCShop.SetSourceSize(30, 41);
    m_BtnCShop.ChangeButtonInfo(static_cast<int>(std::lround(HudX(x_Next))), scaledY, scaledW, scaledH);
    x_Next += btnW;

    m_BtnChaInfo.SetSourceSize(30, 41);
    m_BtnChaInfo.ChangeButtonInfo(static_cast<int>(std::lround(HudX(x_Next))), scaledY, scaledW, scaledH);
    x_Next += btnW;

    m_BtnMyInven.SetSourceSize(30, 41);
    m_BtnMyInven.ChangeButtonInfo(static_cast<int>(std::lround(HudX(x_Next))), scaledY, scaledW, scaledH);
    x_Next += btnW;

    m_BtnFriend.SetSourceSize(30, 41);
    m_BtnFriend.ChangeButtonInfo(static_cast<int>(std::lround(HudX(x_Next))), scaledY, scaledW, scaledH);
    x_Next += btnW;

    m_BtnWindow.SetSourceSize(30, 41);
    m_BtnWindow.ChangeButtonInfo(static_cast<int>(std::lround(HudX(x_Next))), scaledY, scaledW, scaledH);
}

void SEASON3B::CNewUIMainFrameWindow::SetButtonInfo()
{
    m_BtnCShop.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnCShop.ChangeButtonImgState(true, IMAGE_MENU_BTN_CSHOP, true);
    m_BtnCShop.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnCShop.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnCShop.ChangeToolTipText(&I18N::Game::MUItemShopX, true);

    m_BtnChaInfo.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnChaInfo.ChangeButtonImgState(true, IMAGE_MENU_BTN_CHAINFO, true);
    m_BtnChaInfo.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnChaInfo.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnChaInfo.ChangeToolTipText(&I18N::Game::CharacterC, true);

    m_BtnMyInven.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnMyInven.ChangeButtonImgState(true, IMAGE_MENU_BTN_MYINVEN, true);
    m_BtnMyInven.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnMyInven.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnMyInven.ChangeToolTipText(&I18N::Game::InventoryIV, true);

    m_BtnFriend.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnFriend.ChangeButtonImgState(true, IMAGE_MENU_BTN_FRIEND, true);
    m_BtnFriend.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnFriend.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnFriend.ChangeToolTipText(&I18N::Game::FriendF, true);

    m_BtnWindow.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnWindow.ChangeButtonImgState(true, IMAGE_MENU_BTN_WINDOW, true);
    m_BtnWindow.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnWindow.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnWindow.ChangeToolTipText(&I18N::Game::MenuU, true);

    UpdateButtonPositions();
}

void SEASON3B::CNewUIMainFrameWindow::Release()
{
    if (m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->Remove3DRenderObj(this);
        m_pNewUI3DRenderMng = NULL;
    }

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

bool SEASON3B::CNewUIMainFrameWindow::Render()
{
    UpdateButtonPositions();

    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    RenderFrame();

    if (m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->RenderUI2DEffect(ITEMHOTKEYNUMBER_CAMERA_Z_ORDER, UI2DEffectCallback, this, 0, 0);
    }

    if (g_pSkillList)
    {
        g_pSkillList->RenderCurrentSkillAndHotSkillList();
    }

    EnableAlphaTest();
    RenderLifeMana();
    RenderGuageSD();
    RenderGuageAG();
    RenderButtons();
    RenderExperience();
    DisableAlphaBlend();

    return true;
}

void SEASON3B::CNewUIMainFrameWindow::Render3D()
{
    m_ItemHotKey.RenderItems();
}

void SEASON3B::CNewUIMainFrameWindow::UI2DEffectCallback(LPVOID pClass, DWORD dwParamA, DWORD dwParamB)
{
    g_pMainFrame->RenderHotKeyItemCount();
}

bool SEASON3B::CNewUIMainFrameWindow::IsVisible() const
{
    return CNewUIObj::IsVisible();
}

void SEASON3B::CNewUIMainFrameWindow::RenderFrame()
{
    float width, height;
    float x, y;

    width  = 256.f;
    height = 51.f;
    x      = 0.f;
    y      = (float)REFERENCE_HEIGHT - height;
    RenderHudImage(IMAGE_MENU_1, x, y, width, height);
    width = 128.f;
    x     = 256.f;
    RenderHudImage(IMAGE_MENU_2, x, y, width, height);
    width = 256.f;
    x     = 256.f + 128.f;
    RenderHudImage(IMAGE_MENU_3, x, y, width, height);

    if (g_pSkillList->IsSkillListUp() == true)
    {
        width  = 160.f;
        height = 40.f;
        x      = 222.f;
        RenderHudImage(IMAGE_MENU_2_1, x, y, width, height);
    }
}

namespace
{
constexpr float kOrbWidth = 45.f;
constexpr float kOrbHeight = 39.f;
constexpr float kOrbAtlasSize = 64.f;
constexpr float kOrbYOffset = 48.f;
constexpr float kOrbNumberYOffset = 18.f;
constexpr float kHeartbeatFraction = 0.2f;

void DrawResourceOrb(int bitmap, float orbX, float textOffset, DWORD value, DWORD limit, const wchar_t* format)
{
    const float orbY = static_cast<float>(REFERENCE_HEIGHT) - kOrbYOffset;
    float emptyFraction = 0.f;
    if (limit > 0)
        emptyFraction = (limit - value) / static_cast<float>(limit);

    const float drawnTop = orbY + emptyFraction * kOrbHeight;
    const float drawnHeight = kOrbHeight - emptyFraction * kOrbHeight;
    const float uvTop = emptyFraction * kOrbHeight / kOrbAtlasSize;
    const float uvHeight = (1.0f - emptyFraction) * kOrbHeight / kOrbAtlasSize;
    RenderBitmap(bitmap, HudX(orbX), HudY(drawnTop), HudW(kOrbWidth), HudH(drawnHeight), 0.f, uvTop,
                 kOrbWidth / kOrbAtlasSize, uvHeight);
    RenderHudNumber(orbX + textOffset, static_cast<float>(REFERENCE_HEIGHT) - kOrbNumberYOffset, value);

    if (!CheckHudMouseIn(orbX, orbY, kOrbWidth, kOrbHeight))
        return;

    wchar_t tooltip[256];
    mu_swprintf(tooltip, format, value, limit);
    RenderTipText(static_cast<int>(HudX(orbX)), static_cast<int>(HudY(418)), tooltip);
}
}

void SEASON3B::CNewUIMainFrameWindow::RenderLifeMana()
{
    const bool masterLevel = gCharacterManager.IsMasterLevel(Hero->Class);
    const DWORD maxLife = masterLevel ? Master_Level_Data.wMaxLife : CharacterAttribute->LifeMax;
    const DWORD life = std::min<int>(std::max<int>(0, CharacterAttribute->Life), maxLife);
    const DWORD maxMana = masterLevel ? Master_Level_Data.wMaxMana : CharacterAttribute->ManaMax;
    const DWORD mana = std::min<int>(std::max<int>(0, CharacterAttribute->Mana), maxMana);

    if (maxLife > 0 && life > 0 && life / static_cast<float>(maxLife) < kHeartbeatFraction)
        PlayBuffer(SOUND_HEART);

    const bool poisoned = g_isCharacterBuff(&Hero->Object, eDeBuff_Poison);
    const int lifeBitmap = poisoned ? IMAGE_GAUGE_GREEN : IMAGE_GAUGE_RED;
    DrawResourceOrb(lifeBitmap, 158.f, 25.f, life, maxLife, I18N::Game::LifeDD);
    DrawResourceOrb(IMAGE_GAUGE_BLUE, 437.f, 30.f, mana, maxMana, I18N::Game::ManaDD359);
}

void SEASON3B::CNewUIMainFrameWindow::RenderGuageAG()
{
    float x, y, width, height;
    float fY, fH, fV;

    DWORD dwMaxSkillMana, dwSkillMana;

    if (gCharacterManager.IsMasterLevel(Hero->Class) == true)
    {
        dwMaxSkillMana = std::max<int>(1, Master_Level_Data.wMaxBP);
        dwSkillMana    = std::min<int>(dwMaxSkillMana, CharacterAttribute->SkillMana);
    }
    else
    {
        dwMaxSkillMana = std::max<int>(1, CharacterAttribute->SkillManaMax);
        dwSkillMana    = std::min<int>(dwMaxSkillMana, CharacterAttribute->SkillMana);
    }

    float fSkillMana = 0.0f;

    if (dwMaxSkillMana > 0)
    {
        fSkillMana = (dwMaxSkillMana - dwSkillMana) / (float)dwMaxSkillMana;
    }

    width = 16.f, height = 39.f;
    x  = 256 + 128 + 36;
    y  = (float)REFERENCE_HEIGHT - 49.f;
    fY = y + (fSkillMana * height);
    fH = height - (fSkillMana * height);
    fV = fSkillMana;

    RenderBitmap(IMAGE_GAUGE_AG, HudX(x), HudY(fY), HudW(width), HudH(fH), 0.f, fV * height / 64.f, width / 16.f,
                 (1.0f - fV) * height / 64.f);
    RenderHudNumber(x + 10.f, static_cast<float>(REFERENCE_HEIGHT) - 18.f, (int)dwSkillMana);

    if (CheckHudMouseIn(x, y, width, height) == true)
    {
        wchar_t strTipText[256];

        mu_swprintf(strTipText, I18N::Game::AGDD, dwSkillMana, dwMaxSkillMana);
        RenderTipText((int)HudX(x - 20), (int)HudY(418), strTipText);
    }
}

void SEASON3B::CNewUIMainFrameWindow::RenderGuageSD()
{
    float x, y, width, height;
    float fY, fH, fV;
    DWORD wMaxShield, wShield;

    //Master_Level_Data.wMaxShield
    if (gCharacterManager.IsMasterLevel(Hero->Class) == true)
    {
        wMaxShield = std::max<int>(1, Master_Level_Data.wMaxShield);
        wShield    = std::min<int>(wMaxShield, CharacterAttribute->Shield);
    }
    else
    {
        wMaxShield = std::max<int>(1, CharacterAttribute->ShieldMax);
        wShield    = std::min<int>(wMaxShield, CharacterAttribute->Shield);
    }

    float fShield = 0.0f;

    if (wMaxShield > 0)
    {
        fShield = (wMaxShield - wShield) / (float)wMaxShield;
    }

    width = 16.f, height = 39.f;
    x  = 204;
    y  = (float)REFERENCE_HEIGHT - 49.f;
    fY = y + (fShield * height);
    fH = height - (fShield * height);
    fV = fShield;

    RenderBitmap(IMAGE_GAUGE_SD, HudX(x), HudY(fY), HudW(width), HudH(fH), 0.f, fV * height / 64.f, width / 16.f,
                 (1.0f - fV) * height / 64.f);
    RenderHudNumber(x + 15.f, static_cast<float>(REFERENCE_HEIGHT) - 18.f, (int)wShield);

    height = 39.f;
    y      = (float)REFERENCE_HEIGHT - 10.f - 39.f;
    if (CheckHudMouseIn(x, y, width, height) == true)
    {
        wchar_t strTipText[256];

        mu_swprintf(strTipText, I18N::Game::SDDD, wShield, wMaxShield);
        RenderTipText((int)HudX(x - 20), (int)HudY(418), strTipText);
    }
}

namespace
{
constexpr float kExperienceGaugeStartX = 2.f;
constexpr float kExperienceGaugeY = 473.f;
constexpr float kExperienceGaugeWidth = 629.f;
constexpr float kExperienceGaugeHeight = 4.f;
constexpr int kClassicMasterStartLevel = 400;
constexpr int kClassicCurveKneeLevel = 255;
constexpr __int64 kMasterCurveOffset = 3892250000;

struct ExperienceGauge
{
    __int64 lowerBound;
    __int64 next;
    __int64 current;
    __int64 previous;
    int bitmap;
    float gainAlpha;
};

struct ExperienceSegment
{
    int digit;
    double portion;
};

__int64 ClassicExperienceAtLevel(__int64 level)
{
    return (9 + level) * level * level * 10;
}

__int64 ExperienceOverKnee(__int64 overKnee)
{
    return (9 + overKnee) * overKnee * overKnee * 1000;
}

__int64 StandardExperienceLowerBound(__int64 level)
{
    const auto previousLevel = level - 1;
    if (previousLevel <= 0)
        return 0;

    auto experience = ClassicExperienceAtLevel(previousLevel);
    if (previousLevel > kClassicCurveKneeLevel)
        experience += ExperienceOverKnee(previousLevel - kClassicCurveKneeLevel);
    return experience;
}

__int64 MasterExperienceLowerBound(__int64 masterLevel)
{
    const auto totalLevel = masterLevel + kClassicMasterStartLevel;
    const auto overKnee = totalLevel - kClassicCurveKneeLevel;
    const auto classicExperience = ClassicExperienceAtLevel(totalLevel) + ExperienceOverKnee(overKnee);
    return (classicExperience - kMasterCurveOffset) / 2;
}

ExperienceSegment CalculateExperienceSegment(__int64 value, __int64 lowerBound, __int64 next)
{
    const auto upperBound = std::max(lowerBound, next);
    const auto required = static_cast<double>(upperBound - lowerBound);
    if (required <= 0.0)
        return {0, 0.0};

    const auto lower = static_cast<double>(lowerBound);
    const auto gained = std::clamp(static_cast<double>(value), lower, static_cast<double>(upperBound));
    const auto ratio = std::clamp((gained - lower) / required, 0.0, 1.0);
    if (ratio >= 1.0)
        return {9, 1.0};

    const double tenths = ratio * 10.0;
    const int digit = std::clamp(static_cast<int>(tenths), 0, 9);
    const auto remainder = tenths - static_cast<double>(static_cast<long long>(tenths));
    return {digit, std::clamp(remainder, 0.0, 1.0)};
}

void DrawExperienceSegment(int bitmap, double x, double width)
{
    const float drawX = HudX(x);
    const float drawY = HudY(kExperienceGaugeY);
    const float drawWidth = HudW(width);
    const float drawHeight = HudH(kExperienceGaugeHeight);
    RenderBitmap(bitmap, drawX, drawY, drawWidth, drawHeight, 0.f, 0.f, 6.f / 8.f, 1.f);
}

void DrawExperienceGain(double x, double width, float alpha)
{
    glColor4f(1.f, 1.f, 1.f, alpha);
    RenderColor(HudX(x), HudY(kExperienceGaugeY), HudW(width), HudH(kExperienceGaugeHeight));
    EndRenderColor();
}

void DrawExperienceProgress(const ExperienceGauge& gauge, const ExperienceSegment& progress, bool animateGain)
{
    const auto fullWidth = progress.portion * kExperienceGaugeWidth;
    if (!animateGain)
    {
        DrawExperienceSegment(gauge.bitmap, kExperienceGaugeStartX, fullWidth);
        return;
    }

    ExperienceSegment previous{0, 0.0};
    if (gauge.previous >= gauge.lowerBound)
        previous = CalculateExperienceSegment(gauge.previous, gauge.lowerBound, gauge.next);

    if (gauge.previous < gauge.lowerBound || progress.digit > previous.digit)
    {
        DrawExperienceSegment(gauge.bitmap, kExperienceGaugeStartX, fullWidth);
        DrawExperienceGain(kExperienceGaugeStartX, fullWidth, gauge.gainAlpha);
        return;
    }

    const auto previousWidth = previous.portion * kExperienceGaugeWidth;
    const auto gainWidth = std::clamp(progress.portion - previous.portion, 0.0, 1.0) * kExperienceGaugeWidth;
    const double gainStart = kExperienceGaugeStartX + previousWidth;
    DrawExperienceSegment(gauge.bitmap, kExperienceGaugeStartX, previousWidth);
    DrawExperienceSegment(gauge.bitmap, gainStart, gainWidth);
    DrawExperienceGain(gainStart, gainWidth, gauge.gainAlpha);
}

void DrawExperienceTooltip(const ExperienceGauge& gauge)
{
    if (!CheckHudMouseIn(kExperienceGaugeStartX, kExperienceGaugeY, kExperienceGaugeWidth, kExperienceGaugeHeight))
        return;

    wchar_t tooltip[256];
    mu_swprintf(tooltip, I18N::Game::EXPI64dI64d, static_cast<unsigned long long>(gauge.current),
                static_cast<unsigned long long>(gauge.next));
    RenderTipText(static_cast<int>(HudX(280)), static_cast<int>(HudY(418)), tooltip);
}
}

void SEASON3B::CNewUIMainFrameWindow::RenderExperience()
{
    ExperienceGauge gauge;
    if (gCharacterManager.IsMasterExperienceActive(CharacterAttribute->Class, CharacterAttribute->Level))
    {
        gauge = {MasterExperienceLowerBound(Master_Level_Data.nMLevel),
                 static_cast<__int64>(Master_Level_Data.lNext_MasterLevel_Experince),
                 static_cast<__int64>(Master_Level_Data.lMasterLevel_Experince), m_loPreExp,
                 IMAGE_MASTER_GAUGE_BAR, 0.6f};
    }
    else
    {
        gauge = {StandardExperienceLowerBound(CharacterAttribute->Level),
                 static_cast<__int64>(CharacterAttribute->NextExperience),
                 static_cast<__int64>(CharacterAttribute->Experience), m_dwPreExp, IMAGE_GAUGE_EXBAR, 0.4f};
    }

    const auto progress = CalculateExperienceSegment(gauge.current, gauge.lowerBound, gauge.next);
    DrawExperienceProgress(gauge, progress, m_bExpEffect);
    RenderHudNumber(635.f, 469.f, progress.digit);
    DrawExperienceTooltip(gauge);
}

void SEASON3B::CNewUIMainFrameWindow::RenderHotKeyItemCount()
{
    m_ItemHotKey.RenderItemCount();
}

void SEASON3B::CNewUIMainFrameWindow::RenderButtons()
{
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    m_BtnCShop.Render();
#endif  //defined PBG_ADD_INGAMESHOP_UI_MAINFRAME

    RenderCharInfoButton();
    m_BtnMyInven.Render();

    RenderFriendButton();

    m_BtnWindow.Render();
}

void SEASON3B::CNewUIMainFrameWindow::RenderCharInfoButton()
{
    m_BtnChaInfo.Render();

    if (g_QuestMng.IsQuestIndexByEtcListEmpty())
        return;

    if (g_Time.GetTimeCheck(5, 500))
        m_bButtonBlink = !m_bButtonBlink;

    if (m_bButtonBlink)
    {
        if (!(g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER)))
            RenderHudImageSub(IMAGE_MENU_BTN_CHAINFO, 489 + 30, REFERENCE_HEIGHT - 51, 30, 41, 0.0f, 41.f);
    }
}

void SEASON3B::CNewUIMainFrameWindow::RenderFriendButton()
{
    m_BtnFriend.Render();

    int  iBlinkTemp   = g_pFriendMenu->GetBlinkTemp();
    BOOL bIsAlertTime = (iBlinkTemp % 24 < 12);

    if (g_pFriendMenu->IsNewChatAlert() && bIsAlertTime)
    {
        RenderFriendButtonState();
    }
    if (g_pFriendMenu->IsNewMailAlert())
    {
        if (bIsAlertTime)
        {
            RenderFriendButtonState();

            if (iBlinkTemp % 24 == 11)
            {
                g_pFriendMenu->IncreaseLetterBlink();
            }
        }
    }
    else if (g_pLetterList->CheckNoReadLetter())
    {
        RenderFriendButtonState();
    }

    g_pFriendMenu->IncreaseBlinkTemp();
}

void SEASON3B::CNewUIMainFrameWindow::RenderFriendButtonState()
{
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_FRIEND) == true)
    {
        RenderHudImageSub(IMAGE_MENU_BTN_FRIEND, 489 + (30 * 3), REFERENCE_HEIGHT - 51, 30, 41, 0.0f, 123.f);
    }
    else
    {
        RenderHudImageSub(IMAGE_MENU_BTN_FRIEND, 489 + (30 * 3), REFERENCE_HEIGHT - 51, 30, 41, 0.0f, 41.f);
    }
#else   //defined PBG_ADD_INGAMESHOP_UI_MAINFRAME
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_FRIEND) == true)
    {
        RenderHudImageSub(IMAGE_MENU_BTN_FRIEND, 488 + 76, REFERENCE_HEIGHT - 51, 38, 42, 0.0f, 126.f);
    }
    else
    {
        RenderHudImageSub(IMAGE_MENU_BTN_FRIEND, 488 + 76, REFERENCE_HEIGHT - 51, 38, 42, 0.0f, 42.f);
    }
#endif  //defined PBG_ADD_INGAMESHOP_UI_MAINFRAME
}

bool SEASON3B::CNewUIMainFrameWindow::UpdateMouseEvent()
{
    if (g_pNewUIHotKey->IsStateGameOver() == true)
    {
        return true;
    }

    UpdateButtonPositions();

    if (BtnProcess() == true)
    {
        return false;
    }

    return true;
}

bool SEASON3B::CNewUIMainFrameWindow::BtnProcess()
{
    if (g_pNewUIHotKey->CanUpdateKeyEventRelatedMyInventory())
        return UpdateInventoryButton();

    if (!g_pNewUIHotKey->CanUpdateKeyEvent())
        return false;

    if (UpdateInventoryButton())
        return true;
    if (m_BtnChaInfo.UpdateMouseEvent())
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_CHARACTER);
        PlayBuffer(SOUND_CLICK01);
        if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER))
            g_QuestMng.SendQuestIndexByEtcSelection();
        return true;
    }
    if (m_BtnFriend.UpdateMouseEvent())
    {
        OpenFriendWindowFromButton();
        return true;
    }
    if (m_BtnWindow.UpdateMouseEvent())
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_WINDOW_MENU);
        PlayBuffer(SOUND_CLICK01);
        return true;
    }
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    if (m_BtnCShop.UpdateMouseEvent())
        return UpdateCashShopButton();
#endif
    return false;
}

bool SEASON3B::CNewUIMainFrameWindow::UpdateInventoryButton()
{
    if (!m_BtnMyInven.UpdateMouseEvent())
        return false;

    g_pNewUISystem->Toggle(SEASON3B::INTERFACE_INVENTORY);
    PlayBuffer(SOUND_CLICK01);
    return true;
}

void SEASON3B::CNewUIMainFrameWindow::OpenFriendWindowFromButton()
{
    constexpr int minFriendLevel = 6;
    if (gMapManager.InChaosCastle())
    {
        PlayBuffer(SOUND_CLICK01);
        return;
    }

    if (CharacterAttribute->Level >= minFriendLevel)
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_FRIEND);
    }
    else
    {
        const auto message = I18N::Game::YouMustBeAtLeastLevel6ToUseTheMyFriendFunction;
        if (g_pSystemLogBox->CheckChatRedundancy(message) == FALSE)
            g_pSystemLogBox->AddText(message, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
    PlayBuffer(SOUND_CLICK01);
}

#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
bool SEASON3B::CNewUIMainFrameWindow::UpdateCashShopButton()
{
    if (g_pInGameShop->IsInGameShopOpen() == false)
        return false;

#ifdef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
    if (g_InGameShopSystem->IsScriptDownload() == true)
    {
        if (g_InGameShopSystem->ScriptDownload() == false)
            return false;
    }

    if (g_InGameShopSystem->IsBannerDownload() == true)
    {
        g_InGameShopSystem->BannerDownload();
    }
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INGAMESHOP) == false)
    {
        if (g_InGameShopSystem->GetIsRequestShopOpenning() == false)
        {
            SocketClient->ToGameServer()->SendCashShopOpenState(0);
            g_InGameShopSystem->SetIsRequestShopOpenning(true);

#ifdef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
            g_pMainFrame->SetBtnState(MAINFRAME_BTN_PARTCHARGE, true);
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD
        }
    }
    else
    {
        SocketClient->ToGameServer()->SendCashShopOpenState(1);
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_INGAMESHOP);
    }

    return true;
}
#endif

bool SEASON3B::CNewUIMainFrameWindow::UpdateKeyEvent()
{
    if (m_ItemHotKey.UpdateKeyEvent() == false)
    {
        return false;
    }
    return true;
}

bool SEASON3B::CNewUIMainFrameWindow::Update()
{
    if (m_bExpEffect == true)
    {
        if (timeGetTime() - m_dwExpEffectTime > 2000)
        {
            m_bExpEffect      = false;
            m_dwExpEffectTime = 0;
            m_dwGetExp        = 0;
        }
    }

    return true;
}

float SEASON3B::CNewUIMainFrameWindow::GetLayerDepth()
{
    return 10.6f;
}

float SEASON3B::CNewUIMainFrameWindow::GetKeyEventOrder()
{
    return 2.9f;
}

void SEASON3B::CNewUIMainFrameWindow::SetItemHotKey(int iHotKey, int iItemType, int iItemLevel)
{
    m_ItemHotKey.SetHotKey(iHotKey, iItemType, iItemLevel);
}

int SEASON3B::CNewUIMainFrameWindow::GetItemHotKey(int iHotKey)
{
    return m_ItemHotKey.GetHotKey(iHotKey);
}

int SEASON3B::CNewUIMainFrameWindow::GetItemHotKeyLevel(int iHotKey)
{
    return m_ItemHotKey.GetHotKeyLevel(iHotKey);
}

void SEASON3B::CNewUIMainFrameWindow::UseHotKeyItemRButton()
{
    m_ItemHotKey.UseItemRButton();
}

bool SEASON3B::CNewUIMainFrameWindow::UseTouchItemSlot(int slot)
{
    return m_ItemHotKey.UseSlot(slot);
}

bool SEASON3B::CNewUIMainFrameWindow::GetTouchItemSlotIdentity(int slot, int& inventoryIndex, DWORD& key)
{
    return m_ItemHotKey.GetSlotIdentity(slot, inventoryIndex, key);
}

void SEASON3B::CNewUIMainFrameWindow::UpdateItemHotKey()
{
    m_ItemHotKey.UpdateKeyEvent();
}

void SEASON3B::CNewUIMainFrameWindow::ResetSkillHotKey()
{
    g_pSkillList->Reset();
}

void SEASON3B::CNewUIMainFrameWindow::SetSkillHotKey(int iHotKey, int iSkillType)
{
    g_pSkillList->SetHotKey(iHotKey, iSkillType);
}

int SEASON3B::CNewUIMainFrameWindow::GetSkillHotKey(int iHotKey)
{
    return g_pSkillList->GetHotKey(iHotKey);
}

int SEASON3B::CNewUIMainFrameWindow::GetSkillHotKeyIndex(int iSkillType)
{
    return g_pSkillList->GetSkillIndex(iSkillType);
}

SEASON3B::CNewUIItemHotKey::CNewUIItemHotKey()
{
    for (int i = 0; i < HOTKEY_COUNT; ++i)
    {
        m_iHotKeyItemType[i]  = -1;
        m_iHotKeyItemLevel[i] = 0;
    }
}

SEASON3B::CNewUIItemHotKey::~CNewUIItemHotKey() {}

bool SEASON3B::CNewUIItemHotKey::UpdateKeyEvent()
{
    constexpr int keys[] = {'Q', 'W', 'E', 'R'};
    for (int slot = 0; slot < HOTKEY_COUNT; ++slot)
        if (SEASON3B::IsPress(keys[slot]))
            return !UseSlot(slot);
    return true;
}

bool SEASON3B::CNewUIItemHotKey::GetSlotIdentity(int slot, int& inventoryIndex, DWORD& key)
{
    if (slot < 0 || slot >= HOTKEY_COUNT || !g_pMyInventory)
        return false;
    inventoryIndex = FindHotKeyItem(slot);
    ITEM* item     = inventoryIndex < 0 ? nullptr : g_pMyInventory->FindItem(inventoryIndex);
    if (!item)
        return false;
    key = item->Key;
    return true;
}

bool SEASON3B::CNewUIItemHotKey::UseSlot(int slot)
{
    int   iIndex = -1;
    DWORD key    = 0;
    if (GetSlotIdentity(slot, iIndex, key))
    {
        ITEM* pItem = g_pMyInventory->FindItem(iIndex);
        if ((pItem->Type >= ITEM_POTION + 78 && pItem->Type <= ITEM_POTION + 82))
        {
            std::list<eBuffState> secretPotionbufflist;
            secretPotionbufflist.push_back(eBuff_SecretPotion1);
            secretPotionbufflist.push_back(eBuff_SecretPotion2);
            secretPotionbufflist.push_back(eBuff_SecretPotion3);
            secretPotionbufflist.push_back(eBuff_SecretPotion4);
            secretPotionbufflist.push_back(eBuff_SecretPotion5);

            if (g_isCharacterBufflist((&Hero->Object), secretPotionbufflist) != eBuffNone)
            {
                SEASON3B::CreateOkMessageBox(I18N::Game::YouCannotUseThisItemWhileThePotionEffectsRemainActive,
                                             RGBA(255, 30, 0, 255));
            }
            else
            {
                SendManualRequestUse(iIndex, 0);
            }
        }
        else

        {
            SendManualRequestUse(iIndex, 0);
        }
        return true;
    }

    return false;
}

SEASON3B::CNewUIItemHotKey::ItemTypeRange SEASON3B::CNewUIItemHotKey::GetHotKeyTypeRange(int hotKey)
{
    if (hotKey != HOTKEY_Q && hotKey != HOTKEY_W && hotKey != HOTKEY_E && hotKey != HOTKEY_R)
        return {0, 0};

    ItemTypeRange common;
    if (GetHotKeyCommonItem(hotKey, common.high, common.low))
        return common;

    const int itemType = m_iHotKeyItemType[hotKey];
    const bool healing = itemType >= ITEM_APPLE && itemType <= ITEM_LARGE_HEALING_POTION;
    const bool mana = itemType >= ITEM_SMALL_MANA_POTION && itemType <= ITEM_LARGE_MANA_POTION;
    if (healing || (hotKey == HOTKEY_Q && !mana))
        return {ITEM_LARGE_HEALING_POTION, ITEM_APPLE};

    if (mana || hotKey == HOTKEY_W)
        return {ITEM_LARGE_MANA_POTION, ITEM_SMALL_MANA_POTION};

    if (hotKey == HOTKEY_E)
        return {ITEM_ANTIDOTE, ITEM_ANTIDOTE};

    return {ITEM_LARGE_SHIELD_POTION, ITEM_SMALL_SHIELD_POTION};
}

static bool IsHotKeyHealingItem(int itemType)
{
    return itemType >= ITEM_APPLE && itemType <= ITEM_LARGE_HEALING_POTION;
}

int SEASON3B::CNewUIItemHotKey::CountHotKeyItems(ItemTypeRange range, int itemLevel)
{
    auto* inventory = g_pMyInventory->GetInventoryCtrl();
    const int inventorySize = inventory->GetNumberOfItems();
    int total = 0;
    for (int itemType = range.high; itemType >= range.low; --itemType)
    {
        for (int slot = 0; slot < inventorySize; ++slot)
        {
            const ITEM* item = inventory->GetItem(slot);
            if (!item || item->Type != itemType)
                continue;
            if (item->Level != itemLevel && !IsHotKeyHealingItem(itemType))
                continue;

            if (itemType == ITEM_ALE || itemType == ITEM_TOWN_PORTAL_SCROLL || itemType == ITEM_POTION + 20)
                ++total;
            else
                total += item->Durability;
        }
    }
    return total;
}

int SEASON3B::CNewUIItemHotKey::FindHotKeyItem(ItemTypeRange range, int itemLevel)
{
    for (int itemType = range.high; itemType >= range.low; --itemType)
    {
        const int index = IsHotKeyHealingItem(itemType)
            ? g_pMyInventory->FindItemReverseIndex(itemType)
            : g_pMyInventory->FindItemReverseIndex(itemType, itemLevel);
        if (index == -1)
            continue;

        const ITEM* item = g_pMyInventory->FindItem(index);
        const bool needsLevelMatch = item->Type == ITEM_SIEGE_POTION || item->Type == ITEM_TOWN_PORTAL_SCROLL ||
                                     item->Type == ITEM_POTION + 20;
        if (!needsLevelMatch || item->Level == itemLevel)
            return index;
    }
    return -1;
}

int SEASON3B::CNewUIItemHotKey::FindHotKeyItem(int hotKey)
{
    const auto range = GetHotKeyTypeRange(hotKey);
    return FindHotKeyItem(range, m_iHotKeyItemLevel[hotKey]);
}

bool SEASON3B::CNewUIItemHotKey::GetHotKeyCommonItem(IN int iHotKey, OUT int& iStart, OUT int& iEnd)
{
    switch (m_iHotKeyItemType[iHotKey])
    {
        case ITEM_SIEGE_POTION:
        case ITEM_ANTIDOTE:
        case ITEM_ALE:
        case ITEM_TOWN_PORTAL_SCROLL:
        case ITEM_POTION + 20:
        case ITEM_JACK_OLANTERN_BLESSINGS:
        case ITEM_JACK_OLANTERN_WRATH:
        case ITEM_JACK_OLANTERN_CRY:
        case ITEM_JACK_OLANTERN_FOOD:
        case ITEM_JACK_OLANTERN_DRINK:
        case ITEM_POTION + 70:
        case ITEM_POTION + 71:
        case ITEM_POTION + 78:
        case ITEM_POTION + 79:
        case ITEM_POTION + 80:
        case ITEM_POTION + 81:
        case ITEM_POTION + 82:
        case ITEM_POTION + 94:
        case ITEM_CHERRY_BLOSSOM_WINE:
        case ITEM_CHERRY_BLOSSOM_RICE_CAKE:
        case ITEM_CHERRY_BLOSSOM_FLOWER_PETAL:
        case ITEM_POTION + 133:
            if (m_iHotKeyItemType[iHotKey] != ITEM_POTION + 20 || m_iHotKeyItemLevel[iHotKey] == 0)
            {
                iStart = iEnd = m_iHotKeyItemType[iHotKey];
                return true;
            }
            break;
        default:
            if (m_iHotKeyItemType[iHotKey] >= ITEM_SMALL_SHIELD_POTION &&
                m_iHotKeyItemType[iHotKey] <= ITEM_LARGE_SHIELD_POTION)
            {
                iStart = ITEM_LARGE_SHIELD_POTION;
                iEnd   = ITEM_SMALL_SHIELD_POTION;
                return true;
            }
            else if (m_iHotKeyItemType[iHotKey] >= ITEM_SMALL_COMPLEX_POTION &&
                     m_iHotKeyItemType[iHotKey] <= ITEM_LARGE_COMPLEX_POTION)
            {
                iStart = ITEM_LARGE_COMPLEX_POTION;
                iEnd   = ITEM_SMALL_COMPLEX_POTION;
                return true;
            }
            break;
    }
    return false;
}

int SEASON3B::CNewUIItemHotKey::GetHotKeyItemCount(int hotKey)
{
    const auto range = GetHotKeyTypeRange(hotKey);
    return CountHotKeyItems(range, m_iHotKeyItemLevel[hotKey]);
}

void SEASON3B::CNewUIItemHotKey::SetHotKey(int iHotKey, int iItemType, int iItemLevel)
{
    if (iHotKey < 0 || iHotKey >= HOTKEY_COUNT)
    {
        return;
    }

    if (CNewUIMyInventory::CanRegisterItemHotKey(iItemType) == true)
    {
        m_iHotKeyItemType[iHotKey]  = iItemType;
        m_iHotKeyItemLevel[iHotKey] = iItemLevel;
    }
    else
    {
        m_iHotKeyItemType[iHotKey]  = -1;
        m_iHotKeyItemLevel[iHotKey] = 0;
    }
}

int SEASON3B::CNewUIItemHotKey::GetHotKey(int iHotKey)
{
    if (iHotKey >= 0 && iHotKey < HOTKEY_COUNT)
    {
        return m_iHotKeyItemType[iHotKey];
    }

    return -1;
}

int SEASON3B::CNewUIItemHotKey::GetHotKeyLevel(int iHotKey)
{
    if (iHotKey >= 0 && iHotKey < HOTKEY_COUNT)
    {
        return m_iHotKeyItemLevel[iHotKey];
    }

    return 0;
}

void SEASON3B::CNewUIItemHotKey::RenderItems()
{
    float x, y, width, height;

    for (int i = 0; i < HOTKEY_COUNT; ++i)
    {
        int iIndex = FindHotKeyItem(i);
        if (iIndex != -1)
        {
            ITEM* pItem = g_pMyInventory->FindItem(iIndex);
            if (pItem)
            {
                x      = 10 + (i * 38);
                y      = 443;
                width  = 20;
                height = 20;
                RenderItem3D(HudX(x), HudY(y), HudW(width), HudH(height), pItem->Type, pItem->Level, 0, 0);
            }
        }
    }
}

void SEASON3B::CNewUIItemHotKey::RenderItemCount()
{
    float x, y, width, height;

    glColor4f(1.f, 1.f, 1.f, 1.f);

    for (int i = 0; i < HOTKEY_COUNT; ++i)
    {
        int iCount = GetHotKeyItemCount(i);
        if (iCount > 0)
        {
            x      = 30 + (i * 38);
            y      = 457;
            width  = 8;
            height = 9;
            RenderHudNumber(x, y, iCount);
        }
    }
}

void SEASON3B::CNewUIItemHotKey::UseItemRButton()
{
    constexpr float firstSlotX = 10.f;
    constexpr float slotY = 445.f;
    constexpr float slotStride = 38.f;
    constexpr float slotSize = 20.f;

    for (int slot = 0; slot < HOTKEY_COUNT; ++slot)
    {
        const float slotX = firstSlotX + slot * slotStride;
        if (!CheckHudMouseIn(slotX, slotY, slotSize, slotSize) || !MouseRButtonPush)
            continue;

        MouseRButtonPush = false;
        if (UseSlot(slot))
            return;
    }
}

SEASON3B::CNewUISkillList::CNewUISkillList()
{
    m_pNewUIMng         = NULL;
    m_pNewUI3DRenderMng = NULL;
    m_wHeroPriorSkill   = 0;
    Reset();
}

SEASON3B::CNewUISkillList::~CNewUISkillList()
{
    Release();
}

bool SEASON3B::CNewUISkillList::Create(CNewUIManager* pNewUIMng, CNewUI3DRenderMng* pNewUI3DRenderMng)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_SKILL_LIST, this);

    m_pNewUI3DRenderMng = pNewUI3DRenderMng;

    LoadImages();

    Show(true);

    return true;
}

void SEASON3B::CNewUISkillList::Release()
{
    if (m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->DeleteUI2DEffectObject(UI2DEffectCallback);
        m_pNewUI3DRenderMng = NULL;
    }

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void SEASON3B::CNewUISkillList::Reset()
{
    m_bSkillList         = false;
    m_bHotKeySkillListUp = false;

    m_bRenderSkillInfo     = false;
    m_iRenderSkillInfoType = 0;
    m_iRenderSkillInfoPosX = 0;
    m_iRenderSkillInfoPosY = 0;

    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        m_iHotKeySkillType[i] = -1;
    }

    m_EventState = EVENT_NONE;
}

void SEASON3B::CNewUISkillList::LoadImages()
{
    LoadBitmap(L"Interface\\newui_skill.jpg", IMAGE_SKILL1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skill2.jpg", IMAGE_SKILL2, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_command.jpg", IMAGE_COMMAND, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skillbox.jpg", IMAGE_SKILLBOX, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skillbox2.jpg", IMAGE_SKILLBOX_USE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill.jpg", IMAGE_NON_SKILL1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill2.jpg", IMAGE_NON_SKILL2, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_command.jpg", IMAGE_NON_COMMAND, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skill3.jpg", IMAGE_SKILL3, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill3.jpg", IMAGE_NON_SKILL3, GL_LINEAR);
}

void SEASON3B::CNewUISkillList::UnloadImages()
{
    DeleteBitmap(IMAGE_SKILL1);
    DeleteBitmap(IMAGE_SKILL2);
    DeleteBitmap(IMAGE_COMMAND);
    DeleteBitmap(IMAGE_SKILLBOX);
    DeleteBitmap(IMAGE_SKILLBOX_USE);
    DeleteBitmap(IMAGE_NON_SKILL1);
    DeleteBitmap(IMAGE_NON_SKILL2);
    DeleteBitmap(IMAGE_NON_COMMAND);
    DeleteBitmap(IMAGE_SKILL3);
    DeleteBitmap(IMAGE_NON_SKILL3);
}

namespace
{
constexpr float kCurrentSkillY = 431.f;
constexpr float kFirstHotKeyX = 222.f;
constexpr float kHotKeyTooltipOffset = 5.f;
constexpr int kVisibleHotKeyCount = 5;
constexpr float kSkillGridCenter = 385.f;
constexpr float kSkillGridFirstRowY = 390.f;
constexpr float kSkillCellWidth = 32.f;
constexpr float kSkillCellHeight = 38.f;
constexpr float kPetGridStartX = 353.f;
constexpr float kPetGridY = 352.f;
constexpr int kFirstRowBilateralSlots = 14;
constexpr int kFirstRowSkillSlots = 18;

struct SkillGridCell { float x; float y; };

SkillGridCell SkillGridCellAt(int slot)
{
    if (slot < kFirstRowBilateralSlots)
    {
        const int column = slot / 2;
        const int offset = slot % 2 == 0 ? column : -(column + 1);
        return {kSkillGridCenter + offset * kSkillCellWidth, kSkillGridFirstRowY};
    }

    if (slot < kFirstRowSkillSlots)
    {
        const int column = slot - kFirstRowBilateralSlots;
        return {kSkillGridCenter - 8 * kSkillCellWidth - column * kSkillCellWidth, kSkillGridFirstRowY};
    }

    const int column = slot - (kFirstRowSkillSlots - 1);
    const float x = kSkillGridCenter - 12 * kSkillCellWidth + column * kSkillCellWidth;
    return {x, kSkillGridFirstRowY - kSkillCellHeight};
}

bool IsVisiblePopupSkill(WORD skillType)
{
    if (skillType == 0 || (skillType >= AT_SKILL_STUN && skillType <= AT_SKILL_REMOVAL_BUFF))
        return false;
    return SkillAttribute[skillType].SkillUseType != SKILL_USE_TYPE_MASTERLEVEL;
}

bool CanHoverSkillHotKey(int skillIndex)
{
    if (skillIndex >= AT_PET_COMMAND_DEFAULT && skillIndex < AT_PET_COMMAND_END)
        return Hero->m_pPet != nullptr;
    if (skillIndex < 0 || skillIndex >= MAX_MAGIC)
        return false;

    const WORD skillType = CharacterAttribute->Skill[skillIndex];
    return skillType < MAX_SKILLS && IsVisiblePopupSkill(skillType);
}
}

bool SEASON3B::CNewUISkillList::UpdateMouseEvent()
{
#ifdef MOD_SKILLLIST_UPDATEMOUSE_BLOCK
    if (GFxProcess::GetInstancePtr()->GetUISelect() == 1)
    {
        return true;
    }
#endif  //MOD_SKILLLIST_UPDATEMOUSE_BLOCK

    if (g_isCharacterBuff((&Hero->Object), eBuff_DuelWatch))
    {
        m_bSkillList = false;
        return true;
    }

    const BYTE bySkillNumber = CharacterAttribute->SkillNumber;

    m_bRenderSkillInfo = false;

    if (bySkillNumber <= 0)
    {
        return true;
    }

    const auto fromCurrentSkill = UpdateCurrentSkillMouse();
    if (fromCurrentSkill != MouseFlow::NextRegion)
        return fromCurrentSkill == MouseFlow::PassToWorld;

    const auto fromHotKeys = UpdateSkillHotKeyMouse();
    if (fromHotKeys != MouseFlow::NextRegion)
        return fromHotKeys == MouseFlow::PassToWorld;

    if (!m_bSkillList)
        return true;

    return UpdateOpenSkillGrid();
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdateCurrentSkillMouse()
{
    constexpr float x = kSkillGridCenter;
    constexpr float y = kCurrentSkillY;
    constexpr float width = kSkillCellWidth;
    constexpr float height = kSkillCellHeight;
    if (m_EventState == EVENT_NONE && MouseLButtonPush == false && CheckHudMouseIn(x, y, width, height) == true)
    {
        m_EventState = EVENT_BTN_HOVER_CURRENTSKILL;
        return MouseFlow::PassToWorld;
    }
    if (m_EventState == EVENT_BTN_HOVER_CURRENTSKILL && MouseLButtonPush == false &&
        CheckHudMouseIn(x, y, width, height) == false)
    {
        m_EventState = EVENT_NONE;
        return MouseFlow::PassToWorld;
    }
    if (m_EventState == EVENT_BTN_HOVER_CURRENTSKILL && (MouseLButtonPush == true || MouseLButtonDBClick == true) &&
        CheckHudMouseIn(x, y, width, height) == true)
    {
        m_EventState = EVENT_BTN_DOWN_CURRENTSKILL;
        return MouseFlow::CaptureInHud;
    }
    if (m_EventState == EVENT_BTN_DOWN_CURRENTSKILL && !MouseLButtonPush && !MouseLButtonDBClick)
    {
        if (CheckHudMouseIn(x, y, width, height))
        {
            m_bSkillList = !m_bSkillList;
            PlayBuffer(SOUND_CLICK01);
            m_EventState = EVENT_NONE;
            return MouseFlow::CaptureInHud;
        }
        m_EventState = EVENT_NONE;
        return MouseFlow::PassToWorld;
    }

    if (m_EventState == EVENT_BTN_HOVER_CURRENTSKILL)
    {
        m_bRenderSkillInfo     = true;
        m_iRenderSkillInfoType = Hero->CurrentSkill;
        m_iRenderSkillInfoPosX = static_cast<int>(HudX(x - 5.f));
        m_iRenderSkillInfoPosY = static_cast<int>(HudY(y));

        return MouseFlow::CaptureInHud;
    }
    else if (m_EventState == EVENT_BTN_DOWN_CURRENTSKILL)
    {
        return MouseFlow::CaptureInHud;
    }

    return MouseFlow::NextRegion;
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdateSkillHotKeyMouse()
{
    constexpr float x = kFirstHotKeyX;
    constexpr float y = kCurrentSkillY;
    constexpr float width = kSkillCellWidth * kVisibleHotKeyCount;
    constexpr float height = kSkillCellHeight;
    if (m_EventState == EVENT_NONE && MouseLButtonPush == false && CheckHudMouseIn(x, y, width, height) == true)
    {
        m_EventState = EVENT_BTN_HOVER_SKILLHOTKEY;
        return MouseFlow::PassToWorld;
    }
    if (m_EventState == EVENT_BTN_HOVER_SKILLHOTKEY && MouseLButtonPush == false &&
        CheckHudMouseIn(x, y, width, height) == false)
    {
        m_EventState = EVENT_NONE;
        return MouseFlow::PassToWorld;
    }
    if (m_EventState == EVENT_BTN_HOVER_SKILLHOTKEY && MouseLButtonPush == true &&
        CheckHudMouseIn(x, y, width, height) == true)
    {
        m_EventState = EVENT_BTN_DOWN_SKILLHOTKEY;
        return MouseFlow::CaptureInHud;
    }

    const auto fromHotKeyCell = UpdateHoveredHotKey();
    if (fromHotKeyCell != MouseFlow::NextRegion)
        return fromHotKeyCell;

    if (m_EventState == EVENT_BTN_DOWN_SKILLHOTKEY)
    {
        if (MouseLButtonPush == false && CheckHudMouseIn(x, y, width, height) == false)
        {
            m_EventState = EVENT_NONE;
            return MouseFlow::PassToWorld;
        }
        return MouseFlow::CaptureInHud;
    }
    return MouseFlow::NextRegion;
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdateHoveredHotKey()
{
    float slotX = kFirstHotKeyX - kSkillCellWidth;
    const int firstSlot = m_bHotKeySkillListUp ? 6 : 1;
    for (int visibleSlot = 0; visibleSlot < kVisibleHotKeyCount; ++visibleSlot)
    {
        const int hotKeyNumber = (firstSlot + visibleSlot) % SKILLHOTKEY_COUNT;
        slotX += kSkillCellWidth;
        if (!CheckHudMouseIn(slotX, kCurrentSkillY, kSkillCellWidth, kSkillCellHeight))
            continue;

        const int skillIndex = m_iHotKeySkillType[hotKeyNumber];
        if (skillIndex == -1)
        {
            ClearEmptyHotKeyHover();
            continue;
        }
        if (!CanHoverSkillHotKey(skillIndex))
            continue;

        if (m_EventState == EVENT_BTN_HOVER_SKILLHOTKEY)
        {
            UpdateHoveredSkillTooltip(skillIndex, slotX - kHotKeyTooltipOffset, kCurrentSkillY);
            return MouseFlow::PassToWorld;
        }
        if (m_EventState != EVENT_BTN_DOWN_SKILLHOTKEY || MouseLButtonPush)
            continue;

        m_EventState = EVENT_NONE;
        if (m_iRenderSkillInfoType != skillIndex)
            continue;

        SelectSkillWithClick(skillIndex);
        return MouseFlow::CaptureInHud;
    }
    return MouseFlow::NextRegion;
}

void SEASON3B::CNewUISkillList::ClearEmptyHotKeyHover()
{
    if (m_EventState == EVENT_BTN_HOVER_SKILLHOTKEY)
    {
        m_bRenderSkillInfo = false;
        m_iRenderSkillInfoType = -1;
    }
    if (m_EventState == EVENT_BTN_DOWN_SKILLHOTKEY && !MouseLButtonPush)
        m_EventState = EVENT_NONE;
}

void SEASON3B::CNewUISkillList::UpdateHoveredSkillTooltip(int skillIndex, float x, float y)
{
    m_bRenderSkillInfo = true;
    m_iRenderSkillInfoType = skillIndex;
    m_iRenderSkillInfoPosX = static_cast<int>(HudX(x));
    m_iRenderSkillInfoPosY = static_cast<int>(HudY(y));
}

void SEASON3B::CNewUISkillList::SelectSkillWithClick(int skillIndex)
{
    if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_MAGIC)
        m_wHeroPriorSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
    Hero->CurrentSkill = skillIndex;
    PlayBuffer(SOUND_CLICK01);
}

void SEASON3B::CNewUISkillList::PickPopupSkill(int skillIndex)
{
    m_EventState = EVENT_NONE;
    if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_MAGIC)
        m_wHeroPriorSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
    Hero->CurrentSkill = skillIndex;
    m_bSkillList = false;
    PlayBuffer(SOUND_CLICK01);
}

bool SEASON3B::CNewUISkillList::UpdateOpenSkillGrid()
{
    bool hitGrid = false;
    const auto fromCharacterSkill = UpdateCharacterSkillGrid(hitGrid);
    if (fromCharacterSkill != MouseFlow::NextRegion)
        return fromCharacterSkill == MouseFlow::PassToWorld;

    const auto fromPetSkill = UpdatePetSkillGrid(hitGrid);
    if (fromPetSkill != MouseFlow::NextRegion)
        return fromPetSkill == MouseFlow::PassToWorld;

    if (hitGrid == false && m_EventState == EVENT_BTN_HOVER_SKILLLIST)
    {
        m_EventState = EVENT_NONE;
        return true;
    }
    if (hitGrid == false && MouseLButtonPush == false && m_EventState == EVENT_BTN_DOWN_SKILLLIST)
    {
        m_EventState = EVENT_NONE;
        return false;
    }
    if (m_EventState == EVENT_BTN_DOWN_SKILLLIST)
    {
        if (MouseLButtonPush == false)
        {
            m_EventState = EVENT_NONE;
            return true;
        }
        return false;
    }

    return true;
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdateCharacterSkillGrid(bool& hitGrid)
{
    const auto previousEvent = m_EventState;
    int visibleSlot = 0;
    for (int skillIndex = 0; skillIndex < MAX_MAGIC; ++skillIndex)
    {
        const WORD skillType = CharacterAttribute->Skill[skillIndex];
        if (!IsVisiblePopupSkill(skillType))
            continue;

        const auto cell = SkillGridCellAt(visibleSlot++);
        if (!CheckHudMouseIn(cell.x, cell.y, kSkillCellWidth, kSkillCellHeight))
            continue;

        hitGrid = true;
        if (m_EventState == EVENT_NONE && !MouseLButtonPush)
        {
            m_EventState = EVENT_BTN_HOVER_SKILLLIST;
            break;
        }
        if (m_EventState == EVENT_BTN_HOVER_SKILLLIST && MouseLButtonPush)
        {
            m_EventState = EVENT_BTN_DOWN_SKILLLIST;
            break;
        }
        if (m_EventState == EVENT_BTN_HOVER_SKILLLIST)
            UpdateHoveredSkillTooltip(skillIndex, cell.x, cell.y);

        if (m_EventState == EVENT_BTN_DOWN_SKILLLIST && !MouseLButtonPush &&
            m_iRenderSkillInfoType == skillIndex)
        {
            PickPopupSkill(skillIndex);
            return MouseFlow::CaptureInHud;
        }
    }

    if (previousEvent == m_EventState)
        return MouseFlow::NextRegion;
    if (m_EventState == EVENT_NONE || m_EventState == EVENT_BTN_HOVER_SKILLLIST)
        return MouseFlow::PassToWorld;
    return MouseFlow::CaptureInHud;
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdatePetSkillGrid(bool& hitGrid)
{
    if (!Hero->m_pPet)
        return MouseFlow::NextRegion;

    for (int petCommand = AT_PET_COMMAND_DEFAULT; petCommand < AT_PET_COMMAND_END; ++petCommand)
    {
        const int slot = petCommand - AT_PET_COMMAND_DEFAULT;
        const float x = kPetGridStartX + slot * kSkillCellWidth;
        if (!CheckHudMouseIn(x, kPetGridY, kSkillCellWidth, kSkillCellHeight))
            continue;

        hitGrid = true;
        if (m_EventState == EVENT_NONE && !MouseLButtonPush)
        {
            m_EventState = EVENT_BTN_HOVER_SKILLLIST;
            return MouseFlow::PassToWorld;
        }
        if (m_EventState == EVENT_BTN_HOVER_SKILLLIST && MouseLButtonPush)
        {
            m_EventState = EVENT_BTN_DOWN_SKILLLIST;
            return MouseFlow::CaptureInHud;
        }
        if (m_EventState == EVENT_BTN_HOVER_SKILLLIST)
            UpdateHoveredSkillTooltip(petCommand, x, kPetGridY);

        if (m_EventState == EVENT_BTN_DOWN_SKILLLIST && !MouseLButtonPush &&
            m_iRenderSkillInfoType == petCommand)
        {
            PickPopupSkill(petCommand);
            return MouseFlow::CaptureInHud;
        }
    }
    return MouseFlow::NextRegion;
}

bool SEASON3B::CNewUISkillList::UpdateKeyEvent()
{
    for (int i = 0; i < 9; ++i)
    {
        if (SEASON3B::IsPress('1' + i))
        {
            UseHotKey(i + 1);
        }
    }

    if (SEASON3B::IsPress('0'))
    {
        UseHotKey(0);
    }

    if (m_EventState == EVENT_BTN_HOVER_SKILLLIST && SEASON3B::IsRepeat(VK_CONTROL))
    {
        for (int slot = 1; slot < SKILLHOTKEY_COUNT; ++slot)
        {
            if (!SEASON3B::IsPress('0' + slot))
                continue;

            SetHotKey(slot, m_iRenderSkillInfoType);
            return false;
        }

        if (SEASON3B::IsPress('0'))
        {
            SetHotKey(0, m_iRenderSkillInfoType);
            return false;
        }
    }

    if (SEASON3B::IsRepeat(VK_SHIFT))
    {
        for (int i = 0; i < 4; ++i)
        {
            if (SEASON3B::IsPress('1' + i))
            {
                Hero->CurrentSkill = AT_PET_COMMAND_DEFAULT + i;
                return false;
            }
        }
    }

    return true;
}

bool SEASON3B::CNewUISkillList::IsArrayUp(BYTE bySkill)
{
    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == bySkill)
        {
            if (i == 0 || i > 5)
            {
                return true;
            }
            else
            {
                return false;
            }
        }
    }

    return false;
}

bool SEASON3B::CNewUISkillList::IsArrayIn(BYTE bySkill)
{
    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == bySkill)
        {
            return true;
        }
    }

    return false;
}

void SEASON3B::CNewUISkillList::SetHotKey(int iHotKey, int iSkillType)
{
    if (iHotKey < 0 || iHotKey >= SKILLHOTKEY_COUNT)
    {
        return;
    }

    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == iSkillType)
        {
            m_iHotKeySkillType[i] = -1;
            break;
        }
    }

    m_iHotKeySkillType[iHotKey] = iSkillType;
}

int SEASON3B::CNewUISkillList::GetHotKey(int iHotKey)
{
    if (iHotKey < 0 || iHotKey >= SKILLHOTKEY_COUNT)
    {
        return -1;
    }
    return m_iHotKeySkillType[iHotKey];
}

int SEASON3B::CNewUISkillList::GetSkillIndex(int iSkillType)
{
    // special handling for skills with different skill id for the trigger
    if (iSkillType == AT_SKILL_NOVA_BEGIN)
    {
        iSkillType = AT_SKILL_NOVA;
    }

    int iReturn = -1;
    for (int i = 0; i < MAX_MAGIC; ++i)
    {
        if (CharacterAttribute->Skill[i] == iSkillType)
        {
            iReturn = i;
            break;
        }
    }

    return iReturn;
}

bool SEASON3B::CNewUISkillList::SelectAdjacentHotKeySkill(int direction)
{
    if (direction == 0 || Hero == nullptr || CharacterAttribute == nullptr)
        return false;

    int currentSlot = -1;
    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == Hero->CurrentSkill)
        {
            currentSlot = i;
            break;
        }
    }

    const int step = direction < 0 ? -1 : 1;
    for (int offset = 1; offset <= SKILLHOTKEY_COUNT; ++offset)
    {
        int slot = currentSlot + step * offset;
        slot %= SKILLHOTKEY_COUNT;
        if (slot < 0)
            slot += SKILLHOTKEY_COUNT;

        const int skillIndex = m_iHotKeySkillType[slot];
        if (skillIndex >= AT_PET_COMMAND_DEFAULT && skillIndex < AT_PET_COMMAND_END)
        {
            if (Hero->m_pPet == NULL)
                continue;
        }
        else if (skillIndex < 0 || skillIndex >= MAX_MAGIC || CharacterAttribute->Skill[skillIndex] == 0)
        {
            continue;
        }

        const int before = Hero->CurrentSkill;
        UseHotKey(slot);
        return Hero->CurrentSkill != before;
    }

    return false;
}

void SEASON3B::CNewUISkillList::UseHotKey(int iHotKey)
{
    if (iHotKey < 0 || iHotKey >= SKILLHOTKEY_COUNT)
    {
        return;
    }

    const int hotKeyTarget = m_iHotKeySkillType[iHotKey];
    if (hotKeyTarget != -1)
    {
        if (hotKeyTarget >= AT_PET_COMMAND_DEFAULT && hotKeyTarget < AT_PET_COMMAND_END)
        {
            if (Hero->m_pPet == NULL)
            {
                return;
            }

            if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_MAGIC)
            {
                m_wHeroPriorSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
            }
            Hero->CurrentSkill = hotKeyTarget;
            return;
        }

        if (hotKeyTarget < 0 || hotKeyTarget >= MAX_MAGIC)
        {
            return;
        }

        auto wHotKeySkill = CharacterAttribute->Skill[hotKeyTarget];

        if (wHotKeySkill == 0)
        {
            return;
        }

        if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_MAGIC)
        {
            m_wHeroPriorSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
        }

        Hero->CurrentSkill = hotKeyTarget;

        auto bySkill = CharacterAttribute->Skill[Hero->CurrentSkill];

        if (g_pOption->IsAutoAttack() == true && gMapManager.WorldActive != WD_6STADIUM &&
            gMapManager.InChaosCastle() == false && (bySkill == AT_SKILL_TELEPORT || bySkill == AT_SKILL_TELEPORT_ALLY))
        {
            SelectedCharacter = -1;
            Attacking         = -1;
        }
    }
}

bool SEASON3B::CNewUISkillList::Update()
{
    if (IsArrayIn(Hero->CurrentSkill) == true)
    {
        if (IsArrayUp(Hero->CurrentSkill) == true)
        {
            m_bHotKeySkillListUp = true;
        }
        else
        {
            m_bHotKeySkillListUp = false;
        }
    }

    if (Hero->m_pPet == NULL)
    {
        if (Hero->CurrentSkill >= AT_PET_COMMAND_DEFAULT && Hero->CurrentSkill < AT_PET_COMMAND_END)
        {
            Hero->CurrentSkill = 0;
        }
    }

    return true;
}

void SEASON3B::CNewUISkillList::RenderCurrentSkillAndHotSkillList()
{
    if (CharacterAttribute->SkillNumber == 0)
        return;

    const int firstSlot = m_bHotKeySkillListUp ? 6 : 1;
    for (int visibleSlot = 0; visibleSlot < kVisibleHotKeyCount; ++visibleSlot)
    {
        const int hotKeyNumber = (firstSlot + visibleSlot) % SKILLHOTKEY_COUNT;
        const int skillIndex = m_iHotKeySkillType[hotKeyNumber];
        if (skillIndex == -1)
            continue;

        const bool petCommand = skillIndex >= AT_PET_COMMAND_DEFAULT && skillIndex < AT_PET_COMMAND_END;
        if (petCommand && !Hero->m_pPet)
            continue;

        const float x = kFirstHotKeyX + visibleSlot * kSkillCellWidth;
        if (Hero->CurrentSkill == skillIndex)
            RenderHudImage(IMAGE_SKILLBOX_USE, x, kCurrentSkillY, kSkillCellWidth, kSkillCellHeight);

        RenderSkillIcon(skillIndex, x + 6, kCurrentSkillY + 6, 20, 28);
    }

    RenderSkillIcon(Hero->CurrentSkill, 392, 437, 20, 28);
}

bool SEASON3B::CNewUISkillList::Render()
{
    if (CharacterAttribute->SkillNumber > 0 && m_bSkillList)
        RenderOpenSkillGrid();

    // UpdateMouseEvent owns hover state; render may run multiple times per input tick.
    // Keep drawing until the next input tick clears hover. The renderer drains the effect queue every frame.
    if (m_bRenderSkillInfo == true && m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, 0, 0);
    }

    return true;
}


void SEASON3B::CNewUISkillList::RenderOpenSkillGrid()
{
    int visibleSlot = 0;
    for (int skillIndex = 0; skillIndex < MAX_MAGIC; ++skillIndex)
    {
        const WORD skillType = CharacterAttribute->Skill[skillIndex];
        if (!IsVisiblePopupSkill(skillType))
            continue;

        const auto cell = SkillGridCellAt(visibleSlot++);
        const int background = skillIndex == Hero->CurrentSkill ? IMAGE_SKILLBOX_USE : IMAGE_SKILLBOX;
        RenderHudImage(background, cell.x, cell.y, kSkillCellWidth, kSkillCellHeight);
        RenderSkillIcon(skillIndex, cell.x + 6, cell.y + 6, 20, 28);
    }
    RenderPetSkill();
}

void SEASON3B::CNewUISkillList::RenderSkillInfo()
{
    UI::Skills::Tooltip::Render(m_iRenderSkillInfoPosX + 15, m_iRenderSkillInfoPosY - 10, m_iRenderSkillInfoType);
}

float SEASON3B::CNewUISkillList::GetLayerDepth()
{
    return 5.2f;
}

WORD SEASON3B::CNewUISkillList::GetHeroPriorSkill()
{
    return m_wHeroPriorSkill;
}

void SEASON3B::CNewUISkillList::SetHeroPriorSkill(BYTE bySkill)
{
    m_wHeroPriorSkill = bySkill;
}

void SEASON3B::CNewUISkillList::RenderPetSkill()
{
    if (Hero->m_pPet == NULL)
    {
        return;
    }

    float x, y, width, height;

    x      = 353.f;
    y      = 352;
    width  = 32;
    height = 38;
    for (int i = AT_PET_COMMAND_DEFAULT; i < AT_PET_COMMAND_END; ++i)
    {
        if (i == Hero->CurrentSkill)
        {
            RenderHudImage(IMAGE_SKILLBOX_USE, x, y, width, height);
        }
        else
        {
            RenderHudImage(IMAGE_SKILLBOX, x, y, width, height);
        }

        RenderSkillIcon(i, x + 6, y + 6, 20, 28);
        x += width;
    }
}

namespace
{
constexpr float kSkillAtlasSize = 256.f;
struct SkillAtlasCell { float u; float v; int kind; };

void CheckSkillAttributeAndMountRestrictions(ActionSkillType skillType, BYTE skillUseType, bool& unavailable)
{
    if (!gSkillManager.AreSkillAttributeRequirementsMet(skillType))
    {
        unavailable = true;
    }

    if (IsCanBCSkill(skillType) == false)
    {
        unavailable = true;
    }
    if (g_isCharacterBuff((&Hero->Object), eBuff_AddSkill) && skillUseType == SKILL_USE_TYPE_BRAND)
    {
        unavailable = true;
    }
    auto isSittingOnPet = (Hero->Helper.Type == MODEL_HORN_OF_UNIRIA || Hero->Helper.Type == MODEL_HORN_OF_DINORANT ||
                           Hero->Helper.Type == MODEL_HORN_OF_FENRIR);
    if (skillType == AT_SKILL_IMPALE && !isSittingOnPet)
    {
        unavailable = true;
    }

    if (skillType == AT_SKILL_IMPALE && isSittingOnPet)
    {
        int leftWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
        int rightWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;
        if ((leftWeaponType < ITEM_SPEAR || leftWeaponType >= ITEM_BOW) &&
            (rightWeaponType < ITEM_SPEAR || rightWeaponType >= ITEM_BOW))
        {
            unavailable = true;
        }
    }

    if (isSittingOnPet && ((skillType >= AT_SKILL_BLOCKING && skillType <= AT_SKILL_SLASH) ||
                           skillType == AT_SKILL_FALLING_SLASH_STR || skillType == AT_SKILL_LUNGE_STR ||
                           skillType == AT_SKILL_CYCLONE_STR || skillType == AT_SKILL_CYCLONE_STR_MG ||
                           skillType == AT_SKILL_SLASH_STR))
    {
        unavailable = true;
    }

    if ((skillType == AT_SKILL_POWER_SLASH || skillType == AT_SKILL_POWER_SLASH_STR) && isSittingOnPet)
    {
        unavailable = true;
    }
}

void CheckPartyAndPetRestrictions(ActionSkillType skillType, bool& unavailable)
{
    if (skillType == AT_SKILL_PARTY_TELEPORT && PartyNumber <= 0)
    {
        unavailable = true;
    }

    if (skillType == AT_SKILL_PARTY_TELEPORT &&
        (IsDoppelGanger1() || IsDoppelGanger2() || IsDoppelGanger3() || IsDoppelGanger4()))
    {
        unavailable = true;
    }

    if (skillType == AT_SKILL_EARTHSHAKE || skillType == AT_SKILL_EARTHSHAKE_STR ||
        skillType == AT_SKILL_EARTHSHAKE_MASTERY)
    {
        BYTE byDarkHorseLife = 0;
        byDarkHorseLife      = CharacterMachine->Equipment[EQUIPMENT_HELPER].Durability;
        if (byDarkHorseLife == 0 || Hero->Helper.Type != MODEL_DARK_HORSE_ITEM)
        {
            unavailable = true;
        }
    }
#ifdef PJH_FIX_SPRIT
    /*박종훈*/
    if (skillType >= AT_PET_COMMAND_DEFAULT && skillType < AT_PET_COMMAND_END)
    {
        int      iCharisma = CharacterAttribute->Charisma + CharacterAttribute->AddCharisma;
        PET_INFO PetInfo;
        giPetManager::GetPetInfo(PetInfo, 421 - PET_TYPE_DARK_SPIRIT);
        int RequireCharisma = (185 + (PetInfo.m_wLevel * 15));
        if (RequireCharisma > iCharisma)
        {
            unavailable = true;
        }
    }
#endif  //PJH_FIX_SPRIT
    if ((skillType == AT_SKILL_INFINITY_ARROW) || (skillType == AT_SKILL_INFINITY_ARROW_STR) ||
        (skillType == AT_SKILL_EXPANSION_OF_WIZARDRY) || (skillType == AT_SKILL_EXPANSION_OF_WIZARDRY_STR) ||
        (skillType == AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY))
    {
        if ((g_isCharacterBuff((&Hero->Object), eBuff_InfinityArrow)) ||
            (g_isCharacterBuff((&Hero->Object), eBuff_SwellOfMagicPower)))
        {
            unavailable = true;
        }
    }
}

void CheckWeaponAndAttributeRestrictions(ActionSkillType skillType, bool& unavailable)
{
    if (skillType == AT_SKILL_FIRE_SLASH || skillType == AT_SKILL_FIRE_SLASH_STR)
    {
        WORD       Strength;
        const WORD wRequireStrength = 596;
        Strength                    = CharacterAttribute->Strength + CharacterAttribute->AddStrength;
        if (Strength < wRequireStrength)
        {
            unavailable = true;
        }
        int leftWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
        int rightWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;

        const bool rightIsStaff = rightWeaponType >= ITEM_STAFF && rightWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        const bool leftIsStaff = leftWeaponType >= ITEM_STAFF && leftWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        if (rightWeaponType == -1 || rightIsStaff || leftIsStaff)
        {
            unavailable = true;
        }
    }

    switch (skillType)
    {

        case AT_SKILL_ICE_ARROW:
        case AT_SKILL_ICE_ARROW_STR: {
            WORD       Dexterity;
            const WORD wRequireDexterity = 646;
            Dexterity                    = CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity;
            if (Dexterity < wRequireDexterity)
            {
                unavailable = true;
            }
        }
        break;
    }

    if (skillType == AT_SKILL_TWISTING_SLASH || skillType == AT_SKILL_TWISTING_SLASH_STR ||
        skillType == AT_SKILL_TWISTING_SLASH_STR_MG || skillType == AT_SKILL_TWISTING_SLASH_MASTERY ||
        skillType == AT_SKILL_RAGEFUL_BLOW || skillType == AT_SKILL_RAGEFUL_BLOW_STR ||
        skillType == AT_SKILL_RAGEFUL_BLOW_MASTERY || skillType == AT_SKILL_DEATHSTAB ||
        skillType == AT_SKILL_DEATHSTAB_STR)
    {
        int leftWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
        int rightWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;

        const bool rightIsStaff = rightWeaponType >= ITEM_STAFF && rightWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        const bool leftIsStaff = leftWeaponType >= ITEM_STAFF && leftWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        if (rightWeaponType == -1 || rightIsStaff || leftIsStaff)
        {
            unavailable = true;
        }
    }
}

void CheckCastleRestrictions(ActionSkillType skillType, bool& unavailable)
{
    if (gMapManager.InChaosCastle() == true)
    {
        if (skillType == AT_SKILL_EARTHSHAKE || skillType == AT_SKILL_EARTHSHAKE_STR ||
            skillType == AT_SKILL_EARTHSHAKE_MASTERY || skillType == AT_SKILL_RIDER ||
            (static_cast<int>(skillType) >= static_cast<int>(AT_PET_COMMAND_DEFAULT) &&
             static_cast<int>(skillType) <= static_cast<int>(AT_PET_COMMAND_TARGET)))
        {
            unavailable = true;
        }
    }
    else
    {
        if (skillType == AT_SKILL_EARTHSHAKE || skillType == AT_SKILL_EARTHSHAKE_STR ||
            skillType == AT_SKILL_EARTHSHAKE_MASTERY)
        {
            BYTE byDarkHorseLife = 0;
            byDarkHorseLife      = CharacterMachine->Equipment[EQUIPMENT_HELPER].Durability;
            if (byDarkHorseLife == 0)
            {
                unavailable = true;
            }
        }
    }
}

void CheckRageFighterRestrictions(ActionSkillType skillType, bool& unavailable)
{
    if (!g_CMonkSystem.IsSwordformGlovesUseSkill(skillType))
    {
        unavailable = true;
    }
    if (g_CMonkSystem.IsRideNotUseSkill(skillType, Hero->Helper.Type))
    {
        unavailable = true;
    }

    ITEM* pLeftRing  = &CharacterMachine->Equipment[EQUIPMENT_RING_LEFT];
    ITEM* pRightRing = &CharacterMachine->Equipment[EQUIPMENT_RING_RIGHT];

    if (g_CMonkSystem.IsChangeringNotUseSkill(pLeftRing->Type, pRightRing->Type, pLeftRing->Level, pRightRing->Level) &&
        (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_RAGEFIGHTER))
    {
        unavailable = true;
    }
}

std::optional<SkillAtlasCell> FindCreatureSkillCell(ActionSkillType skillType, float width, float height)
{
    if (static_cast<int>(skillType) >= static_cast<int>(AT_PET_COMMAND_DEFAULT) &&
        static_cast<int>(skillType) <= static_cast<int>(AT_PET_COMMAND_END))
    {
        return SkillAtlasCell{((static_cast<int>(skillType) - AT_PET_COMMAND_DEFAULT) % 8) * width / kSkillAtlasSize,
                ((static_cast<int>(skillType) - AT_PET_COMMAND_DEFAULT) / 8) * height / kSkillAtlasSize,
                              SEASON3B::KOS_COMMAND};
    }
    if (skillType == AT_SKILL_PLASMA_STORM_FENRIR)
    {
        return SkillAtlasCell{4 * width / kSkillAtlasSize,
                0.f, SEASON3B::KOS_COMMAND};
    }
    if ((skillType >= AT_SKILL_ALICE_DRAINLIFE && skillType <= AT_SKILL_ALICE_THORNS))
    {
        return SkillAtlasCell{((skillType - AT_SKILL_ALICE_DRAINLIFE) % 8) * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType >= AT_SKILL_ALICE_SLEEP && skillType <= AT_SKILL_ALICE_BLIND)
    {
        return SkillAtlasCell{((skillType - AT_SKILL_ALICE_SLEEP + 4) % 8) * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_ALICE_BERSERKER)
    {
        return SkillAtlasCell{10 * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType >= AT_SKILL_ALICE_WEAKNESS && skillType <= AT_SKILL_ALICE_ENERVATION)
    {
        return SkillAtlasCell{(skillType - AT_SKILL_ALICE_WEAKNESS + 8) * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType >= AT_SKILL_SUMMON_EXPLOSION && skillType <= AT_SKILL_SUMMON_REQUIEM)
    {
        return SkillAtlasCell{((skillType - AT_SKILL_SUMMON_EXPLOSION + 6) % 8) * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_SUMMON_POLLUTION)
    {
        return SkillAtlasCell{11 * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    return std::nullopt;
}

std::optional<SkillAtlasCell> FindSpecialClassSkillCell(
    ActionSkillType skillType, float width, float height, bool& unavailable)
{
    if (skillType == AT_SKILL_STRIKE_OF_DESTRUCTION)
    {
        return SkillAtlasCell{7 * width / kSkillAtlasSize,
                2 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_CHAOTIC_DISEIER)
    {
        return SkillAtlasCell{3 * width / kSkillAtlasSize,
                8 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_RECOVER)
    {
        return SkillAtlasCell{9 * width / kSkillAtlasSize,
                2 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_MULTI_SHOT)
    {
        if (gCharacterManager.GetEquipedBowType_Skill() == BOWTYPE_NONE)
        {
            unavailable = true;
        }

        return SkillAtlasCell{0 * width / kSkillAtlasSize,
                8 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_FLAME_STRIKE)
    {
        int leftWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
        int rightWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;

        const bool rightIsStaff = rightWeaponType >= ITEM_STAFF && rightWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        const bool leftIsStaff = leftWeaponType >= ITEM_STAFF && leftWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        if (rightWeaponType == -1 || rightIsStaff || leftIsStaff)
        {
            unavailable = true;
        }

        return SkillAtlasCell{1 * width / kSkillAtlasSize,
                8 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_GIGANTIC_STORM)
    {
        return SkillAtlasCell{2 * width / kSkillAtlasSize,
                8 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_LIGHTNING_SHOCK)
    {
        return SkillAtlasCell{2 * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_EXPANSION_OF_WIZARDRY)
    {
        return SkillAtlasCell{8 * width / kSkillAtlasSize,
                2 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    return std::nullopt;
}

SkillAtlasCell FindStandardSkillCell(
    ActionSkillType skillType, BYTE skillUseType, int iconIndex, float width, float height)
{
    if (skillUseType == 4)
    {
        return {(width / kSkillAtlasSize) * (iconIndex % 12),
                (height / kSkillAtlasSize) * ((iconIndex / 12) + 4), SEASON3B::KOS_SKILL2};
    }
    if (skillType >= AT_SKILL_KILLING_BLOW)
    {
        return {((skillType - AT_SKILL_KILLING_BLOW) % 12) * width / kSkillAtlasSize,
                ((skillType - AT_SKILL_KILLING_BLOW) / 12) * height / kSkillAtlasSize, SEASON3B::KOS_SKILL3};
    }
    if (skillType >= AT_SKILL_SPIRAL_SLASH)
    {
        return {((skillType - AT_SKILL_SPIRAL_SLASH) % 8) * width / kSkillAtlasSize,
                ((skillType - AT_SKILL_SPIRAL_SLASH) / 8) * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    const auto cell = skillType - 1;
    return {(cell % 8) * width / kSkillAtlasSize, (cell / 8) * height / kSkillAtlasSize, SEASON3B::KOS_SKILL1};
}

SkillAtlasCell ResolveSkillAtlasCell(
    ActionSkillType skillType, BYTE skillUseType, int iconIndex, float width, float height, bool& unavailable)
{
    if (!g_csItemOption.IsNonWeaponSkillOrIsSkillEquipped(skillType))
        unavailable = true;

    if (const auto creature = FindCreatureSkillCell(skillType, width, height))
        return *creature;
    if (const auto special = FindSpecialClassSkillCell(skillType, width, height, unavailable))
        return *special;
    return FindStandardSkillCell(skillType, skillUseType, iconIndex, width, height);
}
}

void SEASON3B::CNewUISkillList::DrawSkillAtlasIcon(
    ActionSkillType skillType, int iconIndex, int atlasKind, float u, float v, float x, float y,
    float width, float height, bool unavailable)
{
    const SkillAtlasCell atlas{u, v, atlasKind};
    int texture = 0;
    switch (atlas.kind)
    {
        case KOS_COMMAND: {
            texture = IMAGE_COMMAND;
        }
        break;
        case KOS_SKILL1: {
            texture = IMAGE_SKILL1;
        }
        break;
        case KOS_SKILL2: {
            texture = IMAGE_SKILL2;
        }
        break;
        case KOS_SKILL3: {
            texture = IMAGE_SKILL3;
        }
        break;
    }

    const float drawX = HudX(x);
    const float drawY = HudY(y);
    const float drawW = HudW(width);
    const float drawH = HudH(height);

    if (skillType >= AT_SKILL_MASTER_BEGIN)
    {
        constexpr float atlasSize = 512.f;
        constexpr float iconWidth = 20.f / atlasSize;
        constexpr float iconHeight = 28.f / atlasSize;
        constexpr int iconsPerRow = 25;
        const int masterTexture = BITMAP_INTERFACE_MASTER_BEGIN + (unavailable ? 3 : 2);
        const float iconU = iconWidth * (iconIndex % iconsPerRow);
        const float iconV = iconHeight * (iconIndex / iconsPerRow);
        RenderImage(masterTexture, drawX, drawY, drawW, drawH, iconU, iconV, iconWidth, iconHeight);
        return;
    }

    if (unavailable == true)
    {
        texture += 6;
    }

    if (texture != 0)
        RenderBitmap(texture, drawX, drawY, drawW, drawH, atlas.u, atlas.v,
                     width / kSkillAtlasSize, height / kSkillAtlasSize);
}

void SEASON3B::CNewUISkillList::DrawSkillHotKeyLabel(int skillIndex, float x, float y)
{
    int hotKeyNumber = -1;
    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == skillIndex)
        {
            hotKeyNumber = i;
            break;
        }
    }

    if (hotKeyNumber != -1)
    {
        glColor3f(1.f, 0.9f, 0.8f);
        RenderHudNumber(x + 20.f, y + 20.f, hotKeyNumber);
        glColor3f(1.f, 1.f, 1.f);
    }
}


void SEASON3B::CNewUISkillList::RenderSkillIcon(int skillIndex, float x, float y, float width, float height)
{
    ActionSkillType skillType = AT_SKILL_UNDEFINED;
    if (skillIndex >= AT_PET_COMMAND_DEFAULT && skillIndex < AT_PET_COMMAND_END)
    {
        skillType = static_cast<ActionSkillType>(skillIndex);
    }
    else if (skillIndex >= 0 && skillIndex < MAX_MAGIC)
    {
        skillType = CharacterAttribute->Skill[skillIndex];
    }

    if (skillType <= 0 || skillType >= MAX_SKILLS)
    {
        return;
    }

    const BYTE skillUseType = SkillAttribute[skillType].SkillUseType;
    const int iconIndex = SkillAttribute[skillType].Magic_Icon;
    bool unavailable = false;
    CheckSkillAttributeAndMountRestrictions(skillType, skillUseType, unavailable);
    CheckPartyAndPetRestrictions(skillType, unavailable);
    CheckWeaponAndAttributeRestrictions(skillType, unavailable);
    CheckCastleRestrictions(skillType, unavailable);
    CheckRageFighterRestrictions(skillType, unavailable);

    const auto atlas = ResolveSkillAtlasCell(skillType, skillUseType, iconIndex, width, height, unavailable);
    DrawSkillAtlasIcon(skillType, iconIndex, atlas.kind, atlas.u, atlas.v, x, y, width, height, unavailable);
    DrawSkillHotKeyLabel(skillIndex, x, y);

    if ((skillType == AT_SKILL_CHAIN_DRIVE || skillType == AT_SKILL_CHAIN_DRIVE_STR ||
         skillType == AT_SKILL_DRAGON_KICK || skillType == AT_SKILL_DRAGON_ROAR ||
         skillType == AT_SKILL_DRAGON_ROAR_STR) &&
        (unavailable))
        return;

    if ((skillType != AT_SKILL_INFINITY_ARROW) && (skillType != AT_SKILL_INFINITY_ARROW_STR) &&
        (skillType != AT_SKILL_EXPANSION_OF_WIZARDRY) && (skillType != AT_SKILL_EXPANSION_OF_WIZARDRY_STR) &&
        (skillType != AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY))
    {
        const float drawX = HudX(x);
        const float drawY = HudY(y);
        const float drawW = HudW(width);
        const float drawH = HudH(height);
        RenderSkillDelay(skillIndex, drawX, drawY, drawW, drawH);
    }
}

void SEASON3B::CNewUISkillList::RenderSkillDelay(int iIndex, float x, float y, float width, float height)
{
    int iSkillDelay = CharacterAttribute->SkillDelay[iIndex];
    if (iSkillDelay > 0)
    {
        int iSkillType = CharacterAttribute->Skill[iIndex];

        if (iSkillType == AT_SKILL_PLASMA_STORM_FENRIR)
        {
            if (!CheckAttack())
            {
                return;
            }
        }

        int iSkillMaxDelay = Network::SoloSheet::Delay(iSkillType, SkillAttribute[iSkillType].Delay);

        auto fPersent = (float)(iSkillDelay / (float)iSkillMaxDelay);

        EnableAlphaTest();
        glColor4f(1.f, 0.5f, 0.5f, 0.5f);
        float fdeltaH = height * fPersent;
        RenderColor(x, y + height - fdeltaH, width, fdeltaH);
        EndRenderColor();
    }
}

bool SEASON3B::CNewUISkillList::IsSkillListUp()
{
    return m_bHotKeySkillListUp;
}

bool SEASON3B::CNewUISkillList::IsSelectionOpen() const
{
    return m_bSkillList;
}

void SEASON3B::CNewUISkillList::ResetMouseLButton()
{
    MouseLButton     = false;
    MouseLButtonPop  = false;
    MouseLButtonPush = false;
}

void SEASON3B::CNewUISkillList::UI2DEffectCallback(LPVOID pClass, DWORD dwParamA, DWORD dwParamB)
{
    if (pClass)
    {
        auto* pSkillList = (CNewUISkillList*)(pClass);
        pSkillList->RenderSkillInfo();
    }
}

void SEASON3B::CNewUIMainFrameWindow::SetPreExp_Wide(__int64 dwPreExp)
{
    m_loPreExp = dwPreExp;
}

void SEASON3B::CNewUIMainFrameWindow::SetGetExp_Wide(__int64 dwGetExp)
{
    m_loGetExp = dwGetExp;

    if (m_loGetExp > 0)
    {
        m_bExpEffect      = true;
        m_dwExpEffectTime = timeGetTime();
    }
}

void SEASON3B::CNewUIMainFrameWindow::SetPreExp(__int64 dwPreExp)
{
    m_dwPreExp = dwPreExp;
}

void SEASON3B::CNewUIMainFrameWindow::SetGetExp(__int64 dwGetExp)
{
    m_dwGetExp = dwGetExp;

    if (m_dwGetExp > 0)
    {
        m_bExpEffect      = true;
        m_dwExpEffectTime = timeGetTime();
    }
}

namespace
{
enum class HudButtonSelection { Closed, Open };

void RegisterMenuButtonFrames(SEASON3B::CNewUIButton& button, int texture, HudButtonSelection selection)
{
    const int upFrame = selection == HudButtonSelection::Open ? 2 : 0;
    const int hoverFrame = upFrame + 1;
    constexpr int pressedFrame = 2;
    button.UnRegisterButtonState();
    button.RegisterButtonState(SEASON3B::BUTTON_STATE_UP, texture, upFrame);
    button.RegisterButtonState(SEASON3B::BUTTON_STATE_OVER, texture, hoverFrame);
    button.RegisterButtonState(SEASON3B::BUTTON_STATE_DOWN, texture, pressedFrame);
    button.ChangeImgIndex(texture, upFrame);
}
}

void SEASON3B::CNewUIMainFrameWindow::SetBtnState(int button, bool stateDown)
{
    const auto selection = stateDown ? HudButtonSelection::Open : HudButtonSelection::Closed;
    switch (button)
    {
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
        case MAINFRAME_BTN_PARTCHARGE:
            RegisterMenuButtonFrames(m_BtnCShop, IMAGE_MENU_BTN_CSHOP, selection);
            break;
#endif
        case MAINFRAME_BTN_CHAINFO:
            RegisterMenuButtonFrames(m_BtnChaInfo, IMAGE_MENU_BTN_CHAINFO, selection);
            break;
        case MAINFRAME_BTN_MYINVEN:
            RegisterMenuButtonFrames(m_BtnMyInven, IMAGE_MENU_BTN_MYINVEN, selection);
            break;
        case MAINFRAME_BTN_FRIEND:
            RegisterMenuButtonFrames(m_BtnFriend, IMAGE_MENU_BTN_FRIEND, selection);
            break;
        case MAINFRAME_BTN_WINDOW:
            RegisterMenuButtonFrames(m_BtnWindow, IMAGE_MENU_BTN_WINDOW, selection);
            break;
    }
}
