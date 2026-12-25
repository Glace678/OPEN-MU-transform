// Purpose: verify camera boundary guards without requiring OpenGL or engine globals.
// Entry points: doctest TEST_CASE suites for ConvexHullCCW, ray-plane math, FreeFly lifecycle,
//               orbital activation gating, and CameraManager lazy mode initialization.
// Collaborators: MuMain/src/source/Camera/ConvexHull2D.h and standalone C++20 state-machine doubles
//                mirroring CameraManager, FreeFlyCamera, and OrbitalCamera boundary logic.
// Invariant: degenerate hull inputs, near-horizontal rays, pre-init mode switches, activation-frame
//            input, and scene exits never produce underflow, non-finite pivots, or stale state.

#include "doctest.h"

#include "Camera/ConvexHull2D.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
constexpr float MIN_RAY_Z_COMPONENT = 1e-6f;
constexpr float ORBIT_ORIGIN_MAX_T  = 5000.0f;
constexpr float LOOKAT_MAX_T        = 2000.0f;

struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

Vec3 IntersectTargetZPlane(const Vec3& rayOrigin, const Vec3& forwardDirection, const Vec3& targetPos,
                           float maxRayDistance)
{
    Vec3 resolvedPoint = targetPos;
    if (std::fabs(forwardDirection.z) <= MIN_RAY_Z_COMPONENT)
        return resolvedPoint;

    const float rayDistance = (targetPos.z - rayOrigin.z) / forwardDirection.z;
    if (rayDistance > 0.0f && rayDistance < maxRayDistance)
    {
        resolvedPoint.x = rayOrigin.x + rayDistance * forwardDirection.x;
        resolvedPoint.y = rayOrigin.y + rayDistance * forwardDirection.y;
        resolvedPoint.z = targetPos.z;
    }
    return resolvedPoint;
}

struct CameraPose
{
    Vec3  position = {};
    float yawDeg   = 0.0f;
    float pitchDeg = -90.0f;
};

class FreeFlyLifecycleDouble
{
public:
    static constexpr float MIN_PITCH_DEG = -160.0f;
    static constexpr float MAX_PITCH_DEG = -20.0f;

    void OnActivate(const CameraPose& inheritedPose)
    {
        if (m_hasSavedState)
            return;

        m_position = inheritedPose.position;
        m_yawDeg   = inheritedPose.yawDeg;
        m_pitchDeg = std::clamp(inheritedPose.pitchDeg, MIN_PITCH_DEG, MAX_PITCH_DEG);
    }

    void OnDeactivate()
    {
        m_isLooking     = false;
        m_hasSavedState = true;
    }

    void Reset()
    {
        m_position      = {};
        m_yawDeg        = 0.0f;
        m_pitchDeg      = 0.0f;
        m_isLooking     = false;
        m_hasSavedState = false;
    }

    void MoveTo(const Vec3& nextPos, float nextYawDeg, float nextPitchDeg)
    {
        m_position  = nextPos;
        m_yawDeg    = nextYawDeg;
        m_pitchDeg  = nextPitchDeg;
        m_isLooking = true;
    }

    const Vec3& Position() const { return m_position; }
    float       YawDeg() const { return m_yawDeg; }
    float       PitchDeg() const { return m_pitchDeg; }
    bool        HasSavedState() const { return m_hasSavedState; }
    bool        IsLooking() const { return m_isLooking; }

private:
    Vec3  m_position      = {};
    float m_yawDeg        = 0.0f;
    float m_pitchDeg      = 0.0f;
    bool  m_isLooking     = false;
    bool  m_hasSavedState = false;
};

class OrbitalActivationGateDouble
{
public:
    void OnActivate() { m_justActivated = true; }

    void Update(int mouseWheelTicks, float dragDeltaYawDeg)
    {
        if (!m_justActivated)
            HandleInput(mouseWheelTicks, dragDeltaYawDeg);

        if (m_justActivated)
        {
            m_justActivated = false;
            return;
        }
        ++m_transformUpdates;
    }

