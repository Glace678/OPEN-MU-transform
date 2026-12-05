#include "stdafx.h"
#include "RenderConfig.h"
#include "Data/GameConfig/GameConfigConstants.h"
#include "Core/Platform/PlatformDetect.h"
#include "Core/Platform/WinCompat.h"
#include "Core/Platform/WinIni.h"
#include <cwchar>
#include <filesystem>
#include <utility>
#include <SDL3/SDL_stdinc.h>

bool g_CoreProfile = !MU_PLATFORM_MOBILE && CfgDefaults::CfgDefaultCoreProfile;

// See RenderConfig.h -- 0 = no cap.
int g_MaxGLVersionMajor = 0;
int g_MaxGLVersionMinor = 0;

// -1.0f = alpha test disabled; matches AlphaTestEnable's initial false state in ZzzOpenglUtil.cpp.
float g_AlphaRef = -1.0f;
// Matches BeginOpengl()'s default glAlphaFunc(GL_GREATER, 0.25f).
float g_AlphaFuncRef = 0.25f;

// Matches GL_CURRENT_COLOR's own default (opaque white).
float g_CurrentColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// See RenderConfig.h -- matches EnableVSync()'s unconditional call at boot.
bool g_VSyncEnabled = true;

// See RenderConfig.h -- opt-in until the reordering has been confirmed by eye.
bool g_SortParticleDraws = false;
bool g_HDRemaster = CfgDefaults::CfgDefaultHDRemaster;
int  g_HDRemasterTextureScale = CfgDefaults::CfgDefaultHDRemasterTextureScale;
bool g_HDRemasterPrewarm = CfgDefaults::CfgDefaultHDRemasterPrewarm;

namespace
{
std::wstring RenderConfigPath()
{
    constexpr std::size_t kMaxExecutablePath = 32768;
    std::wstring executablePath(4096, L'\0');
    while (executablePath.size() <= kMaxExecutablePath)
    {
        const DWORD length = GetModuleFileNameW(nullptr, executablePath.data(), static_cast<DWORD>(executablePath.size()));
        if (length == 0)
            return {};
        if (length < executablePath.size() - 1)
        {
            executablePath.resize(length);
            const auto separator = executablePath.find_last_of(L"\\/");
            return (separator == std::wstring::npos) ? std::wstring{} :
                   executablePath.substr(0, separator + 1) + L"config.ini";
        }
        executablePath.resize(executablePath.size() * 2);
    }
    return {};
}
}

void InitRenderConfig()
{
    std::wstring configPathWide = RenderConfigPath();
    if (const char* overridePath = SDL_getenv("MU_CONFIG_FILE"))
    {
        const auto candidate = std::filesystem::u8path(overridePath);
        if (candidate.is_absolute())
        {
            const int length = MultiByteToWideChar(CP_UTF8, 0, overridePath, -1, nullptr, 0);
            if (length > 0)
            {
                std::wstring overrideWide(static_cast<std::size_t>(length), L'\0');
                if (MultiByteToWideChar(CP_UTF8, 0, overridePath, -1, overrideWide.data(), length) == length)
                {
                    overrideWide.pop_back();
                    configPathWide = std::move(overrideWide);
                }
            }
        }
    }

    // Do not accidentally load an unrelated working-directory config when
    // the platform cannot resolve the executable and no override was given.
    if (configPathWide.empty())
        return;

    int coreProfile = GetPrivateProfileIntW(CfgSections::CfgSectionRender, CfgKeys::CfgKeyCoreProfile,
                                            CfgDefaults::CfgDefaultCoreProfile ? 1 : 0, configPathWide.c_str());
    g_CoreProfile   = (coreProfile != 0);
#if MU_PLATFORM_MOBILE || defined(SDL_PLATFORM_IOS)
    // Mobile GPUs expose OpenGL ES 3.0, never a desktop core profile.
    g_CoreProfile = false;
#endif

    // GLP-08: "major.minor" (e.g. "4.3"), or empty/unparseable = no cap.
    wchar_t maxGLVersion[16] = {};
    GetPrivateProfileStringW(CfgSections::CfgSectionRender, CfgKeys::CfgKeyMaxGLVersion,
                             CfgDefaults::CfgDefaultMaxGLVersion, maxGLVersion,
                             (DWORD)(sizeof(maxGLVersion) / sizeof(maxGLVersion[0])), configPathWide.c_str());
    g_MaxGLVersionMajor = g_MaxGLVersionMinor = 0;
    int maxMajor = 0, maxMinor = 0;
    if (swscanf(maxGLVersion, L"%d.%d", &maxMajor, &maxMinor) == 2 && maxMajor > 0)
    {
        g_MaxGLVersionMajor = maxMajor;
        g_MaxGLVersionMinor = maxMinor;
    }

    int sortParticleDraws =
        GetPrivateProfileIntW(CfgSections::CfgSectionRender, CfgKeys::CfgKeySortParticleDraws,
                              CfgDefaults::CfgDefaultSortParticleDraws ? 1 : 0, configPathWide.c_str());
    g_SortParticleDraws = (sortParticleDraws != 0);

    g_HDRemaster = GetPrivateProfileIntW(CfgSections::CfgSectionRender, CfgKeys::CfgKeyHDRemaster,
                                        CfgDefaults::CfgDefaultHDRemaster ? 1 : 0, configPathWide.c_str()) != 0;
    const auto textureScale = GetPrivateProfileIntW(CfgSections::CfgSectionRender, CfgKeys::CfgKeyHDRemasterTextureScale,
                                                     CfgDefaults::CfgDefaultHDRemasterTextureScale, configPathWide.c_str());
    g_HDRemasterTextureScale = (textureScale == 2 || textureScale == 4)
                                   ? static_cast<int>(textureScale)
                                   : CfgDefaults::CfgDefaultHDRemasterTextureScale;
    g_HDRemasterPrewarm = GetPrivateProfileIntW(CfgSections::CfgSectionRender, CfgKeys::CfgKeyHDRemasterPrewarm,
                                               CfgDefaults::CfgDefaultHDRemasterPrewarm ? 1 : 0,
                                               configPathWide.c_str()) != 0;
}

void BuildPerspectiveProjection(float f, float aspect, float zNear, float zFar, float out[16])
{
    out[0]  = f / aspect;
    out[1]  = 0.f;
    out[2]  = 0.f;
    out[3]  = 0.f;
    out[4]  = 0.f;
    out[5]  = f;
    out[6]  = 0.f;
    out[7]  = 0.f;
    out[8]  = 0.f;
    out[9]  = 0.f;
    out[11] = -1.f;
    out[12] = 0.f;
    out[13] = 0.f;
    out[15] = 0.f;

    out[10] = (zFar + zNear) / (zNear - zFar);
    out[14] = (2.f * zFar * zNear) / (zNear - zFar);
}
