// 职责：验证移动端登录场景开场点击门控（MobileTapGate）与提示脉动（prompt pulse）的毫秒级 WorldTime 行为。
// 入口：doctest TEST_CASE；支持通过 CTest 与独立 C++20 ASan/UBSan 编译执行。
// 协作者：镜像 MuMain/src/source/Scenes/LoginScene.cpp 中的移动端门控与脉动公式，不依赖 OpenGL/SDL。
// 不变量：零堆分配；600 ms 宽限期内拦截并消耗点击边沿；脉动频率保持约 0.48 Hz 且 alpha 始终落在 [110, 255]。

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace
{
constexpr double kPi = 3.14159265358979323846;

struct MobileTapGate
{
    static constexpr double GRACE_MS = 600.0;

    bool   armed            = false;
    double armedAtWorldTime = 0.0;

    void Arm(double nowWorldTime)
    {
        if (!armed)
        {
            armed            = true;
            armedAtWorldTime = nowWorldTime;
        }
    }

    void Reset()
    {
        armed            = false;
        armedAtWorldTime = 0.0;
    }

    bool ConsumeTap(double nowWorldTime, bool& mouseLButtonPop)
    {
        if (!mouseLButtonPop)
            return false;

        mouseLButtonPop = false;

        if (!armed || (nowWorldTime - armedAtWorldTime) < GRACE_MS)
            return false;

        return true;
    }
};

struct PromptAlphaSample
{
    float        pulse       = 0.0f;
    std::uint8_t promptAlpha = 0;
    std::uint8_t bgAlpha     = 0;
};

PromptAlphaSample EvaluatePromptPulse(double worldTimeMs, double armedAtWorldTimeMs)
{
    const double elapsedMs      = std::max(0.0, worldTimeMs - armedAtWorldTimeMs);
    const float  elapsedSeconds = static_cast<float>(elapsedMs * 0.001);
    const float  pulse          = 0.5f + 0.5f * std::sin(elapsedSeconds * 3.0f);
    const auto   promptAlpha    = static_cast<std::uint8_t>(110 + 145 * pulse);
    const auto   bgAlpha        = static_cast<std::uint8_t>(90 * pulse + 30);
    return {pulse, promptAlpha, bgAlpha};
}
}  // namespace

TEST_CASE("MobileTapGate enforces 600 ms grace window and consumes blocked taps")
{
    MobileTapGate gate;
    constexpr double armedAtMs = 12000.0;
    gate.Arm(armedAtMs);

    // First 60 Hz frame (16.67 ms) must remain blocked and clear MouseLButtonPop.
    bool mouseLButtonPop = true;
    CHECK_FALSE(gate.ConsumeTap(armedAtMs + 16.67, mouseLButtonPop));
    CHECK_FALSE(mouseLButtonPop);

    // Right before the 600 ms boundary (599.9 ms) must remain blocked.
    mouseLButtonPop = true;
    CHECK_FALSE(gate.ConsumeTap(armedAtMs + 599.9, mouseLButtonPop));
    CHECK_FALSE(mouseLButtonPop);

    // Exact 600.0 ms boundary accepts the tap and consumes MouseLButtonPop.
    mouseLButtonPop = true;
    CHECK(gate.ConsumeTap(armedAtMs + 600.0, mouseLButtonPop));
    CHECK_FALSE(mouseLButtonPop);

    // No pending tap edge returns false without mutating state.
    mouseLButtonPop = false;
    CHECK_FALSE(gate.ConsumeTap(armedAtMs + 750.0, mouseLButtonPop));
    CHECK_FALSE(mouseLButtonPop);
}

