// 职责：按冷资源的实际文件大小，避免微小普通贴图的线程启动开销。
// 不变量：估计只决定在哪里解码，不改输出；显式线程数、高清重制或未知文件大小不受猜测限制。
#pragma once

#include "Render/Core/RenderConfig.h"
#include "Render/HD/HDClientAsset.h"
#include <filesystem>
#include <span>
#include <system_error>

namespace Render::Sprites
{
template<class Request, class Cold>
bool WorthParallelDecode(std::span<const Request> requests, Cold cold, std::size_t coldCount, unsigned workers)
{
    if (coldCount < 2 || workers == 1)
        return false;
    if (workers != 0 || coldCount >= 16 || g_HDRemaster)
        return true;

    // The caller already has full filenames. Stat only small automatic batches and stop at 128 KiB.
    constexpr std::uintmax_t threshold = 128 * 1024;
    std::uintmax_t remaining = threshold;
    for (std::size_t i = 0; i < requests.size(); ++i)
    {
        if (!cold(i))
            continue;
        auto filename = requests[i].filename;
        const auto dot = filename.find_last_of(L'.');
        if (dot == filename.npos || dot + 1 >= filename.size())
            return true;
        const auto c = filename[dot + 1];
        filename.replace(dot, filename.npos, c == L'j' || c == L'J' ? L".OZJ" : L".OZT");
        std::error_code error;
        const auto bytes = std::filesystem::file_size(Render::HD::SourcePath(filename), error);
        if (error || bytes >= remaining)
            return true;
        remaining -= bytes;
    }
    return false;
}
}
