#include "Core/Time/CTimCheck.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

double WorldTime = 0.0;

namespace
{

int g_failures = 0;

void Expect(bool condition, const char* expr, int line)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL [line %d]: %s\n", line, expr);
        ++g_failures;
    }
}

#define EXPECT_TRUE(cond) Expect((cond), #cond, __LINE__)
#define EXPECT_FALSE(cond) Expect(!(cond), "!(" #cond ")", __LINE__)

// Mirrors SceneCore.cpp + SceneCommon.cpp global GetTimeCheck contract with injectable 32-bit tick source.
struct SceneGetTimeCheckHarness
{
    bool     bTimeCheck  = true;
    uint32_t iBackupTime = 0u;
    uint32_t mockTickMs  = 0u;

    bool GetTimeCheck(int delayTime)
    {
        const uint32_t presentTime = mockTickMs;

        if (bTimeCheck)
        {
            iBackupTime = presentTime;
            bTimeCheck  = false;
        }

        if (delayTime <= 0)
        {
            iBackupTime = presentTime;
            return true;
        }

        if (static_cast<uint32_t>(presentTime - iBackupTime) >= static_cast<uint32_t>(delayTime))
        {
            iBackupTime = presentTime;
            return true;
        }

        return false;
    }
};

void TestSceneGetTimeCheckFirstCallArming()
{
    SceneGetTimeCheckHarness timer;
    timer.mockTickMs = 50000u;

    EXPECT_FALSE(timer.GetTimeCheck(1000));
    EXPECT_FALSE(timer.bTimeCheck);
    EXPECT_TRUE(timer.iBackupTime == 50000u);

    timer.mockTickMs = 50999u;
    EXPECT_FALSE(timer.GetTimeCheck(1000));

    timer.mockTickMs = 51000u;
    EXPECT_TRUE(timer.GetTimeCheck(1000));
    EXPECT_TRUE(timer.iBackupTime == 51000u);
    EXPECT_FALSE(timer.bTimeCheck);

    // Immediate re-arm: next trigger fires at +1000ms without wasting a frame.
    timer.mockTickMs = 51999u;
    EXPECT_FALSE(timer.GetTimeCheck(1000));
    timer.mockTickMs = 52000u;
    EXPECT_TRUE(timer.GetTimeCheck(1000));
}

void TestSceneGetTimeCheckSigned32BitWrap()
{
    // Reproduces [F07]: 24.855-day wrap across 0x7FFFFFFFu where signedNow = -2147483392.
    SceneGetTimeCheckHarness timer;
    timer.mockTickMs = 0x7FFFFFF0u;
    EXPECT_FALSE(timer.GetTimeCheck(272));

    timer.mockTickMs = 0x800000FFu;
    EXPECT_FALSE(timer.GetTimeCheck(272));

    timer.mockTickMs = 0x80000100u;
    EXPECT_TRUE(static_cast<int32_t>(timer.mockTickMs) == -2147483392);
    EXPECT_TRUE(timer.GetTimeCheck(272));
    EXPECT_TRUE(timer.iBackupTime == 0x80000100u);
}

void TestSceneGetTimeCheckUnsigned32BitWrap()
{
    // 49.71-day wrap across 0xFFFFFFFFu -> 0x00000000u.
    SceneGetTimeCheckHarness timer;
    timer.mockTickMs = 0xFFFFFFF0u;
    EXPECT_FALSE(timer.GetTimeCheck(100));

    timer.mockTickMs = 0x00000010u;  // 32 ms elapsed
    EXPECT_FALSE(timer.GetTimeCheck(100));

    timer.mockTickMs = 0x00000053u;  // 99 ms elapsed
    EXPECT_FALSE(timer.GetTimeCheck(100));

    timer.mockTickMs = 0x00000054u;  // 100 ms elapsed
    EXPECT_TRUE(timer.GetTimeCheck(100));
    EXPECT_TRUE(timer.iBackupTime == 0x00000054u);
}

void TestSceneGetTimeCheckNonPositiveDelays()
{
    SceneGetTimeCheckHarness timer;
    timer.mockTickMs = 1234u;

    EXPECT_TRUE(timer.GetTimeCheck(0));
    EXPECT_TRUE(timer.GetTimeCheck(-1));
    EXPECT_TRUE(timer.GetTimeCheck(std::numeric_limits<int>::min()));
    EXPECT_TRUE(timer.iBackupTime == 1234u);
}

