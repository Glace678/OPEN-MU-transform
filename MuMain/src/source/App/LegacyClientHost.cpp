// Single composition root for desktop and mobile (all enter WinMain). Domain data stays in its owner.
#include "stdafx.h"
#include "App/LegacyClientHost.h"
#include "Core/Input/FrameKeyInput.h"
#include "Core/Input/ImeHost.h"
#include "Core/Time/Timer.h"
#include "Core/Utilities/Log/DiagnosticHost.h"
#include "Engine/Object/ZzzInterface.h"
#include "Render/RHI/GraphicsDiagnostics.h"
#include "Scenes/DiagnosticCommands.h"
#include "UI/Legacy/UIControls.h"
#ifdef _EDITOR
#include "../MuEditor/UI/Console/MuEditorConsoleUI.h"
#endif

extern int g_iChatInputType;
extern CTimer* g_pTimer;

namespace
{
static_assert(Input::IME::RememberConversion == IME_CONVERSIONMODE);
static_assert(Input::IME::RememberSentence == IME_SENTENCEMODE);

Input::IME::WindowState ReadImeWindow()
{
    return {g_hWnd, WindowWidth, WindowHeight, REFERENCE_WIDTH, REFERENCE_HEIGHT, g_iChatInputType == 1};
}

void DrawImeStatus(DWORD sentence, DWORD savedSentence)
{
    wchar_t text[100]{};
    g_pRenderText->SetTextColor(255, 230, 210, 255);
    g_pRenderText->SetBgColor(0);
    g_pRenderText->RenderText(100, 100, L"ENGLISH");
    mu_swprintf(text, L"Sentence Mode = %d", sentence);
    g_pRenderText->RenderText(100, 110, text);
    mu_swprintf(text, L"Old Sentence Mode = %d", savedSentence);
    g_pRenderText->RenderText(100, 120, text);
    mu_swprintf(text, L"LockInputStatus=%d", LockInputStatus);
    g_pRenderText->RenderText(100, 130, text);
}
}

App::InputDiagnostics::Binding::Binding()
{
    Core::Input::FrameKeySource() = {SEASON3B::IsPress, SEASON3B::IsRelease, SEASON3B::IsNone, SEASON3B::IsRepeat,
                                     [] { return g_pTimer->GetAbsTime(); }};
    Input::IME::RegisterHost({ReadImeWindow, DrawImeStatus});
    auto& diagnostics = Core::Diagnostics::CurrentHost();
    diagnostics.graphics = Render::Diagnostics::WriteGraphics;
    diagnostics.command = Scenes::Diagnostics::HandleCommand;
    diagnostics.toggleShortcut = [] { return SEASON3B::IsPress(VK_SHIFT) && PressKey(VK_F7); };
#ifdef _EDITOR
    diagnostics.editorLine = [](const char* line) { g_MuEditorConsoleUI.LogGame(line); };
#endif
}

void App::InputDiagnostics::Unbind()
{
    Core::Input::FrameKeySource() = {};
    Input::IME::RegisterHost({});
    Core::Diagnostics::CurrentHost() = {};
}
