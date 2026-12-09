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

        g_ErrorReport.Write(L"Mu Debug Console Window Init - completed(Handle:0x%00000008X)\r\n",
                            leaf::GetConsoleWndHandle());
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
    // MCD_ERROR is always logged to MuError.log, regardless of CONSOLE_DEBUG.
    // Other log levels remain debug-only so they don't spam production logs.
    if (iType == MCD_ERROR)
    {
        wchar_t szErrorBuffer[256] = L"";
        va_list pArgsForFile;
        va_start(pArgsForFile, pStr);
        // C99 4-arg vswprintf -- explicit buffer size, bounded write. The
        // 3-arg MS-extension form is unsafe (no size param, can overflow).
        _vsnwprintf(szErrorBuffer, (sizeof(szErrorBuffer) / sizeof(szErrorBuffer[0])) - 1, pStr, pArgsForFile);
        va_end(pArgsForFile);
        szErrorBuffer[(sizeof(szErrorBuffer) / sizeof(szErrorBuffer[0])) - 1] = L'\0';
        g_ErrorReport.Write(L"[MCD_ERROR] %ls\r\n", szErrorBuffer);
    }

#ifdef CONSOLE_DEBUG
    if (m_bInit)
    {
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

        wchar_t szBuffer[256] = L"";
        va_list pArguments;

        va_start(pArguments, pStr);
        vswprintf(szBuffer, sizeof(szBuffer) / sizeof(wchar_t), pStr, pArguments);
        va_end(pArguments);
        szBuffer[(sizeof(szBuffer) / sizeof(szBuffer[0])) - 1] = L'\0';

        std::wcout << szBuffer << std::endl;

#ifdef _EDITOR
        // Also log to ImGui console
        char szUtf8Buffer[512] = {};
        WideCharToMultiByte(CP_UTF8, 0, szBuffer, -1, szUtf8Buffer, sizeof(szUtf8Buffer), NULL, NULL);
        szUtf8Buffer[sizeof(szUtf8Buffer) - 1] = '\0';
        if (auto write = Core::Diagnostics::CurrentHost().editorLine)
            write(szUtf8Buffer);
#endif
    }
#endif
}
