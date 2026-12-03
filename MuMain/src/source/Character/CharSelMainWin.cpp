//*****************************************************************************
// File: CharSelMainWin.cpp
//*****************************************************************************

#include "stdafx.h"
#include "CharSelMainWin.h"
#include "CharacterFooterLayout.h"
#include "Core/Input/Input.h"
#include "UI/Legacy/UIMng.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Guild/UIGuildInfo.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Network/Server/ServerListManager.h"
#include "I18N/All.h"

#include <algorithm>
#include <utility>

#include "Scenes/SceneCommon.h"

namespace
{
constexpr int kCharacterSlotCount       = 5;
constexpr int kAccountBlockMsgX         = 320;
constexpr int kAccountBlockPrimaryY     = 330;
constexpr int kAccountBlockSecondaryY   = 348;
constexpr int kWindowAlpha              = 143;
using UI::CharacterSelection::kButtonSourceWidth;
using UI::CharacterSelection::kButtonSourceHeight;
using UI::CharacterSelection::kDecoSourceWidth;
using UI::CharacterSelection::kDecoSourceHeight;

void PlaceFooterSprite(CSprite& sprite, const UI::CharacterSelection::FooterRect& rect)
{
    // CSprite's device-pixel setters drive both the rendered quad and PtInSprite;
    // they do not change the source frame dimensions / texture coordinates.
    sprite.SetSize(rect.width, rect.height);
    sprite.SetPosition(rect.x, rect.y);
}

// Scene was authored at 800x600; map to the 640x480 art canvas.
constexpr float kCanvasS = (float)REFERENCE_WIDTH / 800.0f;

template <typename Predicate> bool AnyCharacter(Predicate&& predicate)
{
    return std::any_of(CharactersClient, CharactersClient + kCharacterSlotCount, std::forward<Predicate>(predicate));
}

bool HasAccountBlockedCharacter()
{
    return AnyCharacter([](const CHARACTER& character) {
        return character.Object.Live != 0 && (character.CtlCode & CTLCODE_10ACCOUNT_BLOCKITEM);
    });
}

bool HasEmptyCharacterSlot()
{
    return AnyCharacter([](const CHARACTER& character) { return character.Object.Live == 0; });
}

bool HasLiveCharacter()
{
    return AnyCharacter([](const CHARACTER& character) { return character.Object.Live != 0; });
}

CHARACTER* GetSelectedCharacter()
{
    if (SelectedHero < 0 || SelectedHero >= kCharacterSlotCount)
        return nullptr;
    return &CharactersClient[SelectedHero];
}

void RenderAccountBlockMessage()
{
    g_pRenderText->SetTextColor(0, 0, 0, 255);
    g_pRenderText->SetBgColor(255, 255, 0, 128);
    const int msgX       = int(kAccountBlockMsgX * kCanvasS);
    const int primaryY   = int(kAccountBlockPrimaryY * kCanvasS);
    const int secondaryY = int(kAccountBlockSecondaryY * kCanvasS);
    g_pRenderText->RenderText(msgX, primaryY, I18N::Game::ThisAccountIsItemBlocked, 0, 0, RT3_WRITE_CENTER);
    g_pRenderText->RenderText(msgX, secondaryY, I18N::Game::PleaseCheckOnHttpMuonlineWebzenComSite, 0, 0,
                              RT3_WRITE_CENTER);
}
}

CCharSelMainWin::CCharSelMainWin() {}

CCharSelMainWin::~CCharSelMainWin() {}

void CCharSelMainWin::Create()
{
    const auto layout = UI::CharacterSelection::LayoutFooter(
        WindowWidth, WindowHeight, (std::min)(CSprite::ResolutionScaleX(), CSprite::ResolutionScaleY()));

    // Release old children before creating any new sprites. CWin keeps its
    // non-draggable hit rectangle in device space, exactly like the layout.
    CWin::Create(0, 0, -2);
    m_ptPos = {layout.bar.x, layout.bar.y};
    m_Size  = {layout.bar.width, layout.bar.height};

    m_asprBack[CSMW_SPR_DECO].Create(kDecoSourceWidth, kDecoSourceHeight, BITMAP_LOG_IN + 2);
    PlaceFooterSprite(m_asprBack[CSMW_SPR_DECO], layout.decoration);
    m_asprBack[CSMW_SPR_INFO].Create(1, 1);
    PlaceFooterSprite(m_asprBack[CSMW_SPR_INFO], layout.info);
    m_asprBack[CSMW_SPR_INFO].SetColor(0, 0, 0);
    m_asprBack[CSMW_SPR_INFO].SetAlpha(kWindowAlpha);

    // Texture frames retain their source dimensions; only the quad is resized.
    m_aBtn[CSMW_BTN_CREATE].Create(kButtonSourceWidth, kButtonSourceHeight, BITMAP_LOG_IN + 3, 4, 2, 1, 3);
    m_aBtn[CSMW_BTN_MENU].Create(kButtonSourceWidth, kButtonSourceHeight, BITMAP_LOG_IN + 4, 3, 2, 1);
    m_aBtn[CSMW_BTN_CONNECT].Create(kButtonSourceWidth, kButtonSourceHeight, BITMAP_LOG_IN + 5, 4, 2, 1, 3);
    m_aBtn[CSMW_BTN_DELETE].Create(kButtonSourceWidth, kButtonSourceHeight, BITMAP_LOG_IN + 6, 4, 2, 1, 3);

    for (int i = 0; i < CSMW_BTN_MAX; ++i)
    {
        PlaceFooterSprite(m_aBtn[i], layout.buttons[i]);
        CWin::RegisterButton(&m_aBtn[i]);
    }

    m_bAccountBlockItem = HasAccountBlockedCharacter();
}

