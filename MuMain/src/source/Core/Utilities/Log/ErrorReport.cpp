// ErrorReport.cpp: implementation of the CErrorReport class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#ifdef _WIN32
#include <ddraw.h>
#include <dinput.h>
#include <dmusicc.h>
#include <eh.h>
#include <imagehlp.h>
#endif
#include <cstring>
#include <vector>
#include "ErrorReport.h"
#include "Core/Utilities/Log/DiagnosticHost.h"

// Max UTF-8 bytes for a single log line. Source buffer is wchar_t[1024]; UTF-8 needs
// up to 3 bytes per BMP character (and 4 bytes per surrogate pair), so a 1024-wchar
// input expands to at most ~3072 bytes. 4096 gives comfortable margin.
constexpr int MAX_LOG_LINE_BYTES = 4096;
// Hex-dump line buffer. Output is pure ASCII (hex digits, spaces, colons, CRLF),
// so 1 byte per source wchar is sufficient with margin.
constexpr int MAX_HEX_LINE_BYTES = 512;
// Maximum tail window inspected when trimming MuError.log on open.
constexpr size_t MAX_TAIL_INSPECT_BYTES = 128 * 1024 - 1;
constexpr uint64_t BYTES_PER_MIB        = 1024ULL * 1024ULL;

namespace
{
bool TryGetFileSizeBytes(HANDLE hFile, uint64_t& outSizeBytes)
{
    DWORD highSize = 0;
    const DWORD lowSize = GetFileSize(hFile, &highSize);
#ifdef _WIN32
    if (lowSize == INVALID_FILE_SIZE && GetLastError() != NO_ERROR)
    {
        return false;
    }
#else
    if (lowSize == INVALID_FILE_SIZE && highSize == 0)
    {
        return false;
    }
#endif
    outSizeBytes = (static_cast<uint64_t>(highSize) << 32) | static_cast<uint64_t>(lowSize);
    return true;
}

bool SeekToFileOffset(HANDLE hFile, uint64_t offsetBytes)
{
    const auto lowOffset = static_cast<LONG>(offsetBytes & 0xFFFFFFFFULL);
    LONG highOffset      = static_cast<LONG>(offsetBytes >> 32);
    const DWORD result   = SetFilePointer(hFile, lowOffset, &highOffset, FILE_BEGIN);
#ifdef _WIN32
    return !(result == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR);
#else
    return result != INVALID_SET_FILE_POINTER;
#endif
}

size_t ReadHandleBytes(HANDLE hFile, char* buffer, size_t maxBytes)
{
    size_t totalRead = 0;
    while (totalRead < maxBytes)
    {
        DWORD chunkRead = 0;
        const auto toRead = static_cast<DWORD>(maxBytes - totalRead);
        if (!ReadFile(hFile, buffer + totalRead, toRead, &chunkRead, NULL) || chunkRead == 0)
        {
            break;
        }
        totalRead += chunkRead;
    }
    return totalRead;
}

char* AdvanceToSafeCutBoundary(char* cutPos, char* bufferEnd)
{
    while (cutPos < bufferEnd && (static_cast<unsigned char>(*cutPos) & 0xC0) == 0x80)
    {
        ++cutPos;
    }

    const auto remaining = static_cast<size_t>(bufferEnd - cutPos);
    auto* newlinePos     = static_cast<char*>(std::memchr(cutPos, '\n', remaining));
    if (newlinePos != nullptr && newlinePos + 1 < bufferEnd)
    {
        return newlinePos + 1;
    }
    return cutPos;
}
}  // namespace

void DeleteSocket();

CErrorReport::CErrorReport()
{
    Clear();
    Create(L"MuError.log");
}

CErrorReport::~CErrorReport()
{
    Destroy();
}

void CErrorReport::Clear(void)
{
    m_hFile           = INVALID_HANDLE_VALUE;
    m_lpszFileName[0] = '\0';
    m_iKey            = 0;
}

void CErrorReport::Create(const wchar_t* lpszFileName)
{
    if (lpszFileName == nullptr)
    {
        return;
    }

    if (m_hFile != INVALID_HANDLE_VALUE)
    {
        CloseHandle(m_hFile);
        m_hFile = INVALID_HANDLE_VALUE;
    }

    if (lpszFileName != m_lpszFileName)
    {
        wcsncpy(m_lpszFileName, lpszFileName, MAX_PATH - 1);
        m_lpszFileName[MAX_PATH - 1] = L'\0';
    }

    //DeleteFile( m_lpszFileName);
    m_iKey  = 0;
    m_hFile = CreateFile(m_lpszFileName, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, NULL);
    if (m_hFile == INVALID_HANDLE_VALUE)
    {
        return;
    }

    CutHead();
    if (m_hFile != INVALID_HANDLE_VALUE)
    {
        SetFilePointer(m_hFile, 0, NULL, FILE_END);
    }
}

