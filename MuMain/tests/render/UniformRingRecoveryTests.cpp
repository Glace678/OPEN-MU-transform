#include "doctest.h"
#include "Render/RHI/UniformRingRecovery.h"
#include <array>

using RHI::Detail::FenceResult;

TEST_CASE("A uniform range is reusable only after a positive GPU completion result")
{
    for (auto poll : {FenceResult::Complete, FenceResult::Pending, FenceResult::Failed})
    {
        for (auto wait : {FenceResult::Complete, FenceResult::Pending, FenceResult::Failed})
        {
            int calls = 0;
            const bool reusable = RHI::Detail::CanReuseUniformSegment([&](bool flush) {
                CHECK(flush == (calls != 0));
                ++calls;
                return flush ? wait : poll;
            });
            const bool expected = poll == FenceResult::Complete ||
                                  (poll == FenceResult::Pending && wait == FenceResult::Complete);
            CHECK(reusable == expected);
            CHECK(calls == (poll == FenceResult::Pending ? 2 : 1));
        }
    }
}

TEST_CASE("A uniform range contains the requested bytes even after a transient map or unmap failure")
{
    using Bytes = std::array<unsigned char, 4>;
    const Bytes next{11, 22, 33, 44};
    for (bool mapSucceeds : {false, true})
    {
        for (bool unmapSucceeds : {false, true})
        {
            Bytes range{1, 2, 3, 4};
            int unmaps = 0, orphans = 0, uploads = 0;
            RHI::Detail::WriteMutableUniformRange(
                next.data(), next.size(), [&] { return mapSucceeds ? range.data() : nullptr; },
                [&] {
                    ++unmaps;
                    if (!unmapSucceeds)
                        range.fill(0); // simulate the driver discarding the store
                    return unmapSucceeds;
                },
                [&] { ++orphans; },
                [&] {
                    CHECK(orphans == (mapSucceeds && !unmapSucceeds ? 1 : 0));
                    ++uploads;
                    range = next;
                });
            CHECK(range == next);
            CHECK(unmaps == int(mapSucceeds));
            CHECK(orphans == int(mapSucceeds && !unmapSucceeds));
            CHECK(uploads == int(!(mapSucceeds && unmapSucceeds)));
        }
    }
}
