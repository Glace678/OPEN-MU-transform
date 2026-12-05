#include "Render/HD/HDClientAsset.h"

#include "Core/Platform/PathResolve.h"
#include "Core/Platform/WinNls.h"
#include "Render/Core/RenderConfig.h"
#include "Render/RHI/RHI.h"

#include <algorithm>
#include <bit>
#include <fstream>
#include <new>
#include <utility>

namespace Render::HD
{
std::filesystem::path SourcePath(const std::wstring& logicalPath)
{
#ifdef _WIN32
    return std::filesystem::path(logicalPath);
#else
    const int required = WideCharToMultiByte(CP_UTF8, 0, logicalPath.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (required <= 0)
        return {};
    std::string utf8(static_cast<std::size_t>(required), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, logicalPath.c_str(), -1, utf8.data(), required, nullptr, nullptr) != required)
        return {};
    return std::filesystem::path(MuResolvePath(utf8.c_str()));
#endif
}

std::vector<std::uint8_t> ReadOriginal(const std::filesystem::path& path)
{
    constexpr std::streamoff kMaxAssetBytes = 128 * 1024 * 1024;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto bytes = file ? static_cast<std::streamoff>(file.tellg()) : 0;
    if (bytes <= 0 || bytes > kMaxAssetBytes)
        return {};

    try
    {
        std::vector<std::uint8_t> original(static_cast<std::size_t>(bytes));
        if (file.seekg(0).read(reinterpret_cast<char*>(original.data()), static_cast<std::streamsize>(bytes)))
            return original;
    }
    catch (const std::bad_alloc&)
    {
        return {};
    }
    return {};
}

mu::hd::Options DeviceOptions()
{
    // The bitmap loader uses POT storage. Keep both eager and lazy work on
    // the same device bound and below any padding the GPU cannot allocate.
    const int limit = std::min(kMaxTextureDimension, RHI::GetCaps().maxTextureSize);
    const int powerOfTwoLimit = (limit > 0) ? static_cast<int>(std::bit_floor(static_cast<unsigned>(limit))) : 0;
    return {g_HDRemasterTextureScale, powerOfTwoLimit};
}

std::optional<std::vector<std::uint8_t>> TryRemaster(mu::hd::AssetKind kind,
                                                     const std::filesystem::path& source,
                                                     std::span<const std::uint8_t> original)
{
    if (!g_HDRemaster)
        return std::nullopt;

    auto options = DeviceOptions();
    if (options.maxTextureDimension <= 0)
        return std::nullopt;

    try
    {
        auto installed = mu::hd::LoadRebuiltAsset(kind, source, original, options.maxTextureDimension);
        if (installed.packMounted)
            return std::move(installed.bytes);
        options.buildOnMiss = !mu::hd::BackgroundWarmupActive();
        if (mu::hd::IsTargetPath(source, kind))
            return mu::hd::ResolveAsset(kind, source, original, options);
        return std::nullopt;
    }
    catch (const std::exception&)
    {
        // A remaster/cache failure must never prevent the original load.
        return std::nullopt;
    }
}
}
