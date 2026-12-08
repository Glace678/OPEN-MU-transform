#pragma once

#include <cstddef>
#include <cstring>

namespace RHI::Detail
{
enum class FenceResult { Complete, Pending, Failed };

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
bool WriteMutableBufferRange(const void* data, std::size_t size, Map map, Unmap unmap, Orphan orphan, Upload upload)
{
    bool orphaned = false;
    if (void* dst = map())
    {
        std::memcpy(dst, data, size);
        if (unmap())
            return false;
        orphan();
        orphaned = true;
    }
    upload();
    return orphaned;
}
}
