#define WIN32_LEAN_AND_MEAN  // Exclude rarely-used stuff from Windows headers

#include "stdafx.h"

#include "WindowsConsole.h"

#include <vector>

#ifdef _WIN32

namespace
{

bool WriteScreenBufferRows(FILE* fp, const std::vector<CHAR_INFO>& charBuffer, int width, int height)
{
    std::wstring lineBuf(static_cast<size_t>(width), L' ');
    std::string  utf8Line;

    for (int row = 0; row < height; ++row)
    {
        const CHAR_INFO* rowPtr  = &charBuffer[static_cast<size_t>(row) * static_cast<size_t>(width)];
        int              lastCol = width;
        while (lastCol > 0)
        {
            const WCHAR ch = rowPtr[lastCol - 1].Char.UnicodeChar;
            if (ch != L'\0' && ch != L' ')
            {
                break;
            }
            --lastCol;
        }

        lineBuf.resize(static_cast<size_t>(lastCol));
        for (int col = 0; col < lastCol; ++col)
        {
            const WCHAR ch                    = rowPtr[col].Char.UnicodeChar;
            lineBuf[static_cast<size_t>(col)] = (ch == L'\0') ? L' ' : ch;
        }

        if (!lineBuf.empty())
        {
            const int utf8Len =
                WideCharToMultiByte(CP_UTF8, 0, lineBuf.data(), lastCol, nullptr, 0, nullptr, nullptr);
            if (utf8Len <= 0)
            {
                return false;
            }
            utf8Line.resize(static_cast<size_t>(utf8Len));
            const int written =
                WideCharToMultiByte(CP_UTF8, 0, lineBuf.data(), lastCol, utf8Line.data(), utf8Len, nullptr, nullptr);
            if (written != utf8Len)
            {
                return false;
            }
            if (fwrite(utf8Line.data(), 1, utf8Line.size(), fp) != utf8Line.size())
            {
                return false;
            }
        }

        if (fwrite("\r\n", 1, 2, fp) != 2)
        {
            return false;
        }
    }

    return true;
}

}  // namespace

bool leaf::OpenConsoleWindow(const std::wstring& title)
{
    return CConsoleWindow::GetInstance()->Open(title);
}
void leaf::CloseConsoleWindow()
{
    CConsoleWindow::GetInstance()->Close();
}

bool leaf::SetConsoleTitle(const std::wstring& title)
{
    return CConsoleWindow::GetInstance()->SetTitle(title);
}
const std::wstring& leaf::GetConsoleTitle()
{
    return CConsoleWindow::GetInstance()->GetTitle();
}

HWND leaf::GetConsoleWndHandle()
{
    return CConsoleWindow::GetInstance()->GetWndHandle();
}

bool leaf::IsConsoleVisible()
{
    return CConsoleWindow::GetInstance()->IsVisible();
}
void leaf::ShowConsole(bool bShow)
{
    CConsoleWindow::GetInstance()->Show(bShow);
}

void leaf::ClearConsoleScreen()
{
    CConsoleWindow::GetInstance()->ClearScreen();
}

WORD leaf::GetConsoleTextColorIndex(WORD* pwBgColorIndex)
{
    return CConsoleWindow::GetInstance()->GetTextColorIndex(pwBgColorIndex);
}
void leaf::SetConsoleTextColor(WORD wTextColorIndex, WORD wBgColorIndex)
{
    CConsoleWindow::GetInstance()->SetTextColor(wTextColorIndex, wBgColorIndex);
}

void leaf::ActivateCloseButton(bool bActive)
{
    CConsoleWindow::GetInstance()->ActivateCloseButton(bActive);
}
bool leaf::IsActiveCloseButton()
{
    return CConsoleWindow::GetInstance()->IsActiveCloseButton();
}

bool leaf::SaveConsoleScreenBuffer(const std::wstring& filename)
{
    return CConsoleWindow::GetInstance()->SaveScreenBuffer(filename);
}