void CErrorReport::Destroy(void)
{
    if (m_hFile != INVALID_HANDLE_VALUE)
    {
        CloseHandle(m_hFile);
    }
    Clear();
}

void CErrorReport::CutHead(void)
{
    if (m_hFile == INVALID_HANDLE_VALUE)
    {
        return;
    }

    uint64_t fileSizeBytes = 0;
    if (!TryGetFileSizeBytes(m_hFile, fileSizeBytes) || fileSizeBytes == 0)
    {
        return;
    }

    const bool truncatedHead   = fileSizeBytes > MAX_TAIL_INSPECT_BYTES;
    const uint64_t startOffset = truncatedHead ? (fileSizeBytes - MAX_TAIL_INSPECT_BYTES) : 0;
    const size_t bytesToRead   = truncatedHead ? MAX_TAIL_INSPECT_BYTES : static_cast<size_t>(fileSizeBytes);
    if (!SeekToFileOffset(m_hFile, startOffset))
    {
        return;
    }

    std::vector<char> buffer(bytesToRead + 1, '\0');
    const size_t bytesRead = ReadHandleBytes(m_hFile, buffer.data(), bytesToRead);
    if (bytesRead == 0)
    {
        return;
    }

    buffer[bytesRead] = '\0';
    char* bufferEnd   = buffer.data() + bytesRead;
    char* lpCut       = CheckHeadToCut(buffer.data(), static_cast<DWORD>(bytesRead));
    if (truncatedHead && lpCut == buffer.data())
    {
        lpCut = AdvanceToSafeCutBoundary(lpCut, bufferEnd);
    }

    if (!truncatedHead && lpCut == buffer.data())
    {
        return;
    }

    CloseHandle(m_hFile);
    m_hFile = INVALID_HANDLE_VALUE;
    DeleteFile(m_lpszFileName);
    m_hFile = CreateFile(m_lpszFileName, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, NULL);
    if (m_hFile == INVALID_HANDLE_VALUE)
    {
        return;
    }

    m_iKey             = 0;
    size_t remaining   = static_cast<size_t>(bufferEnd - lpCut);
    char* writeCursor  = lpCut;
    while (remaining > 0)
    {
        DWORD chunkWritten = 0;
        if (!WriteFile(m_hFile, writeCursor, static_cast<DWORD>(remaining), &chunkWritten, NULL) || chunkWritten == 0)
        {
            break;
        }
        writeCursor += chunkWritten;
        remaining -= chunkWritten;
    }
}

char* CErrorReport::CheckHeadToCut(char* lpszBuffer, DWORD dwNumber)
{
    if (lpszBuffer == nullptr || dwNumber == 0)
    {
        return lpszBuffer;
    }

    // Log file is UTF-8. The "###### Log Begin ######" marker is pure ASCII, and UTF-8
    // preserves ASCII bytes verbatim (no multi-byte sequence starts with a byte < 0x80),
    // so byte-level memchr/memcmp on '#' reliably locates the marker.
    constexpr char   LogBeginMarker[]  = "###### Log Begin ######";
    constexpr size_t LogBeginMarkerLen = sizeof(LogBeginMarker) - 1;
    constexpr int    KeepSessionCount  = 4;

    char* recentMarkers[KeepSessionCount] = {};
    int   foundCount                      = 0;
    char* bufferEnd                       = lpszBuffer + dwNumber;
    char* cursor                          = lpszBuffer;

    while (cursor < bufferEnd)
    {
        const auto remaining = static_cast<size_t>(bufferEnd - cursor);
        if (remaining < LogBeginMarkerLen)
        {
            break;
        }

        auto* hashPos = static_cast<char*>(std::memchr(cursor, '#', remaining));
        if (hashPos == nullptr)
        {
            break;
        }

        const auto tailLen = static_cast<size_t>(bufferEnd - hashPos);
        if (tailLen >= LogBeginMarkerLen && std::memcmp(hashPos, LogBeginMarker, LogBeginMarkerLen) == 0)
        {
            recentMarkers[foundCount % KeepSessionCount] = hashPos;
            ++foundCount;
            cursor = hashPos + LogBeginMarkerLen;
            continue;
        }
        cursor = hashPos + 1;
    }

    if (foundCount >= KeepSessionCount + 1)
    {
        return recentMarkers[foundCount % KeepSessionCount];
    }
    return lpszBuffer;
}

BOOL CErrorReport::WriteFile(HANDLE hFile, void* lpBuffer, DWORD nNumberOfBytesToWrite, LPDWORD lpNumberOfBytesWritten,
                             LPOVERLAPPED lpOverlapped)
{
    //m_iKey = Xor_ConvertBuffer( lpBuffer, nNumberOfBytesToWrite, m_iKey);
    return (::WriteFile(hFile, lpBuffer, nNumberOfBytesToWrite, lpNumberOfBytesWritten, lpOverlapped));
}

