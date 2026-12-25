// Responsibility: Platform-aware NativeAOT client library filename and dlopen candidate resolution.
// Entry: DotNetBridge::GetClientLibraryFileName, DotNetBridge::BuildClientLibraryCandidates.
// Collaborators: Included by Dotnet/Connection.h and host-side unit tests.
// Invariants: iOS tries @rpath first, then <executableDir>/Frameworks/, then bare filename;
// non-iOS platforms preserve their existing filename and search order unchanged.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace DotNetBridge
{
enum class ClientLibraryPlatform
{
    Windows,
    iOS,
    macOS,
    Android,
    HarmonyOS,
    Linux,
};

constexpr const char* GetClientLibraryFileName(ClientLibraryPlatform platform) noexcept
{
    switch (platform)
    {
    case ClientLibraryPlatform::Windows:
        return "MUnique.Client.Library.dll";
    case ClientLibraryPlatform::iOS:
        return "libMUnique.Client.Library.dylib";
    case ClientLibraryPlatform::macOS:
        return "MUnique.Client.Library.dylib";
    case ClientLibraryPlatform::Android:
    case ClientLibraryPlatform::HarmonyOS:
        return "libMUnique.Client.Library.so";
    case ClientLibraryPlatform::Linux:
        return "MUnique.Client.Library.so";
    }
    return "MUnique.Client.Library.so";
}

inline std::vector<std::string> BuildClientLibraryCandidates(
    ClientLibraryPlatform platform,
    std::string_view executablePath)
{
    const std::string fileName = GetClientLibraryFileName(platform);
    std::vector<std::string> candidates;
    if (platform == ClientLibraryPlatform::Windows)
    {
        candidates.push_back(fileName);
        return candidates;
    }

    const std::string_view::size_type slash = executablePath.find_last_of('/');
    const bool hasDirectory = (slash != std::string_view::npos);
    const std::string executableDir =
        hasDirectory ? std::string(executablePath.substr(0, slash + 1)) : std::string();

    if (platform == ClientLibraryPlatform::iOS)
    {
        candidates.push_back(std::string("@rpath/") + fileName);
        if (hasDirectory)
        {
            candidates.push_back(executableDir + "Frameworks/" + fileName);
        }
        candidates.push_back(fileName);
        return candidates;
    }

    if (hasDirectory)
    {
        candidates.push_back(executableDir + fileName);
    }
    candidates.push_back(fileName);
    return candidates;
}
}  // namespace DotNetBridge