    int   HandleInputCalls() const { return m_handleInputCalls; }
    int   TransformUpdates() const { return m_transformUpdates; }
    float Radius() const { return m_radius; }
    float DeltaYawDeg() const { return m_deltaYawDeg; }

private:
    void HandleInput(int mouseWheelTicks, float dragDeltaYawDeg)
    {
        ++m_handleInputCalls;
        m_radius -= static_cast<float>(mouseWheelTicks) * 150.0f;
        m_deltaYawDeg += dragDeltaYawDeg;
    }

    bool  m_justActivated    = false;
    int   m_handleInputCalls = 0;
    int   m_transformUpdates = 0;
    float m_radius           = 1950.0f;
    float m_deltaYawDeg      = 0.0f;
};

enum class TestCameraMode
{
    Default,
    Orbital,
    FreeFly
};

enum class TestScene
{
    LoginScene,
    MainScene
};

class CameraManagerDouble
{
public:
    void Initialize()
    {
        m_initialized  = true;
        m_currentMode  = TestCameraMode::Default;
        ++m_initCount;
    }

    bool SetCameraMode(TestCameraMode targetMode, TestScene currentScene)
    {
        if (!m_initialized)
            Initialize();

        if (targetMode == m_currentMode)
            return false;

        if (targetMode == TestCameraMode::Orbital && currentScene != TestScene::MainScene)
            return false;

        if (m_currentMode == TestCameraMode::FreeFly)
            m_freeFly.OnDeactivate();

        if (targetMode == TestCameraMode::FreeFly)
            m_freeFly.OnActivate(m_scenePose);

        m_currentMode = targetMode;
        return true;
    }

    void Update(TestScene currentScene)
    {
        if (!m_initialized)
            Initialize();

        if (currentScene != TestScene::MainScene)
        {
            if (m_currentMode != TestCameraMode::Default)
                SetCameraMode(TestCameraMode::Default, currentScene);
            m_freeFly.Reset();
        }
    }

    bool                   IsInitialized() const { return m_initialized; }
    int                    InitCount() const { return m_initCount; }
    TestCameraMode         CurrentMode() const { return m_currentMode; }
    FreeFlyLifecycleDouble& FreeFly() { return m_freeFly; }
    void                   SetScenePose(const CameraPose& pose) { m_scenePose = pose; }

private:
    bool                   m_initialized = false;
    int                    m_initCount   = 0;
    TestCameraMode         m_currentMode = TestCameraMode::Default;
    CameraPose             m_scenePose   = {};
    FreeFlyLifecycleDouble m_freeFly;
};
}  // namespace

TEST_CASE("ConvexHullCCW handles zero points, single point, and zero capacity")
{
    std::array<Point2D, 4> outHull = {{{-1.0f, -1.0f}, {-1.0f, -1.0f}, {-1.0f, -1.0f}, {-1.0f, -1.0f}}};
    const Point2D          singlePt = {12.5f, -3.25f};

    CHECK(ConvexHullCCW(&singlePt, 0, outHull.data(), 4) == 0);
    CHECK(ConvexHullCCW(&singlePt, 1, outHull.data(), 0) == 0);
    CHECK(ConvexHullCCW(nullptr, 1, outHull.data(), 4) == 0);
    CHECK(ConvexHullCCW(&singlePt, 1, nullptr, 4) == 0);

    const int singleCount = ConvexHullCCW(&singlePt, 1, outHull.data(), 4);
    REQUIRE(singleCount == 1);
    CHECK(outHull[0].x == doctest::Approx(12.5f));
    CHECK(outHull[0].y == doctest::Approx(-3.25f));
}

