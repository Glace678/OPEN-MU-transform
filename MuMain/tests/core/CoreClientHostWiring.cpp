// Exercise the production startup registration using real scene switches, input frames,
// a software GL context, the game's log writer and a temporary CTest working directory.
#include "stdafx.h"
#include "Core/Utilities/Log/DiagnosticHost.h"
#include "Core/Input/Input.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneManager.h"
#include <SDL3/SDL.h>
#include <fstream>
#include <iterator>

namespace
{
bool VerifyEffectSwitches(CmuConsoleDebug& console)
{
    struct Effect
    {
        const wchar_t* name;
        bool (*isDisabled)();
    };
    const Effect effects[] = {
        {L"sprites", IsSpritesDisabledDebug}, {L"particles", IsParticlesDisabledDebug},
        {L"skillmodels", IsSkillEffectModelsDisabledDebug}, {L"boids", IsBoidsDisabledDebug},
        {L"wingshadow", IsWingShadowDisabledDebug}, {L"joints", IsJointsDisabledDebug},
        {L"wingextralayers", IsWingExtraLayersDisabledDebug}
    };
    for (const auto& effect : effects)
    {
        const std::wstring prefix = std::wstring(L"$effects ") + effect.name;
        if (!console.CheckCommand(prefix + L" off") || !effect.isDisabled())
            return false;
        if (!console.CheckCommand(prefix + L" on") || effect.isDisabled())
            return false;
    }
    return true;
}

bool VerifyCommandAndInput()
{
    auto* console = CmuConsoleDebug::GetInstance();
    if (!VerifyEffectSwitches(*console))
        return false;
    if (!console->CheckCommand(L"$fps 59.5") || GetTargetFps() != 59.5)
        return false;
    if (!console->CheckCommand(L"$fps nan") || GetTargetFps() != 59.5)
        return false;
    SetMaxMessagePerCycle(85);
    if (!console->CheckCommand(L"$winmsg 97") || g_MaxMessagePerCycle != 97)
        return false;
    if (!console->CheckCommand(L"$winmsg 34junk") || g_MaxMessagePerCycle != 97)
        return false;
    if (console->CheckCommand(L"$effects sprites  on"))
        return false;
    auto* keys = SEASON3B::CNewKeyInput::GetInstance();
    g_bWndActive = true;
    keys->SetKeyState('A', SEASON3B::CNewKeyInput::KEY_PRESS);
    if (!CInput::Instance().IsKeyDown('A') || CInput::Instance().IsKeyHeldDown('A'))
        return false;
    keys->SetKeyState('A', SEASON3B::CNewKeyInput::KEY_REPEAT);
    return !CInput::Instance().IsKeyDown('A') && CInput::Instance().IsKeyHeldDown('A');
}

bool VerifyGraphicsLog()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
        return false;
    SDL_Window* window = SDL_CreateWindow("Core host contract", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
    bool result = false;
    if (context)
    {
        const auto* vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
        g_ErrorReport.Create(L"host-graphics.log");
        g_ErrorReport.WriteOpenGLInfo();
        g_ErrorReport.Destroy();
        std::ifstream log{"host-graphics.log", std::ios::binary};
        std::string text{std::istreambuf_iterator<char>{log}, {}};
        result = vendor && text.find(vendor) != text.npos &&
                 text.find("Caps.maxUniformBlockSize") != text.npos && text.find("GL context") != text.npos;
        SDL_GL_DestroyContext(context);
    }
    if (window)
        SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
}

int main()
{
    // The real unbound logger must be safe without GL or a host. Start each check with a fresh log.
    std::remove("host-graphics.log");
    const auto installed = Core::Diagnostics::CurrentHost();
    if (!installed.command || !installed.graphics)
        return 3;
    Core::Diagnostics::CurrentHost() = {};
    g_ErrorReport.WriteOpenGLInfo();
    if (CmuConsoleDebug::GetInstance()->CheckCommand(L"$effects particles off"))
        return 4;
    Core::Diagnostics::CurrentHost() = installed;
    if (!VerifyCommandAndInput())
        return 1;
    return VerifyGraphicsLog() ? 0 : 2;
}
