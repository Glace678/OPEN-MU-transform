// NewUIHelpWindow.cpp: implementation of the CNewUIHelpWindow class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "UI/NewUI/Dialogs/NewUIHelpWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInventory.h"
#include "Audio/DSPlaySound.h"
#include "Core/Haptics/Haptics.h"
#include "Core/Input/GamepadService.h"
#include "I18N/All.h"
#include "Data/GameConfig/GameConfig.h"

#include <SDL3/SDL.h>

#include <array>
#include <cwchar>
#include "Core/Text/TextLineWrap.h"
#include "Core/Platform/GameTextDC.h"
#include "UI/NewUI/Options/OptionsSkin.h"
#include "UI/NewUI/Dialogs/HelpPanelLayout.h"

using namespace SEASON3B;

namespace
{
constexpr int FirstHelpPage = 0;

// Page order: reference pages 0..3, then the onboarding sequence:
// welcome, keyboard/mouse, touch, gamepad, and a closing page.
constexpr int TutorialWelcomePage = 4;
constexpr int TutorialDesktopPage = 5;
constexpr int TutorialTouchPage   = 6;
constexpr int TutorialGamepadPage = 7;
constexpr int TutorialFinishPage  = 8;
constexpr int LastHelpPage        = TutorialFinishPage;

void PublishHelpHaptic(Core::Haptics::HapticEvent event)
{
    Core::Input::GamepadService::Instance().PublishHaptic(event, static_cast<double>(SDL_GetTicks()));
}
}

SEASON3B::CNewUIHelpWindow::CNewUIHelpWindow() : m_iIndex(0), m_isOnboarding(false)
{
    m_pNewUIMng = NULL;
    m_Pos.x     = 0;
    m_Pos.y     = 0;
}

SEASON3B::CNewUIHelpWindow::~CNewUIHelpWindow()
{
    Release();
}

bool SEASON3B::CNewUIHelpWindow::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_HELP, this);

    SetPos(x, y);

    Show(false);

    return true;
}

void SEASON3B::CNewUIHelpWindow::Release()
{
    if (m_pNewUIMng)
    {
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void SEASON3B::CNewUIHelpWindow::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;
}

bool SEASON3B::CNewUIHelpWindow::UpdateMouseEvent()
{
    return true;
}

bool SEASON3B::CNewUIHelpWindow::UpdateKeyEvent()
{
    if (!g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_HELP))
        return true;

    if (HandleGamepadInput())
        return false;

    if (IsPress(VK_F1) || IsPress(VK_NEXT))
    {
        NextPage();
        return false;
    }

    if (IsPress(VK_PRIOR))
    {
        PreviousPage();
        return false;
    }

    if (IsPress(VK_ESCAPE))
    {
        Close();
        return false;
    }

    return true;
}

bool SEASON3B::CNewUIHelpWindow::Update()
{
    return true;
}

bool SEASON3B::CNewUIHelpWindow::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    if (m_iIndex >= TutorialWelcomePage)
        RenderTutorialPage();
    else
        RenderReferencePage();

    DisableAlphaBlend();
    return true;
}

float SEASON3B::CNewUIHelpWindow::GetLayerDepth()
{
    return 8.3f;
}

float SEASON3B::CNewUIHelpWindow::GetKeyEventOrder()
{
    return 10.f;
}

void SEASON3B::CNewUIHelpWindow::OpenningProcess()
{
    // Manual Help always opens at the reference index and never marks onboarding.
    m_isOnboarding = false;
    m_iIndex       = 0;
}

void SEASON3B::CNewUIHelpWindow::ClosingProcess() {}

void SEASON3B::CNewUIHelpWindow::StartTutorial()
{
    m_isOnboarding = true;
    m_iIndex       = TutorialWelcomePage;
}

void SEASON3B::CNewUIHelpWindow::AutoUpdateIndex()
{
    NextPage();
}