//. class CConsoleWindow
using namespace leaf;

CConsoleWindow::CConsoleWindow()
{
    m_hWnd               = NULL;
    m_bActiveCloseButton = false;
    m_started            = false;

    m_LimitTimer.SetTimer(12000);  //. 12��
}
CConsoleWindow::~CConsoleWindow() {}

bool CConsoleWindow::Open(const std::wstring& title)
{
    if (m_started)
    {
        return true;
    }

    if (FALSE == ::AllocConsole())
    {
        return false;
    }
    m_started = true;

    freopen("CONIN$", "r", stdin);
    freopen("CONOUT$", "w", stdout);
    freopen("CONOUT$", "w", stderr);

    ::SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT);
    ::SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), ENABLE_PROCESSED_OUTPUT | ENABLE_WRAP_AT_EOL_OUTPUT);
    ::SetConsoleMode(GetStdHandle(STD_ERROR_HANDLE), ENABLE_PROCESSED_OUTPUT | ENABLE_WRAP_AT_EOL_OUTPUT);

    SetWndHandle(::GetConsoleWindow());
    if (!title.empty())
    {
        SetTitle(title);
    }

    m_bActiveCloseButton = true;

    return true;
}
void CConsoleWindow::Close()
{
    if (!m_started)
    {
        return;
    }

    fflush(stdout);
    fflush(stderr);

    // Redirect standard streams to NUL instead of calling fclose() so a later
    // freopen() in Open() does not operate on closed FILE* streams (C/C++ UB).
    freopen("NUL", "r", stdin);
    freopen("NUL", "w", stdout);
    freopen("NUL", "w", stderr);

    FreeConsole();

    m_hWnd    = NULL;
    m_started = false;
}

bool CConsoleWindow::SetTitle(const std::wstring& title)
{
    if (FALSE == ::SetConsoleTitle(title.c_str()))
        return false;
    return true;
}
const std::wstring& CConsoleWindow::GetTitle()
{
    wchar_t szConsoleTile[1024] = {
        0,
    };
    ::GetConsoleTitle(szConsoleTile, 1024);

    static std::wstring s_title;
    s_title = szConsoleTile;
    return s_title;
}

HWND CConsoleWindow::GetWndHandle()
{
    return m_hWnd;
}

bool CConsoleWindow::IsVisible()
{
    return GetWndHandle() && ::IsWindowVisible(GetWndHandle()) ? true : false;
}
void CConsoleWindow::Show(bool bShow)
{
    if (!m_hWnd)
    {
        return;
    }

    BOOL bResult = FALSE;
    m_LimitTimer.ResetTimer();
    while (!bResult)
    {
        m_LimitTimer.UpdateTime();
        if (m_LimitTimer.IsTime())
        {
            break;
        }
        ::SetLastError(0);
        ::ShowWindow(m_hWnd, bShow ? SW_SHOW : SW_HIDE);
        ::UpdateWindow(m_hWnd);
        bResult = ::GetLastError() ? FALSE : TRUE;
        Sleep(10);
    }
}