void CErrorReport::WriteDebugInfoStr(wchar_t* lpszToWrite)
{
    if (m_hFile == INVALID_HANDLE_VALUE)
        return;

    // Convert UTF-16 wide string to UTF-8 before writing. UTF-8 is portable across
    // locales (unlike CP_ACP, where the file's bytes depend on the writer's system
    // codepage -- Shift-JIS on JP Windows, Windows-1252 on EN, etc. -- making logs
    // collected from different machines ambiguous without knowing each user's locale).
    char narrowBuf[MAX_LOG_LINE_BYTES];
    int  len = WideCharToMultiByte(CP_UTF8, 0, lpszToWrite, -1, narrowBuf, sizeof(narrowBuf), nullptr, nullptr);
    // len includes the null terminator. 0 = conversion failed (e.g. ERROR_INSUFFICIENT_BUFFER);
    // 1 = empty string (only null terminator). Either way, nothing to write.
    if (len <= 1)
        return;

    DWORD dwNumber = 0;
    if (!WriteFile(m_hFile, narrowBuf, len - 1, &dwNumber, NULL) || dwNumber == 0)
    {
        CloseHandle(m_hFile);
        m_hFile = INVALID_HANDLE_VALUE;
        Create(m_lpszFileName);
    }
}

void CErrorReport::Write(const wchar_t* text)
{
    if (text != nullptr)
        WriteFormatted(L"%ls", text);
}

void CErrorReport::WriteFormatted(const wchar_t* lpszFormat, ...)
{
    if (lpszFormat == nullptr)
    {
        return;
    }

    wchar_t lpszBuffer[1024] = {
        0,
    };
    va_list va;
    va_start(va, lpszFormat);
    vswprintf(lpszBuffer, 1024, lpszFormat, va);
    va_end(va);
    lpszBuffer[1023] = L'\0';

    WriteDebugInfoStr(lpszBuffer);
}

void CErrorReport::HexWrite(void* pBuffer, int iSize)
{
    if (m_hFile == INVALID_HANDLE_VALUE || pBuffer == nullptr || iSize <= 0)
    {
        return;
    }

    wchar_t szLine[256] = {0};
    char    narrowLine[MAX_HEX_LINE_BYTES];
    auto    flushLine = [&]() {
        DWORD dwWritten = 0;
        const int len   = WideCharToMultiByte(CP_UTF8, 0, szLine, -1, narrowLine, sizeof(narrowLine), nullptr, nullptr);
        if (len > 1)
        {
            WriteFile(m_hFile, narrowLine, len - 1, &dwWritten, NULL);
        }
    };

    const auto address = static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(pBuffer));
    int offset         = mu_swprintf(szLine, L"0x%08llX : ", address);
    const auto* bytes  = static_cast<const BYTE*>(pBuffer);

    for (int i = 0; i < iSize; i++)
    {
        offset += mu_swprintf(szLine + offset, L"%02X", bytes[i]);
        if (i == 0 || i >= iSize - 1)
        {
            continue;
        }
        if (i % 16 == 15)
        {
            offset += mu_swprintf(szLine + offset, L"\r\n");
            flushLine();
            offset = mu_swprintf(szLine, L"           : ");
        }
        else if (i % 4 == 3)
        {
            offset += mu_swprintf(szLine + offset, L" ");
        }
    }

    offset += mu_swprintf(szLine + offset, L"\r\n");
    flushLine();
}

void CErrorReport::AddSeparator(void)
{
    Write(L"-------------------------------------------------------------------------------------\r\n");
}

void CErrorReport::WriteLogBegin(void)
{
    Write(L"###### Log Begin ######\r\n");
}

void CErrorReport::WriteCurrentTime(BOOL bLineShift)
{
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    const wchar_t* lineSuffix = bLineShift ? L"\r\n" : L"";
    this->Write(L"%4d/%02d/%02d %02d:%02d%ls", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, lineSuffix);
}

void CErrorReport::WriteSystemInfo(ER_SystemInfo* si)
{
    if (si == nullptr)
    {
        return;
    }

    const uint64_t memoryMiB = si->m_iMemorySize / BYTES_PER_MIB;
    Write(L"<System information>\r\n");
    Write(L"OS \t\t\t: %ls\r\n", si->m_lpszOS);
    Write(L"CPU \t\t\t: %ls\r\n", si->m_lpszCPU);
    Write(L"RAM \t\t\t: %lluMB\r\n", static_cast<unsigned long long>(memoryMiB));
    AddSeparator();
    Write(L"Direct-X \t\t: %ls\r\n", si->m_lpszDxVersion);
}

void CErrorReport::WriteOpenGLInfo(void)
{
    if (auto write = Core::Diagnostics::CurrentHost().graphics)
        write(*this);
}

void CErrorReport::WriteFontInfo(void)
{
    Write(L"<UI font>\r\nSource\t\t: bundled Noto Sans CJK / Liberation Sans outlines; MU Grid 16 fallback\r\n");
}