TEST_CASE("MobileTapGate handles unarmed state, re-arming, and clock rollback safely")
{
    MobileTapGate gate;

    // Unarmed gate blocks and still consumes MouseLButtonPop.
    bool mouseLButtonPop = true;
    CHECK_FALSE(gate.ConsumeTap(5000.0, mouseLButtonPop));
    CHECK_FALSE(mouseLButtonPop);

    // Second Arm() call must not overwrite the initial armed timestamp.
    gate.Arm(10000.0);
    gate.Arm(10500.0);
    CHECK(gate.armedAtWorldTime == doctest::Approx(10000.0));

    // Negative delta (nowWorldTime < armedAtWorldTime) remains blocked and clears the tap.
    mouseLButtonPop = true;
    CHECK_FALSE(gate.ConsumeTap(9500.0, mouseLButtonPop));
    CHECK_FALSE(mouseLButtonPop);

    // Still unlocks 600 ms after the original armed timestamp.
    mouseLButtonPop = true;
    CHECK(gate.ConsumeTap(10600.0, mouseLButtonPop));
    CHECK_FALSE(mouseLButtonPop);

    // Reset clears state and allows arming at a new timestamp.
    gate.Reset();
    CHECK_FALSE(gate.armed);
    CHECK(gate.armedAtWorldTime == doctest::Approx(0.0));

    gate.Arm(20000.0);
    mouseLButtonPop = true;
    CHECK_FALSE(gate.ConsumeTap(20599.9, mouseLButtonPop));
    CHECK_FALSE(mouseLButtonPop);
}

TEST_CASE("Mobile login prompt pulse oscillates at ~0.48 Hz and clamps negative elapsed time")
{
    constexpr double armedAtMs = 50000.0;

    // Negative elapsed time clamps to 0.0 s (pulse = 0.5, alpha = 182).
    const PromptAlphaSample negativeSample = EvaluatePromptPulse(armedAtMs - 250.0, armedAtMs);
    CHECK(negativeSample.pulse == doctest::Approx(0.5f));
    CHECK(negativeSample.promptAlpha == 182);
    CHECK(negativeSample.bgAlpha == 75);

    // Replay 10 seconds at 60 Hz and measure rising mid-crossings to verify frequency.
    constexpr double frameStepMs = 1000.0 / 60.0;
    constexpr int    totalFrames = 600;
    int              risingCrossings = 0;
    float            prevWave        = 0.0f;
    std::uint8_t     minAlpha        = 255;
    std::uint8_t     maxAlpha        = 0;

    for (int frame = 0; frame <= totalFrames; ++frame)
    {
        const double            worldTimeMs = armedAtMs + frame * frameStepMs;
        const PromptAlphaSample sample      = EvaluatePromptPulse(worldTimeMs, armedAtMs);
        const float             wave        = sample.pulse - 0.5f;

        CHECK(sample.promptAlpha >= 110);
        CHECK(sample.promptAlpha <= 255);
        CHECK(sample.bgAlpha >= 30);
        CHECK(sample.bgAlpha <= 120);

        minAlpha = std::min(minAlpha, sample.promptAlpha);
        maxAlpha = std::max(maxAlpha, sample.promptAlpha);

        if (frame > 0 && prevWave < 0.0f && wave >= 0.0f)
            ++risingCrossings;
        prevWave = wave;
    }

    // Over 10 s at 3.0 / (2 * pi) ~= 0.4775 Hz, expect 4-5 full cycles and near full alpha swing.
    const double expectedHz = 3.0 / (2.0 * kPi);
    const double observedHz = static_cast<double>(risingCrossings) / 10.0;
    CHECK(expectedHz == doctest::Approx(0.47746).epsilon(0.001));
    CHECK(observedHz >= 0.4);
    CHECK(observedHz <= 0.55);
    CHECK(minAlpha <= 112);
    CHECK(maxAlpha >= 253);
}

TEST_CASE("Mobile login prompt pulse preserves precision after long client uptime")
{
    // Simulate ~11.5 days of uptime (1e9 ms) where casting raw WorldTime to float would lose precision.
    constexpr double longUptimeArmedMs = 1000000000.0;
    constexpr double quarterPeriodMs   = (kPi / 6.0) * 1000.0;  // sin(pi/2) = 1.0 -> max alpha
    constexpr double threeQuarterMs    = (kPi / 2.0) * 1000.0;  // sin(3*pi/2) = -1.0 -> min alpha

    const PromptAlphaSample startSample = EvaluatePromptPulse(longUptimeArmedMs, longUptimeArmedMs);
    const PromptAlphaSample peakSample  = EvaluatePromptPulse(longUptimeArmedMs + quarterPeriodMs, longUptimeArmedMs);
    const PromptAlphaSample troughSample = EvaluatePromptPulse(longUptimeArmedMs + threeQuarterMs, longUptimeArmedMs);

    CHECK(startSample.promptAlpha == 182);
    CHECK(peakSample.promptAlpha == 255);
    CHECK(troughSample.promptAlpha == 110);
}