TEST_CASE("ConvexHullCCW builds expected hulls for two points and a four-point square")
{
    std::array<Point2D, 2> segmentPts = {{{4.0f, 2.0f}, {1.0f, 1.0f}}};
    SortPoints2D(segmentPts.data(), 2);
    std::array<Point2D, 4> segmentHull = {};
    const int              segmentCount = ConvexHullCCW(segmentPts.data(), 2, segmentHull.data(), 4);
    REQUIRE(segmentCount == 2);
    CHECK(segmentHull[0].x == doctest::Approx(1.0f));
    CHECK(segmentHull[0].y == doctest::Approx(1.0f));
    CHECK(segmentHull[1].x == doctest::Approx(4.0f));
    CHECK(segmentHull[1].y == doctest::Approx(2.0f));

    std::array<Point2D, 5> squarePts = {{{10.0f, 10.0f}, {0.0f, 0.0f}, {5.0f, 5.0f}, {10.0f, 0.0f}, {0.0f, 10.0f}}};
    SortPoints2D(squarePts.data(), 5);
    std::array<Point2D, 8> squareHull = {};
    const int              squareCount = ConvexHullCCW(squarePts.data(), 5, squareHull.data(), 8);
    REQUIRE(squareCount == 4);
    CHECK(squareHull[0].x == doctest::Approx(0.0f));
    CHECK(squareHull[0].y == doctest::Approx(0.0f));
    CHECK(squareHull[1].x == doctest::Approx(10.0f));
    CHECK(squareHull[1].y == doctest::Approx(0.0f));
    CHECK(squareHull[2].x == doctest::Approx(10.0f));
    CHECK(squareHull[2].y == doctest::Approx(10.0f));
    CHECK(squareHull[3].x == doctest::Approx(0.0f));
    CHECK(squareHull[3].y == doctest::Approx(10.0f));
}

TEST_CASE("Horizontal and near-horizontal ray-plane intersections fall back to target")
{
    const Vec3 rayOrigin = {100.0f, 200.0f, 400.0f};
    const Vec3 targetPos = {300.0f, 500.0f, 100.0f};

    const Vec3 zeroZHit = IntersectTargetZPlane(rayOrigin, {1.0f, 0.0f, 0.0f}, targetPos, ORBIT_ORIGIN_MAX_T);
    CHECK(std::isfinite(zeroZHit.x));
    CHECK(std::isfinite(zeroZHit.y));
    CHECK(std::isfinite(zeroZHit.z));
    CHECK(zeroZHit.x == doctest::Approx(targetPos.x));
    CHECK(zeroZHit.y == doctest::Approx(targetPos.y));
    CHECK(zeroZHit.z == doctest::Approx(targetPos.z));

    const Vec3 posTinyZHit = IntersectTargetZPlane(rayOrigin, {1.0f, 0.0f, 5e-7f}, targetPos, LOOKAT_MAX_T);
    CHECK(posTinyZHit.x == doctest::Approx(targetPos.x));
    CHECK(posTinyZHit.y == doctest::Approx(targetPos.y));
    CHECK(posTinyZHit.z == doctest::Approx(targetPos.z));

    const Vec3 negTinyZHit = IntersectTargetZPlane(rayOrigin, {1.0f, 0.0f, -5e-7f}, targetPos, LOOKAT_MAX_T);
    CHECK(negTinyZHit.x == doctest::Approx(targetPos.x));
    CHECK(negTinyZHit.y == doctest::Approx(targetPos.y));
    CHECK(negTinyZHit.z == doctest::Approx(targetPos.z));
}

TEST_CASE("Valid downward ray intersects target Z plane with finite coordinates")
{
    const Vec3 rayOrigin        = {100.0f, 200.0f, 500.0f};
    const Vec3 targetPos        = {300.0f, 500.0f, 100.0f};
    const Vec3 forwardDirection = {0.0f, 0.6f, -0.8f};

    // t = (100 - 500) / -0.8 = 500, so hit = (100, 200 + 300, 100) = (100, 500, 100).
    const Vec3 hitPoint = IntersectTargetZPlane(rayOrigin, forwardDirection, targetPos, LOOKAT_MAX_T);
    CHECK(std::isfinite(hitPoint.x));
    CHECK(std::isfinite(hitPoint.y));
    CHECK(std::isfinite(hitPoint.z));
    CHECK(hitPoint.x == doctest::Approx(100.0f));
    CHECK(hitPoint.y == doctest::Approx(500.0f));
    CHECK(hitPoint.z == doctest::Approx(100.0f));

    // Upward ray gives negative t and must fall back to target.
    const Vec3 upwardHit = IntersectTargetZPlane(rayOrigin, {0.0f, 0.6f, 0.8f}, targetPos, LOOKAT_MAX_T);
    CHECK(upwardHit.x == doctest::Approx(targetPos.x));
    CHECK(upwardHit.y == doctest::Approx(targetPos.y));
    CHECK(upwardHit.z == doctest::Approx(targetPos.z));
}