// ---- Win32 crash-report system info -----------------------------------------
// IME / sound-card / OS / CPU / DirectX details for the crash log. These pull in
// DirectX and other Win32 APIs and are only invoked from the Windows entry point
// (Winmain), so guard the whole section off on non-Windows (issue #462).
#ifdef _WIN32

void CErrorReport::WriteImeInfo(HWND hWnd)
{
    wchar_t lpszTemp[256] = {};
    Write(L"<IME information>\r\n");

    HIMC hImc = ImmGetContext(hWnd);
    if (hImc)
    {
        HKL hKl = GetKeyboardLayout(0);
        lpszTemp[0] = L'\0';
        ImmGetDescription(hKl, lpszTemp, 256);
        lpszTemp[255] = L'\0';
        Write(L"IME Name\t\t: %ls\r\n", lpszTemp);
        lpszTemp[0] = L'\0';
        ImmGetIMEFileName(hKl, lpszTemp, 256);
        lpszTemp[255] = L'\0';
        Write(L"IME File Name\t\t: %ls\r\n", lpszTemp);
        ImmReleaseContext(hWnd, hImc);
    }
    lpszTemp[0] = L'\0';
    GetKeyboardLayoutName(lpszTemp);
    lpszTemp[255] = L'\0';
    Write(L"Keyboard type\t\t: %ls\r\n", lpszTemp);
}

typedef struct tagER_SOUNDDEVICE
{
    wchar_t szGuid[64];
    wchar_t szDeviceName[128];
    wchar_t szDriverName[128];
} ER_SOUNDDEVICEINFO;

typedef struct tagSOUNDDEVICEENUM
{
    enum
    {
        MAX_DEVICENUM = 20
    };
    tagSOUNDDEVICEENUM() : infoSoundDevice{}, nDeivceCount(0) {}
    ER_SOUNDDEVICEINFO infoSoundDevice[MAX_DEVICENUM];
    size_t             nDeivceCount;

    tagER_SOUNDDEVICE& operator[](size_t p) { return infoSoundDevice[p < MAX_DEVICENUM ? p : (MAX_DEVICENUM - 1)]; }
    tagER_SOUNDDEVICE& GetNextDevice()
    {
        return infoSoundDevice[nDeivceCount < MAX_DEVICENUM ? nDeivceCount : (MAX_DEVICENUM - 1)];
    }
} ER_SOUNDDEVICEENUMINFO;

INT_PTR CALLBACK DSoundEnumCallback(GUID* pGUID, LPWSTR strDesc, LPWSTR strDrvName, VOID* pContext)
{
    if (pContext == nullptr)
    {
        return FALSE;
    }

    auto* pSoundDeviceEnumInfo = static_cast<ER_SOUNDDEVICEENUMINFO*>(pContext);
    if (pSoundDeviceEnumInfo->nDeivceCount >= ER_SOUNDDEVICEENUMINFO::MAX_DEVICENUM)
    {
        return FALSE;
    }

    if (pGUID)
    {
        auto& dev = pSoundDeviceEnumInfo->GetNextDevice();
        constexpr size_t deviceNameCap = sizeof(dev.szDeviceName) / sizeof(dev.szDeviceName[0]);
        constexpr size_t driverNameCap = sizeof(dev.szDriverName) / sizeof(dev.szDriverName[0]);
        wcsncpy(dev.szDeviceName, strDesc ? strDesc : L"", deviceNameCap - 1);
        dev.szDeviceName[deviceNameCap - 1] = L'\0';
        wcsncpy(dev.szDriverName, strDrvName ? strDrvName : L"", driverNameCap - 1);
        dev.szDriverName[driverNameCap - 1] = L'\0';
        pSoundDeviceEnumInfo->nDeivceCount++;
    }
    return TRUE;
}

BOOL GetFileVersion(wchar_t* lpszFileName, WORD* pwVersion);

void CErrorReport::WriteSoundCardInfo(void)
{
    ER_SOUNDDEVICEENUMINFO sdi;
    DirectSoundEnumerate((LPDSENUMCALLBACK)DSoundEnumCallback, &sdi);

    if (sdi.nDeivceCount > 0)
    {
        Write(L"<Sound card information>\r\n");
    }
    else
    {
        Write(L"No sound card found.\r\n");
        return;
    }

    const size_t deviceLimit = (sdi.nDeivceCount < ER_SOUNDDEVICEENUMINFO::MAX_DEVICENUM)
                                   ? sdi.nDeivceCount
                                   : ER_SOUNDDEVICEENUMINFO::MAX_DEVICENUM;
    for (size_t i = 0; i < deviceLimit; ++i)
    {
        Write(L"Sound Card \t\t: %ls\r\n", sdi.infoSoundDevice[i].szDeviceName);

        wchar_t sysDir[MAX_PATH]         = {};
        wchar_t lpszBuffer[MAX_PATH * 2] = {};
        GetSystemDirectory(sysDir, MAX_PATH);
        sysDir[MAX_PATH - 1] = L'\0';
        swprintf(lpszBuffer, sizeof(lpszBuffer) / sizeof(lpszBuffer[0]), L"%ls\\drivers\\%ls", sysDir,
                 sdi.infoSoundDevice[i].szDriverName);
        lpszBuffer[(sizeof(lpszBuffer) / sizeof(lpszBuffer[0])) - 1] = L'\0';
        WORD wVersion[4] = {0, 0, 0, 0};
        GetFileVersion(lpszBuffer, wVersion);

        Write(L"Sound Card Driver\t: %ls (%d.%d.%d.%d)\r\n", sdi.infoSoundDevice[i].szDriverName, wVersion[0],
              wVersion[1], wVersion[2], wVersion[3]);
    }

    AddSeparator();
}