void CConsoleWindow::ClearScreen()
{
    /***************************************/
    // This code is from one of Microsoft's
    // knowledge base articles, you can find it at
    // http://support.microsoft.com/default.aspx?scid=KB;EN-US;q99261&
    /***************************************/

    HANDLE hStdOut = ::GetStdHandle(STD_OUTPUT_HANDLE);
    if (hStdOut == NULL || hStdOut == INVALID_HANDLE_VALUE)
        return;

    COORD coordScreen = {0, 0};

    DWORD                      cCharsWritten = 0;
    CONSOLE_SCREEN_BUFFER_INFO csbi          = {}; /* to get buffer info */
    DWORD                      dwConSize     = 0;

    /* get the number of character cells in the current buffer */
    if (!::GetConsoleScreenBufferInfo(hStdOut, &csbi) || csbi.dwSize.X <= 0 || csbi.dwSize.Y <= 0)
        return;

    dwConSize = static_cast<DWORD>(csbi.dwSize.X) * static_cast<DWORD>(csbi.dwSize.Y);

    /* fill the entire screen with blanks */
    ::FillConsoleOutputCharacter(hStdOut, (TCHAR)' ', dwConSize, coordScreen, &cCharsWritten);

    /* get the current text attribute */
    if (!::GetConsoleScreenBufferInfo(hStdOut, &csbi))
        return;

    /* now set the buffer's attributes accordingly */
    ::FillConsoleOutputAttribute(hStdOut, csbi.wAttributes, dwConSize, coordScreen, &cCharsWritten);

    /* put the cursor at (0, 0) */
    ::SetConsoleCursorPosition(hStdOut, coordScreen);
}

WORD CConsoleWindow::GetTextColorIndex(WORD* pwBgColorIndex)
{
    CONSOLE_SCREEN_BUFFER_INFO ConScreenBufInfo = {};
    if (FALSE == ::GetConsoleScreenBufferInfo(::GetStdHandle(STD_OUTPUT_HANDLE), &ConScreenBufInfo))
        return 0xFFFF;

    WORD wTextColorIndex = ConScreenBufInfo.wAttributes & 0x000F;
    if (pwBgColorIndex)
    {
        *pwBgColorIndex = (ConScreenBufInfo.wAttributes & 0x00F0) >> 4;
    }
    return wTextColorIndex;
}
void CConsoleWindow::SetTextColor(WORD wTextColorIndex, WORD wBgColorIndex)
{
    WORD wColorAttr = (wBgColorIndex << 4) & 0xF0;
    wColorAttr |= wTextColorIndex;

    ::SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), wColorAttr);
}

void CConsoleWindow::ActivateCloseButton(bool bActive)
{
    if (bActive && (m_hWnd != NULL))
    {
        // enable the [x] button if we found our console
        ::GetSystemMenu(m_hWnd, TRUE);
        ::DrawMenuBar(m_hWnd);
        m_bActiveCloseButton = true;
    }
    else if (m_hWnd != NULL)
    {
        // disable the [x] button if we found our console
        HMENU hMenu = ::GetSystemMenu(m_hWnd, FALSE);
        if (hMenu != NULL)
        {
            ::RemoveMenu(hMenu, SC_CLOSE, MF_BYCOMMAND);
            ::DrawMenuBar(m_hWnd);
            m_bActiveCloseButton = false;
        }
    }
}
bool CConsoleWindow::IsActiveCloseButton() const
{
    return m_bActiveCloseButton;
}

bool CConsoleWindow::SaveScreenBuffer(const std::wstring& filename)
{
    if (filename.empty())
    {
        return false;
    }

    HANDLE hStdOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hStdOut == NULL || hStdOut == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    CONSOLE_SCREEN_BUFFER_INFO csbi = {}; /* to get buffer info */

    /* get the number of character cells in the current buffer */
    if (!::GetConsoleScreenBufferInfo(hStdOut, &csbi))
    {
        return false;
    }

    const int width  = csbi.dwSize.X;
    const int height = static_cast<int>(csbi.dwCursorPosition.Y) + 1;
    if (width <= 0 || height <= 0 || width > 32767 || height > csbi.dwSize.Y)
    {
        return false;
    }

    COORD BufferSize;
    BufferSize.X = static_cast<SHORT>(width);
    BufferSize.Y = static_cast<SHORT>(height);

    std::vector<CHAR_INFO> charBuffer(static_cast<size_t>(width) * static_cast<size_t>(height));

    COORD      StartPointToWrite = {0, 0};
    SMALL_RECT RectToRead        = {0, 0, static_cast<SHORT>(width - 1), static_cast<SHORT>(height - 1)};
    if (!ReadConsoleOutputW(hStdOut, charBuffer.data(), BufferSize, StartPointToWrite, &RectToRead))
    {
        return false;
    }

    FILE* fp = _wfopen(filename.c_str(), L"wb");
    if (fp == nullptr)
    {
        return false;
    }

    bool ok = WriteScreenBufferRows(fp, charBuffer, width, height);
    if (fclose(fp) != 0)
    {
        ok = false;
    }

    return ok;
}

