// 职责：按冷资源的实际文件大小，避免微小普通贴图的线程启动开销。
// 不变量：估计只决定在哪里解码，不改输出；显式线程数、高清重制或未知文件大小不受猜测限制。
#pragma once

#include "Render/Core/RenderConfig.h"
#include "Render/HD/HDClientAsset.h"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>

namespace Render::Sprites
{
inline constexpr std::uintmax_t kParallelDecodeByteThreshold = 128 * 1024;

inline std::uintmax_t EstimateColdTextureWorkBytes(std::wstring filename)
{
    const auto dot = filename.find_last_of(L'.');
    if (dot == std::wstring::npos || dot + 1 >= filename.size())
        return 0;

    const wchar_t ext0   = filename[dot + 1];
    const bool    isJpeg = (ext0 == L'j' || ext0 == L'J');
    const auto    kind   = isJpeg ? mu::hd::AssetKind::Ozj : mu::hd::AssetKind::Ozt;
    filename.replace(dot, std::wstring::npos, isJpeg ? L".OZJ" : L".OZT");

    const auto sourcePath = Render::HD::SourcePath(filename);
    if (sourcePath.empty())
        return 0;

    std::error_code error;
    const auto      bytes = std::filesystem::file_size(sourcePath, error);
    if (error)
        return 0;

    if (!g_HDRemaster)
        return bytes;

    if (!mu::hd::IsTargetPath(sourcePath, kind) && !mu::hd::IsRebuiltAssetPath(sourcePath, kind))
        return bytes;

    const auto scale = static_cast<std::uintmax_t>((std::clamp)(g_HDRemasterTextureScale, 1, 4));
    return bytes * scale * scale;
}

template <class Request, class Cold>
bool WorthParallelDecode(std::span<const Request> requests, Cold cold, std::size_t coldCount, unsigned workers)
{
    if (coldCount < 2 || workers == 1)
        return false;
    if (workers != 0)
        return true;

    std::uintmax_t remaining = kParallelDecodeByteThreshold;
    for (std::size_t i = 0; i < requests.size(); ++i)
    {
        if (!cold(i))
            continue;
        const auto workBytes = EstimateColdTextureWorkBytes(requests[i].filename);
        if (workBytes >= remaining)
            return true;
        remaining -= workBytes;
    }
    return false;
}
}