static void AppendOsText(ER_SystemInfo* si, const wchar_t* suffix)
{
    if (si == nullptr || suffix == nullptr)
    {
        return;
    }

    const size_t curLen = wcsnlen(si->m_lpszOS, MAX_LENGTH_OSINFO - 1);
    if (curLen >= MAX_LENGTH_OSINFO - 1)
    {
        return;
    }

    wcsncpy(si->m_lpszOS + curLen, suffix, MAX_LENGTH_OSINFO - 1 - curLen);
    si->m_lpszOS[MAX_LENGTH_OSINFO - 1] = L'\0';
}

static void AppendWin2000Edition(ER_SystemInfo* si)
{
    HKEY hKey = NULL;
    const LONG openResult = RegOpenKeyEx(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\ProductOptions", 0,
                                         KEY_QUERY_VALUE, &hKey);
    if (openResult != ERROR_SUCCESS)
    {
        return;
    }

    wchar_t productType[256] = {};
    DWORD   dwType           = 0;
    DWORD   dwBufLen         = sizeof(productType) - sizeof(wchar_t);
    const LONG queryResult   = RegQueryValueEx(hKey, L"ProductType", NULL, &dwType, (LPBYTE)productType, &dwBufLen);
    RegCloseKey(hKey);

    if (queryResult != ERROR_SUCCESS || (dwType != REG_SZ && dwType != REG_EXPAND_SZ))
    {
        return;
    }

    productType[(sizeof(productType) / sizeof(productType[0])) - 1] = L'\0';
    if (lstrcmpi(L"WINNT", productType) == 0)
    {
        AppendOsText(si, L"Professional ");
    }
    else if (lstrcmpi(L"LANMANNT", productType) == 0)
    {
        AppendOsText(si, L"Server ");
    }
    else if (lstrcmpi(L"SERVERNT", productType) == 0)
    {
        AppendOsText(si, L"Advanced Server ");
    }
}

static int FormatLegacyOsName(const OSVERSIONINFO& osi, ER_SystemInfo* si)
{
    if (osi.dwMajorVersion == 3 && osi.dwMinorVersion == 51)
    {
        wcscpy(si->m_lpszOS, L"Windows NT 3.51 ");
        return 0;
    }

    if (osi.dwMajorVersion == 4 && osi.dwMinorVersion == 0)
    {
        if (osi.dwPlatformId == VER_PLATFORM_WIN32_NT)
        {
            wcscpy(si->m_lpszOS, L"Windows NT 4.0 ");
            return 0;
        }
        if (osi.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS)
        {
            wcscpy(si->m_lpszOS, L"Windows 95 ");
            if (osi.szCSDVersion[1] == L'C' || osi.szCSDVersion[1] == L'B')
            {
                AppendOsText(si, L"OSR2 ");
            }
            return 1;
        }
        return 0;
    }

    if (osi.dwMajorVersion == 4 && osi.dwMinorVersion == 10)
    {
        wcscpy(si->m_lpszOS, L"Windows 98 ");
        if (osi.szCSDVersion[1] == L'A')
        {
            AppendOsText(si, L"SE ");
        }
        return 1;
    }

    if (osi.dwMajorVersion == 4 && osi.dwMinorVersion == 90)
    {
        wcscpy(si->m_lpszOS, L"Windows Me ");
        return 1;
    }

    if (osi.dwMajorVersion == 5 && osi.dwMinorVersion == 0)
    {
        wcscpy(si->m_lpszOS, L"Windows 2000 ");
        AppendWin2000Edition(si);
        return 0;
    }

    if (osi.dwMajorVersion == 5 && osi.dwMinorVersion == 1)
    {
        wcscpy(si->m_lpszOS, L"Windows XP ");
    }
    else if (osi.dwMajorVersion == 5 && osi.dwMinorVersion == 2)
    {
        wcscpy(si->m_lpszOS, L"Windows 2003 family ");
    }
    return 0;
}

