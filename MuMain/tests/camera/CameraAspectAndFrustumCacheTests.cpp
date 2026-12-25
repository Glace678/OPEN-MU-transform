// Responsibility: Standalone C++20 unit tests for SafeAspectRatio and ComputeEffectiveFarPlane.
// Entry point: doctest main; includes Camera/CameraConfig.h directly with no Win32 or OpenGL headers.
// Invariants: Valid positive dimensions return exact width/height; invalid inputs return 4/3;
// effective far plane is always max(stateViewFar, configFarPlane) so frustum cache keys stay aligned.

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "Camera/CameraConfig.h"

#include <cmath>
#include <limits>

namespace
{
constexpr float kFallbackAspectRatio = 4.0f / 3.0f;
}

TEST_CASE("SafeAspectRatio returns exact quotient for valid positive dimensions")
{
    CHECK(SafeAspectRatio(1920u, 1080u) == 1920.0f / 1080.0f);
    CHECK(SafeAspectRatio(1280u, 720u) == 1280.0f / 720.0f);
    CHECK(SafeAspectRatio(640u, 480u) == 640.0f / 480.0f);

    CHECK(SafeAspectRatio(1920.0f, 1080.0f) == 1920.0f / 1080.0f);
    CHECK(SafeAspectRatio(1280.0f, 720.0f) == 1280.0f / 720.0f);
    CHECK(SafeAspectRatio(640.0f, 480.0f) == 640.0f / 480.0f);
}

TEST_CASE("SafeAspectRatio falls back to 4:3 for zero, negative, and non-finite inputs")
{
    const float quietNaN = std::numeric_limits<float>::quiet_NaN();
    const float posInf   = std::numeric_limits<float>::infinity();
    const float negInf   = -std::numeric_limits<float>::infinity();

    CHECK(SafeAspectRatio(1920u, 0u) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(0u, 1080u) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(0u, 0u) == kFallbackAspectRatio);

    CHECK(SafeAspectRatio(1920.0f, 0.0f) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(0.0f, 1080.0f) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(-1280.0f, 720.0f) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(1280.0f, -720.0f) == kFallbackAspectRatio);

    CHECK(SafeAspectRatio(quietNaN, 1080.0f) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(1920.0f, quietNaN) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(posInf, 1080.0f) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(1920.0f, posInf) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(negInf, 1080.0f) == kFallbackAspectRatio);
    CHECK(SafeAspectRatio(1920.0f, negInf) == kFallbackAspectRatio);

    CHECK(std::isfinite(SafeAspectRatio(1920u, 0u)));
    CHECK(std::isfinite(SafeAspectRatio(quietNaN, quietNaN)));
}

TEST_CASE("ComputeEffectiveFarPlane clamps to configFarPlane when stateViewFar is lower")
{
    // Kanturu Maya sets m_State.ViewFar = baseFarPlane * 0.96f (< m_Config.farPlane).
    const CameraConfig mainConfig   = CameraConfig::ForMainSceneDefaultCamera();
    const float        mayaViewFar  = mainConfig.farPlane * 0.96f;
    CHECK(mayaViewFar < mainConfig.farPlane);
    CHECK(ComputeEffectiveFarPlane(mayaViewFar, mainConfig.farPlane) == mainConfig.farPlane);

    // LoginScene tour mode sets m_State.ViewFar = 390.0f * level (< 20000.0f).
    const CameraConfig loginConfig = CameraConfig::ForLoginScene();
    constexpr float    tourPerLevel = 390.0f;
    for (int level = 0; level <= 10; ++level)
    {
        const float tourViewFar = tourPerLevel * static_cast<float>(level);
        CHECK(tourViewFar < loginConfig.farPlane);
        CHECK(ComputeEffectiveFarPlane(tourViewFar, loginConfig.farPlane) == loginConfig.farPlane);
    }
}

TEST_CASE("ComputeEffectiveFarPlane preserves stateViewFar when greater than or equal to configFarPlane")
{
    const CameraConfig mainConfig = CameraConfig::ForMainSceneDefaultCamera();

    CHECK(ComputeEffectiveFarPlane(mainConfig.farPlane, mainConfig.farPlane) == mainConfig.farPlane);

    const float extendedViewFar = mainConfig.farPlane + 1200.0f;
    CHECK(ComputeEffectiveFarPlane(extendedViewFar, mainConfig.farPlane) == extendedViewFar);
}
