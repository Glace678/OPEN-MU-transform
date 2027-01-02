// Responsibility: Unit and replay tests for unconditional frame statistics tracking and delta clamping.
// Entry point: doctest TEST_CASE cases discovered via mu_test_main or standalone C++20 compilation.
// Collaborators: SceneManager.cpp frame statistics contract (UpdateFrameStats, ResetFrameStats, LogFrameAudit).
// Invariants: Zero heap allocations during frame stats updates; delta clamped to [0.5, 250.0] ms; monotonic recovery.

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <functional>
#include <numeric>
#include <sstream>
#include <string>

namespace
{

constexpr int    kFrameHistorySize    = 300;
constexpr float  kMinFrameTimeMs      = 0.5f;
constexpr float  kMaxFrameTimeMs      = 250.0f;
constexpr double kStatsUpdateInterval = 500.0;
constexpr int    kMinFramesForStats   = 10;
constexpr double kAuditIntervalMs     = 5000.0;

struct FrameStatsSnapshot
{
    double averageFps       = 0.0;
    double onePercentLowFps = 0.0;
    double slowestFrameFps  = 0.0;
    int    sampleCount      = 0;
};

struct FrameAuditEntry
{
    double timestampMs     = 0.0;
    float  averageFps      = 0.0f;
    float  onePercentLow   = 0.0f;
};

class FrameStatsTrackerHarness
{
public:
    bool showDebugInfo   = false;
    bool frameAuditOn    = false;
    int  overlayDraws    = 0;
    int  auditEmitCount  = 0;
    FrameAuditEntry lastAuditEntry{};

    void Reset()
    {
        std::memset(frameTimesMs_, 0, sizeof(frameTimesMs_));
        frameIndex_      = 0;
        frameCount_      = 0;
        lastFrameTimeMs_ = 0.0;
        highestFps_      = 0.0;
        avgFps_          = 0.0f;
        onePercentLow_   = 0.0f;
        slowestFrameFps_ = 0.0f;
        lastStatsUpdate_ = 0.0;
    }

    void RenderFrame(double worldTimeMs)
    {
        UpdateFrameStats(worldTimeMs);
        RenderDebugInfo();
    }

    FrameStatsSnapshot Snapshot() const
    {
        return {avgFps_, onePercentLow_, slowestFrameFps_, frameCount_};
    }

    double HighestFps() const
    {
        return highestFps_;
    }

private:
    void LogFrameAudit(double nowMs)
    {
        lastAuditLogMs_ = std::min(lastAuditLogMs_, nowMs);
        if (!frameAuditOn || nowMs - lastAuditLogMs_ < kAuditIntervalMs)
            return;

        lastAuditLogMs_ = nowMs;
        auditEmitCount_++;
        lastAuditEntry = {nowMs, avgFps_, onePercentLow_};
    }

    void UpdateFrameStats(double nowMs)
    {
        if (lastFrameTimeMs_ > 0.0)
        {
            double deltaMs = std::clamp(nowMs - lastFrameTimeMs_, static_cast<double>(kMinFrameTimeMs),
                                        static_cast<double>(kMaxFrameTimeMs));

            frameTimesMs_[frameIndex_] = static_cast<float>(deltaMs);
            frameIndex_                = (frameIndex_ + 1) % kFrameHistorySize;
            if (frameCount_ < kFrameHistorySize)
                frameCount_++;

            double instantaneousFps = 1000.0 / deltaMs;
            if (instantaneousFps > highestFps_)
                highestFps_ = instantaneousFps;
        }
        lastFrameTimeMs_ = nowMs;
        lastStatsUpdate_ = std::min(lastStatsUpdate_, nowMs);

        if (nowMs - lastStatsUpdate_ > kStatsUpdateInterval && frameCount_ > kMinFramesForStats)
        {
            lastStatsUpdate_ = nowMs;
            RecomputePercentiles(nowMs);
        }
    }

    void RecomputePercentiles(double nowMs)
    {
        std::array<float, kFrameHistorySize> sorted{};
        std::memcpy(sorted.data(), frameTimesMs_, sizeof(float) * static_cast<size_t>(frameCount_));
        std::sort(sorted.begin(), sorted.begin() + frameCount_, std::greater<float>());

        float sumMs = std::accumulate(sorted.begin(), sorted.begin() + frameCount_, 0.0f);
        float avgMs = sumMs / static_cast<float>(frameCount_);
        avgFps_     = (avgMs > 0.0f) ? 1000.0f / avgMs : 0.0f;

        int   onePercCount = std::max(1, frameCount_ / 100);
        float onePercSum   = std::accumulate(sorted.begin(), sorted.begin() + onePercCount, 0.0f);
        float onePercAvgMs = onePercSum / static_cast<float>(onePercCount);
        onePercentLow_     = (onePercAvgMs > 0.0f) ? 1000.0f / onePercAvgMs : 0.0f;

        slowestFrameFps_ = (sorted[0] > 0.0f) ? 1000.0f / sorted[0] : 0.0f;
        LogFrameAudit(nowMs);
    }

