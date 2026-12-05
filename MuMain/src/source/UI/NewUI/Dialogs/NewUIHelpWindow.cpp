// 组织 F1 参考卡、引导页与键鼠/手柄翻页。
// UpdateMouseEvent 和 Render 共享同一参考框再做屏幕换算。
// 参考卡按固定条数，引导页按实际字体与页面宽度换行。
// 手动打开帮助页不应标记新手引导已经完成。
// 旧段落缓存只有在内容、字体版本或设备宽度改变时失效。
#include "stdafx.h"
#include "Core/Platform/BundledFonts.h"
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
constexpr int tutorialChromeHeightPx = 42;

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

namespace
{
UI::Options::Rect HelpAt(UI::Options::Rect r)
{
    return UI::Options::ScreenRect(r, 0, 0,
                                   UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y));
}
}

bool SEASON3B::CNewUIHelpWindow::UpdateMouseEvent()
{
    using namespace UI::Help;
    const bool referencePage = m_iIndex < TutorialWelcomePage;
    const int width = referencePage ? Width : TutorialWidth;
    const int tutorialHeightPx = tutorialChromeHeightPx + static_cast<int>(m_tutorialLines.size()) * RowPitch;
    const int height = referencePage ? referenceHeight(entriesOnCard(m_iIndex, m_card)) : tutorialHeightPx;
    UI::Options::Rect frame{(640 - width) / 2, Top, width, height};
    if (!IsVisible() || !HelpAt(frame).contains(MouseX, MouseY))
        return true;
    if (MouseWheel)
    {
        const int wheel = MouseWheel;
        MouseWheel      = 0;
        if (wheel > 0)
            PreviousPage();
        else
            NextPage();
        return false;
    }
    if (IsPress(VK_LBUTTON))
    {
        if (HelpAt(arrow(false, width)).contains(MouseX, MouseY))
            PreviousPage();
        else if (HelpAt(arrow(true, width)).contains(MouseX, MouseY))
            NextPage();
    }
    return false;
}

bool SEASON3B::CNewUIHelpWindow::UpdateKeyEvent()
{
    if (!IsVisible())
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
    m_card         = 0;
    m_iIndex       = 0;
}

void SEASON3B::CNewUIHelpWindow::ClosingProcess() {}

void SEASON3B::CNewUIHelpWindow::StartTutorial()
{
    m_isOnboarding = true;
    m_card         = 0;
    m_iIndex       = TutorialWelcomePage;
}

void SEASON3B::CNewUIHelpWindow::AutoUpdateIndex()
{
    NextPage();
}

void SEASON3B::CNewUIHelpWindow::NextPage()
{
    if (!IsVisible())
        return;

    if (m_iIndex >= LastHelpPage)
    {
        Close();
        return;
    }

    if (m_iIndex < TutorialWelcomePage && m_card + 1 < UI::Help::cardCount(m_iIndex))
        ++m_card;
    else
    {
        ++m_iIndex;
        m_card = 0;
    }
    PlayBuffer(SOUND_CLICK01);
    PublishHelpHaptic(Core::Haptics::HapticEvent::FocusMoved);
}

