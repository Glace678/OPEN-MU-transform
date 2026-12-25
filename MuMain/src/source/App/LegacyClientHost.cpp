// Single composition root for desktop and mobile (all enter WinMain). Domain data stays in its owner.
#include "stdafx.h"
#include "App/LegacyClientHost.h"
#include "App/Platform/Windows/Winmain.h"
#ifdef _WIN32
#include <winver.h>
#endif
#include <cstring>
#include <cwchar>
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

BOOL GetFileNameOfFilePath(wchar_t* lpszFile, wchar_t* lpszPath)
{
    if (!lpszFile || !lpszPath)
        return FALSE;

    lpszFile[0] = L'\0';

    const wchar_t* p = lpszPath;
    while (*p == L' ' || *p == L'\t')
        ++p;
    if (*p == L'\0')
        return FALSE;

    const wchar_t* tokStart = p;
    const wchar_t* tokEnd   = p;
    if (*p == L'"')
    {
        tokStart = ++p;
        while (*p != L'\0' && *p != L'"')
            ++p;
        tokEnd = p;
    }
    else
    {
        while (*p != L'\0' && *p != L' ' && *p != L'\t' && *p != L'"')
            ++p;
        tokEnd = p;
    }

    if (tokEnd <= tokStart)
        return FALSE;

    const wchar_t* nameStart = tokStart;
    for (const wchar_t* cur = tokStart; cur < tokEnd; ++cur)
    {
        if (*cur == L'\\' || *cur == L'/')
            nameStart = cur + 1;
    }

    const size_t nameLen = static_cast<size_t>(tokEnd - nameStart);
    if (nameLen == 0)
        return FALSE;

    const size_t copyLen = (nameLen < static_cast<size_t>(MAX_PATH - 1)) ? nameLen : static_cast<size_t>(MAX_PATH - 1);
    std::wmemcpy(lpszFile, nameStart, copyLen);
    lpszFile[copyLen] = L'\0';
    return TRUE;
}

WORD DecryptCheckSumKey(WORD wSource)
{
    WORD wAcc = wSource ^ 0xB479;
    return ((wAcc >> 10) << 4) | (wAcc & 0xF);
}

DWORD GenerateCheckSum(BYTE* pbyBuffer, DWORD dwSize, WORD wKey)
{
    auto  dwKey    = (DWORD)wKey;
    DWORD dwResult = dwKey << 9;
    if (pbyBuffer == nullptr || dwSize < sizeof(DWORD))
        return dwResult;

    for (DWORD dwChecked = 0; dwChecked + sizeof(DWORD) <= dwSize; dwChecked += 4)
    {
        DWORD dwTemp;
        memcpy(&dwTemp, pbyBuffer + dwChecked, sizeof(DWORD));

        switch ((dwChecked / 4 + wKey) % 3)
        {
            case 0:
                dwResult ^= dwTemp;
                break;
            case 1:
                dwResult += dwTemp;
                break;
            case 2:
                dwResult <<= (dwTemp % 11);
                dwResult ^= dwTemp;
                break;
        }

        if (0 == (dwChecked % 4))
            dwResult ^= ((dwKey + dwResult) >> ((dwChecked / 4) % 16 + 3));
    }

    return dwResult;
}

DWORD GetCheckSum(WORD wKey)
{
    wKey = DecryptCheckSumKey(wKey);

    wchar_t lpszFile[MAX_PATH] = {};
    wcsncpy_s(lpszFile, _countof(lpszFile), L"data\\local\\Gameguard.csr", _TRUNCATE);

    HANDLE hFile =
        CreateFile(lpszFile, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (INVALID_HANDLE_VALUE == hFile)
        return 0;

    constexpr DWORD kMaxCheckSumFileSize = 64u * 1024u * 1024u;
    DWORD           dwSize               = GetFileSize(hFile, nullptr);
    if (dwSize == INVALID_FILE_SIZE || dwSize > kMaxCheckSumFileSize)
    {
        CloseHandle(hFile);
        return 0;
    }
    if (dwSize == 0)
    {
        CloseHandle(hFile);
        return GenerateCheckSum(nullptr, 0, wKey);
    }

    auto* pbyBuffer = new BYTE[dwSize];
    DWORD dwNumber  = 0;
    BOOL  readOk    = ReadFile(hFile, pbyBuffer, dwSize, &dwNumber, nullptr);
    CloseHandle(hFile);
    if (!readOk)
    {
        delete[] pbyBuffer;
        return 0;
    }

    DWORD dwCheckSum = GenerateCheckSum(pbyBuffer, dwNumber, wKey);
    delete[] pbyBuffer;
    return dwCheckSum;
}

BOOL GetFileVersion(wchar_t* lpszFileName, WORD* pwVersion)
{
#ifndef _WIN32
    // File version-info is a Win32 crash-report detail; report "unknown".
    (void)lpszFileName;
    (void)pwVersion;
    return FALSE;
#else
    DWORD dwHandle;
    DWORD dwLen = GetFileVersionInfoSize(lpszFileName, &dwHandle);
    if (dwLen <= 0)
        return FALSE;

    auto* pbyData = new BYTE[dwLen];
    if (!GetFileVersionInfo(lpszFileName, dwHandle, dwLen, pbyData))
    {
        delete[] pbyData;
        return FALSE;
    }

    VS_FIXEDFILEINFO* pffi;
    UINT              uLen;
    if (!VerQueryValue(pbyData, L"\\", (LPVOID*)&pffi, &uLen))
    {
        delete[] pbyData;
        return FALSE;
    }

    pwVersion[0] = HIWORD(pffi->dwFileVersionMS);
    pwVersion[1] = LOWORD(pffi->dwFileVersionMS);
    pwVersion[2] = HIWORD(pffi->dwFileVersionLS);
    pwVersion[3] = LOWORD(pffi->dwFileVersionLS);

    delete[] pbyData;
    return TRUE;
#endif
}
