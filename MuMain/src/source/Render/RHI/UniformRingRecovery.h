#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace RHI::Detail
{
enum class FenceResult { Complete, Pending, Failed };

struct UniformRingSkipState
{
    std::uint32_t bufferId           = 0;
    bool          replaceBeforeWrite = false;
    std::uint64_t lastFrameIndex     = 0;
    const void*   lastBytes          = nullptr;
    std::size_t   lastSizeBytes      = 0;
};

// GLP-10: only a live, non-pending-replacement ring whose cached same-frame
// bytes match the caller payload can skip EnsureRingCapacity, upload, and rebind.
// Guard std::memcmp when sizeBytes == 0 so a null pointer never causes UB.
inline bool CanSkipUniformUpload(const UniformRingSkipState& state,
                                 std::uint64_t currentFrameIndex,
                                 const void* data,
                                 std::size_t sizeBytes)
{
    if (state.bufferId == 0 || state.replaceBeforeWrite)
        return false;
    if (state.lastFrameIndex != currentFrameIndex || state.lastSizeBytes != sizeBytes)
        return false;
    return sizeBytes == 0 ||
           (state.lastBytes != nullptr && data != nullptr && std::memcmp(state.lastBytes, data, sizeBytes) == 0);
}

// Poll first; do at most one bounded wait. Only an explicit completion
// permits unsynchronised writes into a range from a previous frame.
template<class Wait> bool CanReuseUniformSegment(Wait wait)
{
    const auto poll = wait(false);
    return poll == FenceResult::Complete || (poll == FenceResult::Pending && wait(true) == FenceResult::Complete);
}

// GL reports a null map (no write occurred) and a false unmap (the store is
// corrupt) differently. In both cases submit the requested bytes *before*
// binding/caching the range. Only a corrupt store needs to be re-created.
template <class Map, class Unmap, class Orphan, class Upload>
void WriteMutableBufferRange(const void* data, std::size_t size, Map map, Unmap unmap, Orphan orphan, Upload upload)
{
    if (void* dst = map())
    {
        std::memcpy(dst, data, size);
        if (unmap())
            return;
        orphan();
    }
    upload();
}
}