void CCharSelMainWin::PreRelease()
{
    for (int i = 0; i < CSMW_SPR_MAX; ++i)
        m_asprBack[i].Release();
}

void CCharSelMainWin::Show(bool bShow)
{
    CWin::Show(bShow);

    for (auto& sprite : m_asprBack)
        sprite.Show(bShow);
    for (auto& button : m_aBtn)
        button.Show(bShow);
}

bool CCharSelMainWin::CursorInWin(int nArea)
{
    if (!CWin::m_bShow)
        return false;

    switch (nArea)
    {
        case WA_MOVE:
            return false;
    }

    return CWin::CursorInWin(nArea);
}

void CCharSelMainWin::UpdateDisplay()
{
    m_aBtn[CSMW_BTN_CREATE].SetEnable(HasEmptyCharacterSlot());

    const bool hasSelection = (SelectedHero > -1);
    m_aBtn[CSMW_BTN_CONNECT].SetEnable(hasSelection);
    m_aBtn[CSMW_BTN_DELETE].SetEnable(hasSelection);

    if (!HasLiveCharacter())
    {
        CUIMng& rUIMng = CUIMng::Instance();
        rUIMng.ShowWin(&rUIMng.m_CharMakeWin);
    }
}

void CCharSelMainWin::UpdateWhileActive(double dDeltaTick)
{
    CUIMng& uiManager = CUIMng::Instance();

    // The world selection is updated on mouse-down, while CButton commits on
    // mouse-up.  Synchronize here as well so Connect cannot remain disabled
    // for one frame when the selection and button event arrive in that order.
    if (SelectedHero < 0 && SelectedCharacter >= 0 && SelectedCharacter < kCharacterSlotCount)
    {
        SelectedHero = SelectedCharacter;
        m_aBtn[CSMW_BTN_CONNECT].SetEnable(true);
        m_aBtn[CSMW_BTN_DELETE].SetEnable(true);
    }

    if (m_aBtn[CSMW_BTN_CONNECT].IsClick())
    {
        ::StartGame();
    }
    else if (m_aBtn[CSMW_BTN_MENU].IsClick())
    {
        uiManager.ShowWin(&uiManager.m_SysMenuWin);
        uiManager.SetSysMenuWinShow(true);
    }
    else if (m_aBtn[CSMW_BTN_CREATE].IsClick())
    {
        uiManager.ShowWin(&uiManager.m_CharMakeWin);
    }
    else if (m_aBtn[CSMW_BTN_DELETE].IsClick())
    {
        DeleteCharacter();
    }
}

void CCharSelMainWin::RenderControls()
{
    for (auto& sprite : m_asprBack)
        sprite.Render();

    ::EnableAlphaTest();
    ::glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    g_pRenderText->SetFont(g_hFixFont);
    g_pRenderText->SetTextColor(CLRDW_WHITE);
    g_pRenderText->SetBgColor(0);

    if (m_bAccountBlockItem)
        RenderAccountBlockMessage();

    CWin::RenderButtons();
}

#if defined(MU_ENABLE_VIRTUAL_GAMEPAD_TESTS)
CCharSelMainWin::SpriteSnapshot CCharSelMainWin::DebugButtonSnapshot(int index) const
{
    if (index < 0 || index >= CSMW_BTN_MAX)
        return SpriteSnapshot{0, 0, 0, 0, 0.f, 0.f, 0.f};

    const CButton& button = m_aBtn[index];
    return SpriteSnapshot{button.GetXPos(),   button.GetYPos(),   button.GetWidth(),    button.GetHeight(),
                          button.GetScaleX(), button.GetScaleY(), button.GetScrHeight()};
}

CCharSelMainWin::SpriteSnapshot CCharSelMainWin::DebugBackSpriteSnapshot(int index) const
{
    if (index < 0 || index >= CSMW_SPR_MAX)
        return SpriteSnapshot{0, 0, 0, 0, 0.f, 0.f, 0.f};

    const CSprite& sprite = m_asprBack[index];
    return SpriteSnapshot{sprite.GetXPos(),   sprite.GetYPos(),   sprite.GetWidth(),    sprite.GetHeight(),
                          sprite.GetScaleX(), sprite.GetScaleY(), sprite.GetScrHeight()};
}
#endif

void CCharSelMainWin::DeleteCharacter()
{
    CHARACTER* selected = GetSelectedCharacter();
    if (selected == nullptr)
        return;

    CUIMng& uiManager = CUIMng::Instance();

    if (selected->GuildStatus != G_NONE)
    {
        uiManager.PopUpMsgWin(MESSAGE_DELETE_CHARACTER_GUILDWARNING);
    }
    else if (selected->CtlCode & (CTLCODE_02BLOCKITEM | CTLCODE_10ACCOUNT_BLOCKITEM))
    {
        uiManager.PopUpMsgWin(MESSAGE_DELETE_CHARACTER_ID_BLOCK);
    }
    else
    {
        uiManager.PopUpMsgWin(MESSAGE_DELETE_CHARACTER_CONFIRM);
    }
}
