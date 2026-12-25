// Responsibility: verify clamped CustomDistance ramp behavior across refresh rates.
// Entry point: doctest TEST_CASE definitions for StepCustomCameraDistance.
// Collaborators: Camera/CustomCameraDistance.h and Camera/CameraConstants.h.
// Invariant: distance stays in [0.0f, CUSTOM_CAMERA_DISTANCE1] with exact 0.0f settling.
#include "doctest.h"

#include <array>
#include <cmath>
#include <limits>

#include "Camera/CustomCameraDistance.h"

namespace
{
constexpr float kMaxCustomDistance =
    static_cast<float>(CUSTOM_CAMERA_DISTANCE1);
constexpr float kFactor25Fps  = 1.0f;
constexpr float kFactor60Fps  = 25.0f / 60.0f;
constexpr float kFactor144Fps = 25.0f / 144.0f;

float StepRepeatedly(
    float startDistance,
    float animationFactor,
    bool isCameraUpTile,
    int frameCount)
{
    float distance = startDistance;
    for (int frame = 0; frame < frameCount; ++frame)
    {
        distance = StepCustomCameraDistance(
            distance,
            animationFactor,
            isCameraUpTile);
        CHECK(distance >= 0.0f);
        CHECK(distance <= kMaxCustomDistance);
    }
    return distance;
}
}  // namespace

TEST_CASE("custom camera distance caps at max and settles to exact zero across refresh rates")
{
    struct RefreshRateCase
    {
        float animationFactor;
        int   framesToReachLimit;
    };

    constexpr std::array<RefreshRateCase, 3> cases = {{
        {kFactor25Fps, 20},
        {kFactor60Fps, 48},
        {kFactor144Fps, 116},
    }};

    for (const RefreshRateCase& testCase : cases)
    {
        const float rampedUp = StepRepeatedly(
            0.0f,
            testCase.animationFactor,
            true,
            testCase.framesToReachLimit + 5);
        CHECK(rampedUp == kMaxCustomDistance);

        const float settled = StepRepeatedly(
            rampedUp,
            testCase.animationFactor,
            false,
            testCase.framesToReachLimit + 5);
        CHECK(settled == 0.0f);
    }
}

TEST_CASE("custom camera distance does not overshoot on 25 FPS step 21")
{
    const float atStep20 = StepRepeatedly(0.0f, kFactor25Fps, true, 20);
    CHECK(atStep20 == kMaxCustomDistance);

    const float atStep21 = StepCustomCameraDistance(atStep20, kFactor25Fps, true);
    CHECK(atStep21 == kMaxCustomDistance);
}

TEST_CASE("custom camera distance settles cleanly under variable frame deltas and small remainders")
{
    constexpr std::array<float, 6> mixedFactors = {
        kFactor25Fps,
        kFactor60Fps,
        kFactor144Fps,
        kFactor60Fps,
        kFactor144Fps,
        kFactor25Fps,
    };

    float distance = 0.0f;
    for (int cycle = 0; cycle < 15; ++cycle)
    {
        for (const float animationFactor : mixedFactors)
        {
            distance = StepCustomCameraDistance(distance, animationFactor, true);
            CHECK(distance >= 0.0f);
            CHECK(distance <= kMaxCustomDistance);
        }
    }
    CHECK(distance == kMaxCustomDistance);

    for (int cycle = 0; cycle < 15; ++cycle)
    {
        for (const float animationFactor : mixedFactors)
        {
            distance = StepCustomCameraDistance(distance, animationFactor, false);
            CHECK(distance >= 0.0f);
            CHECK(distance <= kMaxCustomDistance);
        }
    }
    CHECK(distance == 0.0f);

    // Small positive remainder below a single ramp step must clamp to exact 0.0f, never latch negative.
    CHECK(StepCustomCameraDistance(1.0f, kFactor60Fps, false) == 0.0f);
    CHECK(StepCustomCameraDistance(1.0f, kFactor144Fps, false) == 0.0f);
    CHECK(StepCustomCameraDistance(0.01f, kFactor144Fps, false) == 0.0f);
}

TEST_CASE("custom camera distance heals out-of-range inputs and ignores non-positive animation factor")
{
    CHECK(StepCustomCameraDistance(-3.1667f, kFactor60Fps, false) == 0.0f);
    CHECK(StepCustomCameraDistance(-3.1667f, kFactor25Fps, true) == 10.0f);
    CHECK(StepCustomCameraDistance(250.0f, kFactor25Fps, true) == kMaxCustomDistance);
    CHECK(StepCustomCameraDistance(250.0f, kFactor25Fps, false) == 190.0f);

    CHECK(StepCustomCameraDistance(75.0f, 0.0f, true) == 75.0f);
    CHECK(StepCustomCameraDistance(75.0f, 0.0f, false) == 75.0f);
    CHECK(StepCustomCameraDistance(75.0f, -1.0f, true) == 75.0f);
    CHECK(StepCustomCameraDistance(75.0f, -1.0f, false) == 75.0f);
    CHECK(StepCustomCameraDistance(-5.0f, 0.0f, false) == 0.0f);
    CHECK(StepCustomCameraDistance(250.0f, -0.5f, true) == kMaxCustomDistance);

    const float nanValue = std::numeric_limits<float>::quiet_NaN();
    const float infValue = std::numeric_limits<float>::infinity();
    CHECK(StepCustomCameraDistance(nanValue, kFactor60Fps, true) == doctest::Approx(10.0f * kFactor60Fps));
    CHECK(StepCustomCameraDistance(nanValue, kFactor60Fps, false) == 0.0f);
    CHECK(StepCustomCameraDistance(75.0f, nanValue, true) == 75.0f);
    CHECK(StepCustomCameraDistance(75.0f, infValue, true) == 75.0f);
    CHECK(StepCustomCameraDistance(infValue, kFactor25Fps, false) == 0.0f);
}