CConsoleWindow* CConsoleWindow::GetInstance()
{
    static CConsoleWindow s_ConsoleWindow;
    return &s_ConsoleWindow;
}

void CConsoleWindow::SetWndHandle(HWND hWnd)
{
    m_hWnd = hWnd;
}
DWORD CConsoleWindow::Get32ColorFromColorIndex(WORD wColorIndex)
{
    DWORD dw32Color = 0;
    if ((wColorIndex & leaf::COLOR_RED) == leaf::COLOR_RED)
        dw32Color |= 0x007F0000;
    if ((wColorIndex & leaf::COLOR_GREEN) == leaf::COLOR_GREEN)
        dw32Color |= 0x00007F00;
    if ((wColorIndex & leaf::COLOR_BLUE) == leaf::COLOR_BLUE)
        dw32Color |= 0x0000007F;
    if ((wColorIndex & leaf::COLOR_INTENSITY) == leaf::COLOR_INTENSITY)
    {
        if ((dw32Color & 0x7F0000) == 0x7F0000)
            dw32Color |= 0x800000;
        if ((dw32Color & 0x007F00) == 0x007F00)
            dw32Color |= 0x008000;
        if ((dw32Color & 0x00007F) == 0x00007F)
            dw32Color |= 0x000080;
    }
    return dw32Color;
}
BOOL CALLBACK CConsoleWindow::EnumChildProc(HWND hWnd, LPARAM lParam)
{
    auto* pConsoleWnd = (CConsoleWindow*)(lParam);
    DWORD dwProcessId = 0;
    if (GetWindowThreadProcessId(hWnd, &dwProcessId) == GetCurrentThreadId() && dwProcessId == GetCurrentProcessId())
    {
        wchar_t szClassName[512] = {
            0,
        };
        GetClassName(hWnd, szClassName, 512);
        if (0 == wcscmp(szClassName, L"ConsoleWindowClass"))
        {
            if (!pConsoleWnd->GetWndHandle())
                pConsoleWnd->SetWndHandle(hWnd);
            return FALSE;
        }
    }
    return TRUE;
}

#else  // ---- non-Windows ----------------------------------------------------

// The separate debug console is a Win32 concept (a spawned console window with
// colored text attributes); on Linux stdout is already the terminal. Provide
// no-op implementations of the public API so the engine builds and links;
// diagnostic text still flows through the normal logging path.
namespace leaf
{

bool OpenConsoleWindow(const std::wstring& /*title*/)
{
    return true;
}
void CloseConsoleWindow() {}

bool SetConsoleTitle(const std::wstring& /*title*/)
{
    return true;
}
const std::wstring& GetConsoleTitle()
{
    static const std::wstring s;
    return s;
}

HWND GetConsoleWndHandle()
{
    return nullptr;
}

bool IsConsoleVisible()
{
    return false;
}
void ShowConsole(bool /*bShow*/) {}

void ClearConsoleScreen() {}

WORD GetConsoleTextColorIndex(WORD* pwBgColorIndex)
{
    if (pwBgColorIndex)
        *pwBgColorIndex = 0;
    return 0;
}
void SetConsoleTextColor(WORD /*text*/, WORD /*bg*/) {}

void ActivateCloseButton(bool /*bActive*/) {}
bool IsActiveCloseButton()
{
    return false;
}

bool SaveConsoleScreenBuffer(const std::wstring& /*file*/)
{
    return true;
}

}  // namespace leaf

#endif  // _WIN32