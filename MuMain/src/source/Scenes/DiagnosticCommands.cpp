// Chat-console commands that control scene, effects and renderer state. Exact matching
// preserves the legacy distinction between an unknown command and a handled bad argument.
#include "stdafx.h"
#include "Scenes/DiagnosticCommands.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneManager.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Pathing/ZzzPath.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzTexture.h"
#include "UI/NewUI/NewUISystem.h"
#include <cerrno>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <iostream>
#include <limits>
#include <string_view>

namespace
{
void SetEffectsEnabled(bool enabled)
{
    SetDisableEffects(!enabled);
    if (g_pOption)
        g_pOption->SetRenderAllEffects(enabled);
}

void SetDiagnosticVsync(bool enabled)
{
    if (enabled)
        SetTargetFps(EnableVSync() ? -1 : GetFPSLimit());
    else
    {
        DisableVSync();
        SetTargetFps(-1);
    }
    ResetFrameStats();
}

bool ApplyToggle(std::wstring_view command)
{
    struct Toggle
    {
        std::wstring_view name;
        void (*apply)(bool);
    };
    static constexpr Toggle toggles[] = {
        {L"$fpscounter", SetShowFpsCounter}, {L"$details", SetShowDebugInfo}, {L"$glstats", SetShowGLStats},
        {L"$vsync", SetDiagnosticVsync}, {L"$effects", SetEffectsEnabled},
        {L"$effects sprites", [](bool on) { SetDisableSprites(!on); }},
        {L"$effects particles", [](bool on) { SetDisableParticles(!on); }},
        {L"$effects skillmodels", [](bool on) { SetDisableSkillEffectModels(!on); }},
        {L"$effects boids", [](bool on) { SetDisableBoids(!on); }},
        {L"$effects wingshadow", [](bool on) { SetDisableWingShadow(!on); }},
        {L"$effects joints", [](bool on) { SetDisableJoints(!on); }},
        {L"$effects wingextralayers", [](bool on) { SetDisableWingExtraLayers(!on); }},
    };
    const auto split = command.rfind(L' ');
    if (split == command.npos)
        return false;
    const auto value = command.substr(split + 1);
    if (value != L"on" && value != L"off")
        return false;
    for (const auto& toggle : toggles)
    {
        if (command.substr(0, split) != toggle.name)
            continue;
        toggle.apply(value == L"on");
        return true;
    }
    return false;
}

bool ReadFiniteArgument(const wchar_t* argument, float& value)
{
    wchar_t* end = nullptr;
    errno = 0;
    value = std::wcstof(argument, &end);
    if (end == argument || errno == ERANGE || !std::isfinite(value))
        return false;
    while (*end && std::iswspace(static_cast<wint_t>(*end)))
        ++end;
    return *end == L'\0';
}

bool ApplyNumeric(const std::wstring& command)
{
    if (command == L"$fps" || command == L"$winmsg")
        return true;
    float value{};
    if (command.starts_with(L"$fps "))
    {
        if (ReadFiniteArgument(command.c_str() + 5, value))
            SetTargetFps(value);
        return true;
    }
    if (!command.starts_with(L"$winmsg "))
        return false;
    if (ReadFiniteArgument(command.c_str() + 8, value) &&
        double(value) >= (std::numeric_limits<int>::min)() && double(value) <= (std::numeric_limits<int>::max)())
        SetMaxMessagePerCycle(static_cast<int>(value));
    return true;
}

#ifdef CSK_LH_DEBUG_CONSOLE
void ShowTestColors()
{
    struct Sample
    {
        leaf::COLOR_INDEX code;
        const char* label;
    };
    static constexpr Sample colors[] = {
        {leaf::COLOR_DARKRED, "dark red"}, {leaf::COLOR_DARKGREEN, "dark green"}, {leaf::COLOR_DARKBLUE, "dark blue"},
        {leaf::COLOR_RED, "red"}, {leaf::COLOR_GREEN, "green"}, {leaf::COLOR_BLUE, "blue"},
        {leaf::COLOR_OLIVE, "olive"}, {leaf::COLOR_PURPLE, "purple"}, {leaf::COLOR_TEAL, "teal"},
        {leaf::COLOR_GRAY, "gray"}, {leaf::COLOR_AQUA, "aqua"}, {leaf::COLOR_FUCHSIA, "fuchsia"},
        {leaf::COLOR_YELLOW, "yellow"}, {leaf::COLOR_WHITE, "white"},
    };
    for (const auto& sample : colors)
    {
        leaf::SetConsoleTextColor(sample.code);
        std::cout << "color test: " << sample.label << std::endl;
    }
}

bool ApplyDeveloperCommand(const std::wstring& command)
{
    if (command == L"$open" || command == L"$close")
        leaf::ShowConsole(command == L"$open");
    else if (command == L"$clear")
    {
        leaf::SetConsoleTextColor();
        leaf::ClearConsoleScreen();
    }
#ifdef CSK_DEBUG_MAP_ATTRIBUTE
    else if (command == L"$mapatt on" || command == L"$mapatt off")
        EditFlag = command == L"$mapatt on" ? EDIT_WALL : EDIT_NONE;
#endif
    else if (command == L"$type_test")
    {
        g_ConsoleDebug->Write(MCD_SEND, L"MCD_SEND");
        g_ConsoleDebug->Write(MCD_RECEIVE, L"MCD_RECEIVE");
        g_ConsoleDebug->Write(MCD_ERROR, L"MCD_ERROR");
        g_ConsoleDebug->Write(MCD_NORMAL, L"MCD_NORMAL");
    }
    else if (command == L"$texture_info")
    {
        g_ConsoleDebug->Write(MCD_NORMAL, L"Texture Number : %d", Bitmaps.GetNumberOfTexture());
        g_ConsoleDebug->Write(MCD_NORMAL, L"CPU texture bases : %lluKB",
                              static_cast<unsigned long long>(Bitmaps.GetUsedTextureMemory() / 1024));
    }
    else if (command == L"$color_test")
        ShowTestColors();
    else
    {
        // These two historical map/display commands update state but let the caller continue dispatch.
#ifdef CSK_DEBUG_MAP_PATHFINDING
        if (command == L"$path on" || command == L"$path off")
            g_bShowPath = command == L"$path on";
#endif
#ifdef CSK_DEBUG_RENDER_BOUNDINGBOX
        if (command == L"$bb on" || command == L"$bb off")
            g_bRenderBoundingBox = command == L"$bb on";
#endif
        return false;
    }
    return true;
}
#endif
}

bool Scenes::Diagnostics::HandleCommand(const std::wstring& command, bool consoleReady)
{
    if (ApplyToggle(command) || ApplyNumeric(command))
        return true;
#ifdef CSK_LH_DEBUG_CONSOLE
    return consoleReady && ApplyDeveloperCommand(command);
#else
    (void)consoleReady;
    return false;
#endif
}