TEST_CASE("FreeFlyCamera Reset clears saved state and scene exit resets even after toggling back")
{
    FreeFlyLifecycleDouble freeFly;
    const CameraPose       firstScenePose  = {{100.0f, 200.0f, 300.0f}, 45.0f, -60.0f};
    const CameraPose       secondScenePose = {{900.0f, 800.0f, 150.0f}, 180.0f, -75.0f};

    freeFly.OnActivate(firstScenePose);
    freeFly.MoveTo({120.0f, 220.0f, 320.0f}, 50.0f, -55.0f);
    freeFly.OnDeactivate();
    CHECK(freeFly.HasSavedState());
    CHECK_FALSE(freeFly.IsLooking());

    // Without Reset(), re-activation preserves the saved FreeFly coordinates.
    freeFly.OnActivate(secondScenePose);
    CHECK(freeFly.Position().x == doctest::Approx(120.0f));
    CHECK(freeFly.YawDeg() == doctest::Approx(50.0f));

    // Reset() clears m_bHasSavedState so the next activation inherits the new scene pose.
    freeFly.Reset();
    CHECK_FALSE(freeFly.HasSavedState());
    freeFly.OnActivate(secondScenePose);
    CHECK(freeFly.Position().x == doctest::Approx(900.0f));
    CHECK(freeFly.Position().y == doctest::Approx(800.0f));
    CHECK(freeFly.YawDeg() == doctest::Approx(180.0f));
    CHECK(freeFly.PitchDeg() == doctest::Approx(-75.0f));

    // Leaving MAIN_SCENE after toggling out of FreeFly still resets saved state.
    CameraManagerDouble manager;
    manager.SetScenePose(firstScenePose);
    CHECK(manager.SetCameraMode(TestCameraMode::FreeFly, TestScene::MainScene));
    CHECK(manager.SetCameraMode(TestCameraMode::Default, TestScene::MainScene));
    CHECK(manager.FreeFly().HasSavedState());

    manager.Update(TestScene::LoginScene);
    CHECK(manager.CurrentMode() == TestCameraMode::Default);
    CHECK_FALSE(manager.FreeFly().HasSavedState());
}

TEST_CASE("OrbitalCamera skips HandleInput on the activation frame and processes frame two")
{
    OrbitalActivationGateDouble orbital;
    orbital.OnActivate();

    // Activation frame: input is ignored so inherited pose settles without mutation.
    orbital.Update(2, 15.0f);
    CHECK(orbital.HandleInputCalls() == 0);
    CHECK(orbital.TransformUpdates() == 0);
    CHECK(orbital.Radius() == doctest::Approx(1950.0f));
    CHECK(orbital.DeltaYawDeg() == doctest::Approx(0.0f));

    // Second frame: input and transform updates run normally.
    orbital.Update(1, 10.0f);
    CHECK(orbital.HandleInputCalls() == 1);
    CHECK(orbital.TransformUpdates() == 1);
    CHECK(orbital.Radius() == doctest::Approx(1800.0f));
    CHECK(orbital.DeltaYawDeg() == doctest::Approx(10.0f));
}

TEST_CASE("CameraManager SetCameraMode lazily initializes before first Update")
{
    CameraManagerDouble defaultManager;
    CHECK_FALSE(defaultManager.IsInitialized());
    CHECK_FALSE(defaultManager.SetCameraMode(TestCameraMode::Default, TestScene::MainScene));
    CHECK(defaultManager.IsInitialized());
    CHECK(defaultManager.InitCount() == 1);
    CHECK(defaultManager.CurrentMode() == TestCameraMode::Default);

    CameraManagerDouble orbitalManager;
    CHECK_FALSE(orbitalManager.IsInitialized());
    CHECK(orbitalManager.SetCameraMode(TestCameraMode::Orbital, TestScene::MainScene));
    CHECK(orbitalManager.IsInitialized());
    CHECK(orbitalManager.InitCount() == 1);
    CHECK(orbitalManager.CurrentMode() == TestCameraMode::Orbital);

    CameraManagerDouble loginManager;
    CHECK_FALSE(loginManager.SetCameraMode(TestCameraMode::Orbital, TestScene::LoginScene));
    CHECK(loginManager.IsInitialized());
    CHECK(loginManager.CurrentMode() == TestCameraMode::Default);
}