void SEASON3B::CNewUIHelpWindow::NextPage()
{
    if (!g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_HELP))
        return;

    if (m_iIndex >= LastHelpPage)
    {
        Close();
        return;
    }

    ++m_iIndex;
    PlayBuffer(SOUND_CLICK01);
    PublishHelpHaptic(Core::Haptics::HapticEvent::FocusMoved);
}

void SEASON3B::CNewUIHelpWindow::PreviousPage()
{
    if (!g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_HELP))
        return;

    if (m_iIndex <= FirstHelpPage)
        return;

    --m_iIndex;
    PlayBuffer(SOUND_CLICK01);
    PublishHelpHaptic(Core::Haptics::HapticEvent::FocusMoved);
}

void SEASON3B::CNewUIHelpWindow::Close()
{
    g_pNewUISystem->Hide(SEASON3B::INTERFACE_HELP);
    PlayBuffer(SOUND_CLICK01);

    if (m_isOnboarding)
    {
        // Finishing (or skipping) the first-launch onboarding records it so it
        // does not show again. Players can reopen the pages manually via Help.
        m_isOnboarding = false;
        GameConfig::GetInstance().SetTutorialCompleted(true);
        PublishHelpHaptic(Core::Haptics::HapticEvent::Confirmed);
    }
    else
    {
        PublishHelpHaptic(Core::Haptics::HapticEvent::Cancelled);
    }
}

bool SEASON3B::CNewUIHelpWindow::HandleGamepadInput()
{
    const auto& frame  = Core::Input::GamepadService::Instance().LastFrameState();
    const auto  action = [&frame](Core::Input::InputAction inputAction) -> const Core::Input::InputActionState& {
        return frame.actions[static_cast<std::size_t>(inputAction)];
    };

    if (action(Core::Input::InputAction::Cancel).pressed)
    {
        Close();
        return true;
    }
    if (action(Core::Input::InputAction::PreviousPage).pressed)
    {
        PreviousPage();
        return true;
    }
    if (action(Core::Input::InputAction::NextPage).pressed || action(Core::Input::InputAction::Confirm).pressed)
    {
        NextPage();
        return true;
    }
    return false;
}