static void FormatModernOsName(const OSVERSIONINFO& osi, ER_SystemInfo* si)
{
    if (osi.dwMajorVersion == 6)
    {
        switch (osi.dwMinorVersion)
        {
            case 0:
                wcscpy(si->m_lpszOS, L"Windows Vista ");
                return;
            case 1:
                wcscpy(si->m_lpszOS, L"Windows 7 ");
                return;
            case 2:
                wcscpy(si->m_lpszOS, L"Windows 8 ");
                return;
            case 3:
                wcscpy(si->m_lpszOS, L"Windows 8.1 ");
                return;
            default:
                break;
        }
    }

    if (osi.dwMajorVersion == 10 && osi.dwMinorVersion == 0)
    {
        wcscpy(si->m_lpszOS, (osi.dwBuildNumber >= 22000) ? L"Windows 11 " : L"Windows 10 ");
        return;
    }

    mu_swprintf(si->m_lpszOS, L"Windows %lu.%lu ", static_cast<unsigned long>(osi.dwMajorVersion),
                static_cast<unsigned long>(osi.dwMinorVersion));
    si->m_lpszOS[MAX_LENGTH_OSINFO - 1] = L'\0';
}

void GetOSVersion(ER_SystemInfo* si)
{
    if (si == nullptr)
    {
        return;
    }

    OSVERSIONINFO osiOne       = {};
    osiOne.dwOSVersionInfoSize = sizeof(OSVERSIONINFO);
    GetVersionEx(&osiOne);

    mu_swprintf(si->m_lpszOS, L"Unknown %lu.%lu ", static_cast<unsigned long>(osiOne.dwMajorVersion),
                static_cast<unsigned long>(osiOne.dwMinorVersion));
    si->m_lpszOS[MAX_LENGTH_OSINFO - 1] = L'\0';

    int buildNumberType = 0;
    if (osiOne.dwMajorVersion >= 6)
    {
        FormatModernOsName(osiOne, si);
    }
    else
    {
        buildNumberType = FormatLegacyOsName(osiOne, si);
    }

    wchar_t lpszTemp[256] = {};
    if (buildNumberType == 1)
    {
        mu_swprintf(lpszTemp, L"Build %u.%u.%u ", static_cast<unsigned>(HIBYTE(HIWORD(osiOne.dwBuildNumber))),
                    static_cast<unsigned>(LOBYTE(HIWORD(osiOne.dwBuildNumber))),
                    static_cast<unsigned>(LOWORD(osiOne.dwBuildNumber)));
    }
    else
    {
        mu_swprintf(lpszTemp, L"Build %lu ", static_cast<unsigned long>(osiOne.dwBuildNumber));
    }
    AppendOsText(si, lpszTemp);

    constexpr size_t csdCap  = sizeof(osiOne.szCSDVersion) / sizeof(osiOne.szCSDVersion[0]);
    osiOne.szCSDVersion[csdCap - 1] = L'\0';
    swprintf(lpszTemp, sizeof(lpszTemp) / sizeof(lpszTemp[0]), L"(%ls)", osiOne.szCSDVersion);
    lpszTemp[(sizeof(lpszTemp) / sizeof(lpszTemp[0])) - 1] = L'\0';
    AppendOsText(si, lpszTemp);
}

// NOTE:
// The original implementation of GetCPUFrequency and GetCPUInfo relied on
// MSVC inline assembly (cpuid/rdtsc) and 32-bit affinity mask types, which
// are not portable and fail to compile under MinGW/GCC. For the purposes of
// error reporting on this toolchain, a simplified, portable implementation
// is sufficient.

__int64 GetCPUFrequency(unsigned int uiMeasureMSecs)
{
    (void)uiMeasureMSecs;  // unused on this platform

    // High‑resolution CPU frequency measurement is handled elsewhere
    // (see Utilities/CpuUsage.cpp). Here we return 0 to indicate that
    // a specific CPU MHz value is not available in this build.
    return 0;
}

void GetCPUInfo(ER_SystemInfo* si)
{
    if (si == nullptr || si->m_lpszCPU == nullptr)
        return;

    wcscpy(si->m_lpszCPU, L"Unknown CPU");
}

typedef HRESULT(WINAPI* DIRECTDRAWCREATE)(GUID*, LPDIRECTDRAW*, IUnknown*);
typedef HRESULT(WINAPI* DIRECTDRAWCREATEEX)(GUID*, VOID**, REFIID, IUnknown*);
typedef HRESULT(WINAPI* DIRECTINPUTCREATE)(HINSTANCE, DWORD, LPDIRECTINPUT*, IUnknown*);