void TestCTimeCheckArmingAndEdgeCases()
{
    CTimeCheck& timer = CTimeCheck::GetSingleton();
    timer.stl_Time.clear();

    // First call arms at present WorldTime.
    WorldTime = 1000.0;
    EXPECT_FALSE(timer.GetTimeCheck(1, 500));

    WorldTime = 1499.9;
    EXPECT_FALSE(timer.GetTimeCheck(1, 500));

    WorldTime = 1500.0;
    EXPECT_TRUE(timer.GetTimeCheck(1, 500));

    // Non-positive delays fire immediately without underflow or loops.
    WorldTime = 1510.0;
    EXPECT_TRUE(timer.GetTimeCheck(1, 0));
    EXPECT_TRUE(timer.GetTimeCheck(1, -50));
    EXPECT_TRUE(timer.GetTimeCheck(1, std::numeric_limits<int>::min()));

    // Backward clock reset snaps backup time and does not stall or fire spuriously.
    WorldTime = 100.0;
    EXPECT_FALSE(timer.GetTimeCheck(1, 500));
    WorldTime = 599.0;
    EXPECT_FALSE(timer.GetTimeCheck(1, 500));
    WorldTime = 600.0;
    EXPECT_TRUE(timer.GetTimeCheck(1, 500));

    // DeleteTimeIndex resets the slot so the next call re-arms.
    timer.DeleteTimeIndex(1);
    WorldTime = 2000.0;
    EXPECT_FALSE(timer.GetTimeCheck(1, 500));
    WorldTime = 2500.0;
    EXPECT_TRUE(timer.GetTimeCheck(1, 500));
}

void TestCTimeCheckLongPauseRecovery()
{
    CTimeCheck& timer = CTimeCheck::GetSingleton();
    timer.stl_Time.clear();

    WorldTime = 1000.0;
    EXPECT_FALSE(timer.GetTimeCheck(2, 100));

    // Pause of 500 ms (>= 2 * 100 ms) fires once and snaps to presentTime (no burst-fire).
    WorldTime = 1500.0;
    EXPECT_TRUE(timer.GetTimeCheck(2, 100));

    WorldTime = 1516.0;
    EXPECT_FALSE(timer.GetTimeCheck(2, 100));

    WorldTime = 1599.0;
    EXPECT_FALSE(timer.GetTimeCheck(2, 100));

    WorldTime = 1600.0;
    EXPECT_TRUE(timer.GetTimeCheck(2, 100));
}

int SimulateCTimeCheckTriggers(double fps, double durationMs, int delayMs)
{
    CTimeCheck& timer = CTimeCheck::GetSingleton();
    timer.stl_Time.clear();

    const double dtMs       = 1000.0 / fps;
    const int    totalSteps = static_cast<int>(std::floor(durationMs / dtMs));
    int          triggers   = 0;

    WorldTime = 0.0;
    if (timer.GetTimeCheck(7, delayMs))
    {
        ++triggers;
    }

    for (int step = 1; step <= totalSteps; ++step)
    {
        WorldTime = step * dtMs;
        if (timer.GetTimeCheck(7, delayMs))
        {
            ++triggers;
        }
    }
    return triggers;
}

void TestCTimeCheckFrameRateParity()
{
    // 10-second replay at 30 Hz vs 240 Hz for 100 ms, 105 ms, and 500 ms intervals.
    const int triggers30Hz100ms  = SimulateCTimeCheckTriggers(30.0, 10000.0, 100);
    const int triggers240Hz100ms = SimulateCTimeCheckTriggers(240.0, 10000.0, 100);
    EXPECT_TRUE(triggers30Hz100ms == 100);
    EXPECT_TRUE(triggers240Hz100ms == 100);

    const int triggers30Hz105ms  = SimulateCTimeCheckTriggers(30.0, 10000.0, 105);
    const int triggers240Hz105ms = SimulateCTimeCheckTriggers(240.0, 10000.0, 105);
    EXPECT_TRUE(triggers30Hz105ms == 95);
    EXPECT_TRUE(triggers240Hz105ms == 95);

    const int triggers30Hz500ms  = SimulateCTimeCheckTriggers(30.0, 10000.0, 500);
    const int triggers240Hz500ms = SimulateCTimeCheckTriggers(240.0, 10000.0, 500);
    EXPECT_TRUE(triggers30Hz500ms == 20);
    EXPECT_TRUE(triggers240Hz500ms == 20);
}

}  // namespace

int main()
{
    TestSceneGetTimeCheckFirstCallArming();
    TestSceneGetTimeCheckSigned32BitWrap();
    TestSceneGetTimeCheckUnsigned32BitWrap();
    TestSceneGetTimeCheckNonPositiveDelays();
    TestCTimeCheckArmingAndEdgeCases();
    TestCTimeCheckLongPauseRecovery();
    TestCTimeCheckFrameRateParity();

    if (g_failures != 0)
    {
        std::fprintf(stderr, "SceneTimerTests failed with %d error(s).\n", g_failures);
        return EXIT_FAILURE;
    }

    std::printf("SceneTimerTests passed.\n");
    return EXIT_SUCCESS;
}
