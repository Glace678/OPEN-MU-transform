#include "doctest.h"
#include "Render/RHI/UniformRingRecovery.h"
#include <array>
#include <cstddef>
#include <cstring>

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
            const bool orphaned = RHI::Detail::WriteMutableBufferRange(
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
            CHECK(orphaned == (mapSucceeds && !unmapSucceeds));
            CHECK(range == next);
            CHECK(unmaps == int(mapSucceeds));
            CHECK(orphans == int(mapSucceeds && !unmapSucceeds));
            CHECK(uploads == int(!(mapSucceeds && unmapSucceeds)));
        }
    }
}

TEST_CASE("Dynamic stream cursor resets to zero when unmap invalidates buffer storage")
{
    std::array<unsigned char, 16> backing{};
    backing.fill(0xAA);
    const std::array<unsigned char, 4> payload{9, 8, 7, 6};

    std::size_t writeOffset = 8;
    int         orphanCount = 0;
    const bool  orphaned    = RHI::Detail::WriteMutableBufferRange(
        payload.data(), payload.size(), [&] { return backing.data() + writeOffset; },
        [] { return false; },
        [&] {
            ++orphanCount;
            backing.fill(0);
            writeOffset = 0;
        },
        [&] { std::memcpy(backing.data() + writeOffset, payload.data(), payload.size()); });

    CHECK(orphaned);
    CHECK(orphanCount == 1);
    CHECK(writeOffset == 0);
    CHECK(backing[0] == 9);
    CHECK(backing[1] == 8);
    CHECK(backing[2] == 7);
    CHECK(backing[3] == 6);
    CHECK(backing[8] == 0);
}

#include "Render/Core/FramePresentation.h"
TEST_CASE("skipped or interstitial frames cannot consume a screenshot before the last UI batch")
{
    bool pending = true;
    int  saved = 0, passes = 0;
    auto render = [&](bool complete) {
        int step    = 0;
        int overlay = 0;
        Render::Presentation::Submit(
            complete,
            [&] {
                CHECK(step++ == 0);
                overlay = 37;
            },
            [&] {
                CHECK(step++ == 1);
                if (pending)
                {
                    saved   = overlay;
                    pending = false;
                }
            },
            [&] {
                CHECK(step == (complete ? 2 : 1));
                overlay = -1;
                ++passes;
            });
    };
    render(false);
    CHECK(pending);
    CHECK(saved == 0);
    render(true);
    CHECK_FALSE(pending);
    CHECK(saved == 37);
    CHECK(passes == 2);
}
