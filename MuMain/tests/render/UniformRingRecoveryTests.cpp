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
            RHI::Detail::WriteMutableBufferRange(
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

TEST_CASE("Same-frame byte-identical uniform update skips before growing a full segment")
{
    constexpr std::array<unsigned char, 16> kPayload{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    constexpr std::uint64_t                 kFrameIndex  = 42;
    constexpr std::size_t                   kSegmentSize = 256;
    std::size_t                             writeOffset  = kSegmentSize; // segment is already full
    int                                     growCalls    = 0;

    const RHI::Detail::UniformRingSkipState state{
        7,
        false,
        kFrameIndex,
        kPayload.data(),
        kPayload.size(),
    };

    const bool skipped = RHI::Detail::CanSkipUniformUpload(state, kFrameIndex, kPayload.data(), kPayload.size());
    if (!skipped && writeOffset + kPayload.size() > kSegmentSize)
        ++growCalls;

    CHECK(skipped);
    CHECK(growCalls == 0);
}

TEST_CASE("Uniform dirty skip rejects cross-frame, changed payload, missing buffer, and pending replacement")
{
    constexpr std::array<unsigned char, 8> kCached{10, 20, 30, 40, 50, 60, 70, 80};
    constexpr std::array<unsigned char, 8> kChanged{10, 20, 30, 40, 50, 60, 70, 81};
    constexpr std::array<unsigned char, 4> kShorter{10, 20, 30, 40};
    constexpr std::uint64_t                kFrameIndex = 9;

    const RHI::Detail::UniformRingSkipState validState{
        12,
        false,
        kFrameIndex,
        kCached.data(),
        kCached.size(),
    };

    CHECK(RHI::Detail::CanSkipUniformUpload(validState, kFrameIndex, kCached.data(), kCached.size()));
    CHECK_FALSE(RHI::Detail::CanSkipUniformUpload(validState, kFrameIndex + 1, kCached.data(), kCached.size()));
    CHECK_FALSE(RHI::Detail::CanSkipUniformUpload(validState, kFrameIndex, kChanged.data(), kChanged.size()));
    CHECK_FALSE(RHI::Detail::CanSkipUniformUpload(validState, kFrameIndex, kShorter.data(), kShorter.size()));

    RHI::Detail::UniformRingSkipState noBuffer = validState;
    noBuffer.bufferId                          = 0;
    CHECK_FALSE(RHI::Detail::CanSkipUniformUpload(noBuffer, kFrameIndex, kCached.data(), kCached.size()));

    RHI::Detail::UniformRingSkipState pendingReplace = validState;
    pendingReplace.replaceBeforeWrite                = true;
    CHECK_FALSE(RHI::Detail::CanSkipUniformUpload(pendingReplace, kFrameIndex, kCached.data(), kCached.size()));

    const RHI::Detail::UniformRingSkipState emptyState{12, false, kFrameIndex, nullptr, 0};
    CHECK(RHI::Detail::CanSkipUniformUpload(emptyState, kFrameIndex, nullptr, 0));
    CHECK_FALSE(RHI::Detail::CanSkipUniformUpload(validState, kFrameIndex, nullptr, kCached.size()));
}