namespace
{
using UI::Options::Rect;
namespace Skin = UI::Options::Skin;
using namespace UI::Help;
constexpr int HelpWidth = Width, HelpTop = Top;
void          HelpFrame(int height, const wchar_t* title, int page)
{
    Skin::frame({Left, HelpTop, HelpWidth, height});
    Skin::text({Left + 12, HelpTop + 5, HelpWidth - 62, 22}, title, Skin::Gold, false, true);
    wchar_t num[24]{};
    std::swprintf(num, std::size(num), L"%d / %d", page + 1, LastHelpPage + 1);
    Skin::text({Left + HelpWidth - 50, HelpTop + 5, 38, 22}, num, Skin::Muted, true);
    Skin::fill({Left + 10, HelpTop + 29, HelpWidth - 20, 1}, Skin::Edge);
}
const wchar_t* HotkeyLine(int index)
{
    if (index < 4)
        return I18N::Game::Lookup(121 + index);
    const wchar_t* extra[] = {I18N::Game::F8ToggleMonsterHPBar,    I18N::Game::F9Toggle3DCamera,
                              I18N::Game::F10LockUnlockCameraZoom, I18N::Game::F11ResetCameraView,
                              I18N::Game::HomeToggleMUHelper,      I18N::Game::JToggleChatCommands};
    if (index < 10)
        return extra[index - 4];
    return I18N::Game::Lookup(125 + index - 10);
}
const wchar_t* FunctionPart(const wchar_t* line)
{
    const wchar_t* split = std::wcspbrk(line, L":：");
    if (!split)
        split = std::wcsstr(line, L" - ");
    if (!split)
        return line;
    do
    {
        ++split;
    } while (*split == L' ' || *split == L'-');
    return split;
}
}
void SEASON3B::CNewUIHelpWindow::RenderReferencePage()
{
    const wchar_t*       titles[] = {I18N::Game::KeyFunction, I18N::Game::ChattingInstructions, I18N::Game::AMPM,
                                     I18N::Game::ChaosCastleDevilSSquare};
    constexpr std::array counts{25, 16, 24, 18};
    constexpr std::array first{121, 141, 2422, 2447};
    const int            count = counts[m_iIndex], rows = (count + 1) / 2;
    HelpFrame(referenceHeight(count), titles[m_iIndex], m_iIndex);
    constexpr const wchar_t* keys[] = {
        L"F1",    L"F2",       L"F3",  L"F4",    L"F8",       L"F9",         L"F10",         L"F11", L"Home",
        L"J",     L"Enter",    L"C",   L"I / V", L"P",        L"G",          L"Q",           L"W",   L"E",
        L"Shift", L"Ctrl+Num", L"Num", L"Alt",   L"Alt+Item", L"Ctrl+Click", L"Print Screen"};
    for (int i = 0; i < count; ++i)
    {
        Rect r = entry(i, count);
        if (i % rows % 2 == 0)
            Skin::fill(r, Skin::Row);
        if (m_iIndex == 0)
        {
            Skin::text({r.x + 2, r.y, 43, r.h}, keys[i], Skin::Gold);
            Skin::text({r.x + 48, r.y, r.w - 50, r.h}, FunctionPart(HotkeyLine(i)));
        }
        else
        {
            Skin::text(r.inset(1), I18N::Game::Lookup(first[m_iIndex] + i));
        }
    }
}
void SEASON3B::CNewUIHelpWindow::RenderTutorialPage()
{
    // Re-wrap the actual localized strings when the page, font metrics or locale changes.
    // Unlike the old global 100-code-unit scratch rows, this never truncates tutorial prose.
    const wchar_t* body = nullptr;
    const wchar_t* more = nullptr;
    switch (m_iIndex)
    {
        case TutorialWelcomePage:
            body = I18N::Game::TutorialWelcome;
            break;
        case TutorialDesktopPage:
            body = I18N::Game::TutorialDesktopControls;
            more = I18N::Game::TutorialKeyboardControls;
            break;
        case TutorialTouchPage:
            body = I18N::Game::TutorialTouchControls;
            more = I18N::Game::TutorialTouchGestures;
            break;
        case TutorialGamepadPage:
            body = I18N::Game::TutorialGamepadControls;
            more = I18N::Game::TutorialGamepadSettings;
            break;
        default:
            body = I18N::Game::TutorialFinish;
            break;
    }
    g_pRenderText->SetFont(g_hFont);
    const int widthPixels = static_cast<int>((HelpWidth - 28) * g_fScreenRate_x);
    if (m_cachedBody != body || m_cachedFont != g_hFont || m_cachedWidth != widthPixels)
    {
        std::wstring content = body;
        if (more)
        {
            content += L"\n";
            content += more;
        }
        content += L"\n";
        content += I18N::Game::TutorialPaging;
        m_tutorialLines = WrapTextToWidth(content, widthPixels, [](const wchar_t* text, size_t n) {
            SIZE extent{};
            MuGameTextExtent(g_pRenderText->GetFontDC(), text, static_cast<int>(n), &extent);
            return static_cast<int>(extent.cx);
        });
        m_cachedBody    = body;
        m_cachedFont    = g_hFont;
        m_cachedWidth   = widthPixels;
    }
    HelpFrame(42 + static_cast<int>(m_tutorialLines.size()) * RowPitch, I18N::Game::TutorialTitle, m_iIndex);
    int y = HelpTop + 34;
    for (const auto& line : m_tutorialLines)
    {
        Skin::text({Left + 14, y, HelpWidth - 28, RowPitch - 1}, line.c_str());
        y += RowPitch;
    }
}