static DWORD ProbeDirectDrawAndInput(HINSTANCE hDDrawDLL, LPDIRECTDRAW* outDDraw)
{
    auto directDrawCreate = (DIRECTDRAWCREATE)GetProcAddress(hDDrawDLL, "DirectDrawCreate");
    if (directDrawCreate == NULL)
    {
        __TraceF(TEXT("===> Couldn't LoadLibrary DDraw\r\n"));
        return 0;
    }

    LPDIRECTDRAW pDDraw = NULL;
    if (FAILED(directDrawCreate(NULL, &pDDraw, NULL)))
    {
        __TraceF(TEXT("===> Couldn't create DDraw\r\n"));
        return 0;
    }

    LPDIRECTDRAW2 pDDraw2 = NULL;
    if (FAILED(pDDraw->QueryInterface(IID_IDirectDraw2, (VOID**)&pDDraw2)))
    {
        pDDraw->Release();
        __TraceF(TEXT("===> Couldn't QI DDraw2\r\n"));
        return 0x100;
    }
    pDDraw2->Release();

    HINSTANCE hDInputDLL = LoadLibrary(L"DINPUT.DLL");
    if (hDInputDLL == NULL)
    {
        __TraceF(TEXT("===> Couldn't LoadLibrary DInput\r\n"));
        pDDraw->Release();
        return 0x200;
    }

    auto directInputCreate = (DIRECTINPUTCREATE)GetProcAddress(hDInputDLL, "DirectInputCreateA");
    FreeLibrary(hDInputDLL);
    if (directInputCreate == NULL)
    {
        pDDraw->Release();
        __TraceF(TEXT("===> Couldn't GetProcAddress DInputCreate\r\n"));
        return 0x200;
    }

    *outDDraw = pDDraw;
    return 0x300;
}

static DWORD ProbeDirectDrawSurfaces(LPDIRECTDRAW pDDraw)
{
    if (FAILED(pDDraw->SetCooperativeLevel(NULL, DDSCL_NORMAL)))
    {
        __TraceF(TEXT("===> Couldn't Set coop level\r\n"));
        return 0;
    }

    DDSURFACEDESC ddsd  = {};
    ddsd.dwSize         = sizeof(ddsd);
    ddsd.dwFlags        = DDSD_CAPS;
    ddsd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;

    LPDIRECTDRAWSURFACE pSurf = NULL;
    if (FAILED(pDDraw->CreateSurface(&ddsd, &pSurf, NULL)))
    {
        __TraceF(TEXT("===> Couldn't CreateSurface\r\n"));
        return 0;
    }

    LPDIRECTDRAWSURFACE3 pSurf3 = NULL;
    if (FAILED(pSurf->QueryInterface(IID_IDirectDrawSurface3, (VOID**)&pSurf3)))
    {
        pSurf->Release();
        return 0x300;
    }
    pSurf3->Release();

    LPDIRECTDRAWSURFACE4 pSurf4 = NULL;
    if (FAILED(pSurf->QueryInterface(IID_IDirectDrawSurface4, (VOID**)&pSurf4)))
    {
        pSurf->Release();
        return 0x500;
    }
    pSurf4->Release();
    pSurf->Release();
    return 0x600;
}

static DWORD ProbeDirectMusicAndDDraw7(HINSTANCE hDDrawDLL)
{
    LPDIRECTMUSIC pDMusic  = NULL;
    const HRESULT hrCoInit = CoInitialize(NULL);
    const HRESULT hrMusic  = CoCreateInstance(CLSID_DirectMusic, NULL, CLSCTX_INPROC_SERVER, IID_IDirectMusic,
                                              (VOID**)&pDMusic);
    if (FAILED(hrMusic))
    {
        if (SUCCEEDED(hrCoInit))
        {
            CoUninitialize();
        }
        __TraceF(TEXT("===> Couldn't create CLSID_DirectMusic\r\n"));
        return 0x600;
    }

    pDMusic->Release();
    if (SUCCEEDED(hrCoInit))
    {
        CoUninitialize();
    }

    auto directDrawCreateEx = (DIRECTDRAWCREATEEX)GetProcAddress(hDDrawDLL, "DirectDrawCreateEx");
    if (directDrawCreateEx == NULL)
    {
        return 0x601;
    }

    LPDIRECTDRAW7 pDD7 = NULL;
    if (FAILED(directDrawCreateEx(NULL, (VOID**)&pDD7, IID_IDirectDraw7, NULL)))
    {
        return 0x601;
    }
    pDD7->Release();
    return 0x700;
}

static DWORD ProbeDirect3D8And9()
{
    HINSTANCE hD3D8DLL = LoadLibrary(L"D3D8.DLL");
    if (hD3D8DLL == NULL)
    {
        return 0x700;
    }

    HINSTANCE hD3D9DLL = LoadLibrary(L"D3D9.DLL");
    if (hD3D9DLL == NULL)
    {
        FreeLibrary(hD3D8DLL);
        return 0x800;
    }

    FreeLibrary(hD3D9DLL);
    FreeLibrary(hD3D8DLL);
    return 0x900;
}

DWORD GetDXVersion()
{
    HINSTANCE hDDrawDLL = LoadLibrary(L"DDRAW.DLL");
    if (hDDrawDLL == NULL)
    {
        return 0;
    }

    LPDIRECTDRAW pDDraw = NULL;
    DWORD dwDXVersion   = ProbeDirectDrawAndInput(hDDrawDLL, &pDDraw);
    if (dwDXVersion < 0x300 || pDDraw == NULL)
    {
        FreeLibrary(hDDrawDLL);
        return dwDXVersion;
    }

    dwDXVersion = ProbeDirectDrawSurfaces(pDDraw);
    pDDraw->Release();
    if (dwDXVersion < 0x600)
    {
        FreeLibrary(hDDrawDLL);
        return dwDXVersion;
    }

    dwDXVersion = ProbeDirectMusicAndDDraw7(hDDrawDLL);
    FreeLibrary(hDDrawDLL);
    if (dwDXVersion < 0x700)
    {
        return dwDXVersion;
    }

    return ProbeDirect3D8And9();
}

