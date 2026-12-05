// Purpose: bounded copies into legacy packet UI text buffers.
// Entry points: CopyWideTrunc and AppendWideTrunc.
// Callers: main packet dispatch, guild packets and Castle Siege packets.
// Invariant: capacity includes the NUL terminator; never write past the fixed array.
// Units: capacities and copy lengths are counts of wchar_t elements.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cwchar>

namespace Network::Server::PacketText
{
template <size_t N> void CopyWideTrunc(wchar_t (&dst)[N], const wchar_t* src)
{
    static_assert(N > 0);
    if (src == nullptr)
    {
        dst[0] = L'\0';
        return;
    }
    const size_t copyLen = std::min<size_t>(N - 1, std::wcslen(src));
    std::wmemcpy(dst, src, copyLen);
    dst[copyLen] = L'\0';
}

template <size_t N> void AppendWideTrunc(wchar_t (&dst)[N], const wchar_t* src)
{
    static_assert(N > 0);
    if (src == nullptr)
    {
        return;
    }
    size_t dstLen = 0;
    while (dstLen < N && dst[dstLen] != L'\0')
    {
        ++dstLen;
    }
    if (dstLen >= N - 1)
    {
        dst[N - 1] = L'\0';
        return;
    }
    const size_t avail   = N - 1 - dstLen;
    const size_t copyLen = std::min<size_t>(avail, std::wcslen(src));
    std::wmemcpy(dst + dstLen, src, copyLen);
    dst[dstLen + copyLen] = L'\0';
}
}
