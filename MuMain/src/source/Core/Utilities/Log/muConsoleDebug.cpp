// muDebugHelper.cpp: implementation of the CmuConsoleDebug class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"

#include "muConsoleDebug.h"  // self

#include "Core/Utilities/Log/DiagnosticHost.h"
#include "WindowsConsole.h"
#include <iostream>

CmuConsoleDebug::CmuConsoleDebug() : m_bInit(false)
{
#ifdef _EDITOR
    // When editor is enabled, don't open the Windows console
    // All output will go to ImGui console instead
    m_bInit = true;
#elif defined(CSK_LH_DEBUG_CONSOLE)
    if (leaf::OpenConsoleWindow(L"Mu Debug Console Window"))
    {
        leaf::ActivateCloseButton(false);
        leaf::ShowConsole(true);
        m_bInit = true;

        g_ErrorReport.Write(L"Mu Debug Console Window Init - completed(Handle:%p)\r\n",
                            static_cast<const void*>(leaf::GetConsoleWndHandle()));
    }
#endif
}

CmuConsoleDebug::~CmuConsoleDebug()
{
#ifndef _EDITOR
#ifdef CSK_LH_DEBUG_CONSOLE
    leaf::CloseConsoleWindow();
#endif
#endif
}

CmuConsoleDebug* CmuConsoleDebug::GetInstance()
{
    // Always return a valid instance. Previously returned nullptr in builds
    // without CSK_LH_DEBUG_CONSOLE, which made every g_ConsoleDebug->Write
    // call site a null-deref in disguise (it "worked" only because the Write
    // body was empty when CONSOLE_DEBUG was undefined). Returning a real
    // instance is required for the always-on MCD_ERROR path below to be safe.
    static CmuConsoleDebug sInstance;
    return &sInstance;
}

void CmuConsoleDebug::UpdateMainScene()
{
#ifdef CSK_LH_DEBUG_CONSOLE
    auto shortcut = Core::Diagnostics::CurrentHost().toggleShortcut;
    if (m_bInit && shortcut && shortcut())
        leaf::ShowConsole(!leaf::IsConsoleVisible());
#endif
}

bool CmuConsoleDebug::CheckCommand(const std::wstring& strCommand)
{
    auto command = Core::Diagnostics::CurrentHost().command;
    return command && command(strCommand, m_bInit);
}

void CmuConsoleDebug::Write(int iType, const wchar_t* pStr, ...)
{
    if (pStr == nullptr)
        return;

    const bool logToErrorFile = (iType == MCD_ERROR);
#ifdef CONSOLE_DEBUG
    const bool logToDebugConsole = m_bInit;
#else
    const bool logToDebugConsole = false;
#endif
    if (!logToErrorFile && !logToDebugConsole)
        return;

    constexpr size_t kMessageBufferChars = 256;
    wchar_t          szBuffer[kMessageBufferChars] = L"";
    va_list          pArguments;
    va_start(pArguments, pStr);
    vswprintf(szBuffer, kMessageBufferChars, pStr, pArguments);
    va_end(pArguments);
    szBuffer[kMessageBufferChars - 1] = L'\0';

    // MCD_ERROR is always logged to MuError.log, regardless of CONSOLE_DEBUG.
    // Other log levels remain debug-only so they don't spam production logs.
    if (logToErrorFile)
        g_ErrorReport.Write(L"[MCD_ERROR] %ls\r\n", szBuffer);

#ifdef CONSOLE_DEBUG
    if (!logToDebugConsole)
        return;

    switch (iType)
    {
        case MCD_SEND:
            leaf::SetConsoleTextColor(leaf::COLOR_OLIVE);
            break;
        case MCD_RECEIVE:
            leaf::SetConsoleTextColor(leaf::COLOR_DARKGREEN);
            break;
        case MCD_ERROR:
            leaf::SetConsoleTextColor(leaf::COLOR_WHITE, leaf::COLOR_DARKRED);
            break;
        case MCD_NORMAL:
            leaf::SetConsoleTextColor(leaf::COLOR_GRAY);
            break;
    }

    std::wcout << szBuffer << L'\n';

#ifdef _EDITOR
    // Also log to ImGui console. 255 wide chars need up to 1020 UTF-8 bytes plus NUL.
    constexpr size_t kUtf8BufferBytes = 1024;
    char             szUtf8Buffer[kUtf8BufferBytes] = {};
    const int        utf8BytesWritten = WideCharToMultiByte(
        CP_UTF8, 0, szBuffer, -1, szUtf8Buffer, static_cast<int>(kUtf8BufferBytes), nullptr, nullptr);
    if (utf8BytesWritten > 0)
    {
        szUtf8Buffer[kUtf8BufferBytes - 1] = '\0';
        if (auto write = Core::Diagnostics::CurrentHost().editorLine)
            write(szUtf8Buffer);
    }
#endif
#endif
}