void SEASON3B::CNewUIHelpWindow::PreviousPage()
{
    if (!IsVisible())
        return;

    if (m_card > 0)
        --m_card;
    else
    {
        if (m_iIndex <= FirstHelpPage)
            return;
        --m_iIndex;
        m_card = m_iIndex < TutorialWelcomePage ? UI::Help::cardCount(m_iIndex) - 1 : 0;
    }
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
constexpr int HelpTop = Top;
void          HelpFrame(int width, int height, const wchar_t* title, int card, int pages)
{
    const int left = (640 - width) / 2;
    Skin::frame(HelpAt({left, Top, width, height}));
    Skin::text(HelpAt({left + 10, Top + 5, width - 104, 22}), title, Skin::Gold, false, true);
    wchar_t num[24]{};
    std::swprintf(num, std::size(num), L"%d / %d", card + 1, pages);
    Skin::text(HelpAt({left + width - 66, Top + 5, 39, 20}), num, Skin::Muted, true);
    Skin::button(HelpAt(arrow(false, width)), L"\u2039");
    Skin::button(HelpAt(arrow(true, width)), L"\u203A");
    Skin::fill(HelpAt({left + 10, Top + 29, width - 20, 1}), Skin::Edge);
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
std::wstring KeyPart(int item, const wchar_t* line, const wchar_t* fallback)
{
    if (item != 19 && item != 22 && item != 23)
        return fallback;
    const wchar_t* split = std::wcspbrk(line, L":：");
    if (!split)
        split = std::wcsstr(line, L" - ");
    if (!split || split == line)
        return fallback;
    const wchar_t* end = split;
    while (end > line && (end[-1] == L' ' || end[-1] == L'\t'))
        --end;
    return end > line ? std::wstring(line, end) : std::wstring(fallback);
}
}
void SEASON3B::CNewUIHelpWindow::RenderReferencePage()
{
    const wchar_t* titles[] = {I18N::Game::KeyFunction, I18N::Game::ChattingInstructions, I18N::Game::AMPM,
                               I18N::Game::ChaosCastleDevilSSquare};

    constexpr std::array first{121, 141, 2422, 2447};
    const int            count = entriesOnCard(m_iIndex, m_card), rows = (count + 1) / 2;
    HelpFrame(Width, referenceHeight(count), titles[m_iIndex], m_card, cardCount(m_iIndex));
    constexpr const wchar_t* keys[] = {
        L"F1",    L"F2",       L"F3",  L"F4",    L"F8",       L"F9",         L"F10",         L"F11", L"Home",
        L"J",     L"Enter",    L"C",   L"I / V", L"P",        L"G",          L"Q",           L"W",   L"E",
        L"Shift", L"Ctrl+Num", L"Num", L"Alt",   L"Alt+Item", L"Ctrl+Click", L"Print Screen"};
    for (int i = 0; i < count; ++i)
    {
        const int item = m_card * EntriesPerCard + i;
        Rect      r    = entry(i, count);
        if (i % rows % 2 == 0)
            Skin::fill(HelpAt(r), Skin::Row);
        if (m_iIndex == 0)
        {
            const wchar_t* line = HotkeyLine(item);
            const auto     key  = KeyPart(item, line, keys[item]);
            Skin::text(HelpAt({r.x + 2, r.y, 44, r.h}), key.c_str(), Skin::Gold);
            Skin::text(HelpAt({r.x + 48, r.y, r.w - 50, r.h}), FunctionPart(line));
        }
        else
        {
            Skin::text(HelpAt(r.inset(1)), I18N::Game::Lookup(first[m_iIndex] + item));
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
    constexpr int HelpWidth    = TutorialWidth;
    constexpr int tutorialLeft = (640 - HelpWidth) / 2;
    const auto textBounds = HelpAt({tutorialLeft + 14, 0, HelpWidth - 28, 1});
    const int widthPixels = static_cast<int>(textBounds.w * g_fScreenRate_x);
    if (m_cachedBody != body || m_fontRevision != mu::pixel::Revision() || m_cachedWidth != widthPixels)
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
        m_fontRevision = mu::pixel::Revision();
        m_cachedWidth   = widthPixels;
    }
    const int frameHeightPx = tutorialChromeHeightPx + static_cast<int>(m_tutorialLines.size()) * RowPitch;
    HelpFrame(HelpWidth, frameHeightPx, I18N::Game::TutorialTitle, m_iIndex, LastHelpPage + 1);
    int y = HelpTop + 34;
    for (const auto& line : m_tutorialLines)
    {
        Skin::text(HelpAt({tutorialLeft + 14, y, HelpWidth - 28, RowPitch - 1}), line.c_str());
        y += RowPitch;
    }
}