    void RenderDebugInfo()
    {
        if (!showDebugInfo)
            return;
        overlayDraws++;
    }

    float  frameTimesMs_[kFrameHistorySize] = {};
    int    frameIndex_                      = 0;
    int    frameCount_                      = 0;
    double lastFrameTimeMs_                 = 0.0;
    double highestFps_                      = 0.0;
    float  avgFps_                          = 0.0f;
    float  onePercentLow_                   = 0.0f;
    float  slowestFrameFps_                 = 0.0f;
    double lastStatsUpdate_                 = 0.0;
    double lastAuditLogMs_                  = 0.0;
    int&   auditEmitCount_                  = auditEmitCount;
};

std::string LoadSceneManagerSource()
{
    const char* candidates[] = {
#ifdef MU_SCENEMANAGER_CPP_PATH
        MU_SCENEMANAGER_CPP_PATH,
#endif
        "MuMain/src/source/Scenes/SceneManager.cpp",
        "src/source/Scenes/SceneManager.cpp",
        "../src/source/Scenes/SceneManager.cpp",
        "../../src/source/Scenes/SceneManager.cpp",
    };

    for (const char* path : candidates)
    {
        std::ifstream input(path, std::ios::binary);
        if (!input.is_open())
            continue;
        std::ostringstream buffer;
        buffer << input.rdbuf();
        return buffer.str();
    }
    return {};
}

} // namespace

TEST_CASE("Frame stats update unconditionally in Release when debug overlay is hidden")
{
    FrameStatsTrackerHarness tracker;
    tracker.showDebugInfo = false;
    tracker.frameAuditOn  = true;

    constexpr double kStepMs = 16.67;
    double           nowMs   = 100.0;
    for (int i = 0; i <= 360; ++i)
    {
        tracker.RenderFrame(nowMs);
        nowMs += kStepMs;
    }

    const auto stats = tracker.Snapshot();
    CHECK(tracker.overlayDraws == 0);
    CHECK(stats.sampleCount == kFrameHistorySize);
    CHECK(stats.averageFps == doctest::Approx(1000.0 / kStepMs).epsilon(0.01));
    CHECK(stats.onePercentLowFps == doctest::Approx(1000.0 / kStepMs).epsilon(0.01));
    CHECK(stats.slowestFrameFps == doctest::Approx(1000.0 / kStepMs).epsilon(0.01));
    CHECK(tracker.auditEmitCount >= 1);
    CHECK(tracker.lastAuditEntry.averageFps == doctest::Approx(1000.0 / kStepMs).epsilon(0.01));
}

TEST_CASE("MU_FRAME_AUDIT stays silent when disabled even with unconditional updates")
{
    FrameStatsTrackerHarness tracker;
    tracker.showDebugInfo = false;
    tracker.frameAuditOn  = false;

    double nowMs = 100.0;
    for (int i = 0; i <= 400; ++i)
    {
        tracker.RenderFrame(nowMs);
        nowMs += 16.67;
    }

    CHECK(tracker.Snapshot().sampleCount == kFrameHistorySize);
    CHECK(tracker.auditEmitCount == 0);
}

TEST_CASE("Resume gap of 10 minutes is clamped to 250ms instead of poisoning 300-frame average")
{
    FrameStatsTrackerHarness tracker;
    tracker.showDebugInfo = false;

    constexpr double kStepMs      = 16.67;
    constexpr double kResumeGapMs = 600000.0;

    // Seed initial anchor frame.
    double nowMs = 100.0;
    tracker.RenderFrame(nowMs);

    // 299 normal 60 FPS frames.
    for (int i = 0; i < 299; ++i)
    {
        nowMs += kStepMs;
        tracker.RenderFrame(nowMs);
    }

    // 1 single 10-minute resume frame completes the 300-frame window and triggers stats update.
    nowMs += kResumeGapMs;
    tracker.RenderFrame(nowMs);

    const auto   stats            = tracker.Snapshot();
    const double expectedAvgMs    = (299.0 * kStepMs + kMaxFrameTimeMs) / 300.0;
    const double expectedAvgFps   = 1000.0 / expectedAvgMs;
    const double unclampedAvgMs   = (299.0 * kStepMs + kResumeGapMs) / 300.0;
    const double unclampedAvgFps  = 1000.0 / unclampedAvgMs;
    const double expected1pLowMs  = (kMaxFrameTimeMs + 2.0 * kStepMs) / 3.0;
    const double expected1pLowFps = 1000.0 / expected1pLowMs;

    REQUIRE(stats.sampleCount == kFrameHistorySize);
    CHECK(expectedAvgMs == doctest::Approx(17.45).epsilon(0.01));
    CHECK(unclampedAvgMs == doctest::Approx(2016.61).epsilon(0.01));
    CHECK(unclampedAvgFps == doctest::Approx(0.50).epsilon(0.02));
    CHECK(stats.averageFps == doctest::Approx(expectedAvgFps).epsilon(0.01));
    CHECK(stats.averageFps == doctest::Approx(57.31).epsilon(0.01));
    CHECK(stats.onePercentLowFps == doctest::Approx(expected1pLowFps).epsilon(0.01));
    CHECK(stats.slowestFrameFps == doctest::Approx(4.0).epsilon(0.01));
}