void GetSystemInfo(ER_SystemInfo* si)
{
    if (si == nullptr)
    {
        return;
    }

    ZeroMemory(si, sizeof(ER_SystemInfo));

    // CPU
    GetCPUInfo(si);

    // Memory
    MEMORYSTATUSEX ms = {};
    ms.dwLength       = sizeof(MEMORYSTATUSEX);
    if (GlobalMemoryStatusEx(&ms))
    {
        si->m_iMemorySize = static_cast<uint64_t>(ms.ullTotalPhys);
    }

    // OS
    GetOSVersion(si);

    // DX
    const DWORD dwDX = GetDXVersion();
    mu_swprintf(si->m_lpszDxVersion, L"Direct-X %lu.%lu", static_cast<unsigned long>(dwDX >> 8),
                static_cast<unsigned long>(dwDX & 0xFF));
}

#else  // ---- non-Windows ----------------------------------------------------

#include <sys/utsname.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "Core/Utilities/PlatformInfo.h"  // Core::Platform::GetOSDistroName

// IME is a Windows input service; there is nothing to report elsewhere.
void CErrorReport::WriteImeInfo(HWND /*hWnd*/) {}

// Audio runs through SDL; the DirectSound device enumeration has no equivalent.
void CErrorReport::WriteSoundCardInfo(void)
{
    Write(L"<Sound device information>\r\n");
    Write(L"Description \t\t: SDL audio\r\n");
}

static void ReadLinuxCpuModel(ER_SystemInfo* si)
{
    mu_swprintf(si->m_lpszCPU, L"Unknown");
    FILE* f = std::fopen("/proc/cpuinfo", "r");
    if (f == nullptr)
    {
        return;
    }

    char line[256] = {0};
    while (std::fgets(line, sizeof(line), f) != nullptr)
    {
        if (std::strncmp(line, "model name", 10) != 0)
        {
            continue;
        }
        const char* value = std::strchr(line, ':');
        if (value == nullptr)
        {
            break;
        }
        ++value;
        while (*value == ' ' || *value == '\t')
        {
            ++value;
        }
        char name[MAX_LENGTH_CPUNAME] = {0};
        std::strncpy(name, value, sizeof(name) - 1);
        if (char* nl = std::strchr(name, '\n'))
        {
            *nl = '\0';
        }
        MultiByteToWideChar(CP_UTF8, 0, name, -1, si->m_lpszCPU, MAX_LENGTH_CPUNAME);
        break;
    }
    std::fclose(f);
}

static void ReadLinuxOsInfo(ER_SystemInfo* si)
{
    struct utsname un{};
    if (::uname(&un) != 0)
    {
        mu_swprintf(si->m_lpszOS, L"Unknown");
        return;
    }

    constexpr size_t KernelBufSize = sizeof(un.sysname) + sizeof(un.release) + 2;
    char             kernel[KernelBufSize] = {0};
    std::snprintf(kernel, sizeof(kernel), "%s %s", un.sysname, un.release);

    wchar_t kernelW[KernelBufSize] = {0};
    MultiByteToWideChar(CP_UTF8, 0, kernel, -1, kernelW, static_cast<int>(KernelBufSize));

    const std::wstring distro = Core::Platform::GetOSDistroName();
    const std::wstring osLine = distro.empty() ? std::wstring(kernelW) : distro + L" (" + kernelW + L")";
    wcsncpy(si->m_lpszOS, osLine.c_str(), MAX_LENGTH_OSINFO - 1);
    si->m_lpszOS[MAX_LENGTH_OSINFO - 1] = L'\0';
}

void GetSystemInfo(ER_SystemInfo* si)
{
    if (si == nullptr)
    {
        return;
    }

    ZeroMemory(si, sizeof(ER_SystemInfo));

    // CPU: the first "model name" entry of /proc/cpuinfo.
    ReadLinuxCpuModel(si);

    // Memory: physical RAM in bytes (64-bit, no INT_MAX clamp).
    const long pages    = ::sysconf(_SC_PHYS_PAGES);
    const long pageSize = ::sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && pageSize > 0)
    {
        si->m_iMemorySize = static_cast<uint64_t>(pages) * static_cast<uint64_t>(pageSize);
    }

    // OS: distro (if any) plus the full kernel name and release.
    ReadLinuxOsInfo(si);

    // No DirectX off Windows; rendering is OpenGL.
    mu_swprintf(si->m_lpszDxVersion, L"none (OpenGL)");
}
#endif  // _WIN32 (Win32 crash-report system info)