TEST_CASE("Non-monotonic WorldTime resets and zero deltas clamp cleanly without stalling")
{
    FrameStatsTrackerHarness tracker;
    tracker.showDebugInfo = false;
    tracker.frameAuditOn  = true;

    double nowMs = 10000.0;
    for (int i = 0; i < 40; ++i)
    {
        tracker.RenderFrame(nowMs);
        nowMs += 16.67;
    }
    REQUIRE(tracker.Snapshot().averageFps > 55.0);
    const int auditsBeforeReset = tracker.auditEmitCount;

    // Duplicate timestamp (dt == 0.0) clamps to MIN_FRAME_TIME_MS (0.5 ms -> 2000 FPS).
    tracker.RenderFrame(nowMs);
    tracker.RenderFrame(nowMs);
    CHECK(std::isfinite(tracker.HighestFps()));
    CHECK(tracker.HighestFps() == doctest::Approx(2000.0).epsilon(0.01));

    // Clock jumps backwards below s_lastStatsUpdate and lastLog.
    nowMs = 50.0;
    tracker.RenderFrame(nowMs);
    for (int i = 0; i < 360; ++i)
    {
        nowMs += 16.67;
        tracker.RenderFrame(nowMs);
    }

    const auto stats = tracker.Snapshot();
    CHECK(std::isfinite(stats.averageFps));
    CHECK(stats.averageFps == doctest::Approx(60.0).epsilon(0.02));
    CHECK(tracker.auditEmitCount > auditsBeforeReset);
}

TEST_CASE("ResetFrameStats clears all counters cleanly on scene transitions")
{
    FrameStatsTrackerHarness tracker;
    double                   nowMs = 100.0;
    for (int i = 0; i < 60; ++i)
    {
        tracker.RenderFrame(nowMs);
        nowMs += 16.67;
    }
    REQUIRE(tracker.Snapshot().sampleCount > 0);
    REQUIRE(tracker.Snapshot().averageFps > 0.0);

    tracker.Reset();
    const auto cleared = tracker.Snapshot();
    CHECK(cleared.sampleCount == 0);
    CHECK(cleared.averageFps == 0.0);
    CHECK(cleared.onePercentLowFps == 0.0);
    CHECK(cleared.slowestFrameFps == 0.0);
    CHECK(tracker.HighestFps() == 0.0);
}

TEST_CASE("SceneManager.cpp source contract enforces unconditional stats update and upper clamp")
{
    const std::string source = LoadSceneManagerSource();
    REQUIRE_FALSE(source.empty());

    CHECK(source.find("MAX_FRAME_TIME_MS") != std::string::npos);
    CHECK(source.find("std::clamp(now - s_lastFrameTime") != std::string::npos);
    CHECK(source.find("std::min(s_lastStatsUpdate, now)") != std::string::npos);

    // RenderDebugInfo() must not call UpdateFrameStats().
    const size_t debugFnPos = source.find("static void RenderDebugInfo()");
    REQUIRE(debugFnPos != std::string::npos);
    const size_t beginBitmapPos = source.find("BeginBitmap();", debugFnPos);
    REQUIRE(beginBitmapPos != std::string::npos);
    const std::string debugFnHead = source.substr(debugFnPos, beginBitmapPos - debugFnPos);
    CHECK(debugFnHead.find("UpdateFrameStats();") == std::string::npos);

    // RenderScene() must call UpdateFrameStats() right before RenderDebugInfo().
    const size_t overlayPos = source.find("FRAME_PROFILE(Overlay);");
    REQUIRE(overlayPos != std::string::npos);
    const size_t updateCallPos = source.find("UpdateFrameStats();", overlayPos);
    const size_t renderCallPos = source.find("RenderDebugInfo();", overlayPos);
    REQUIRE(updateCallPos != std::string::npos);
    REQUIRE(renderCallPos != std::string::npos);
    CHECK(updateCallPos < renderCallPos);
}
