// Responsibility: Regression tests for SDL3 logical input scale vs physical pixel
//   viewport scale across 1.0x, 1.5x, and 2.0x HiDPI pointer, IME, and resize flows.
// Entry points: doctest TEST_CASE suites below.
// Collaborators: Core/Input/WindowInputScale.h.
// Invariants: All conversions match 640x480 reference space without pixel/point mixing.
#include <doctest.h>

#include "Core/Input/WindowInputScale.h"

using namespace Core::Input;

namespace
{
constexpr int kRefWidth  = 640;
constexpr int kRefHeight = 480;
}

TEST_CASE("Pointer mapping converts logical SDL3 coordinates across 1.0x, 1.5x, and 2.0x HiDPI")
{
    struct ScaleCase
    {
        const char* label;
        int         pixelWidthPx;
        int         pixelHeightPx;
        int         logicalWidthPts;
        int         logicalHeightPts;
        float       expectedScreenRateX;
        float       expectedInputRateX;
    };

    const ScaleCase cases[] = {
        {"1.0x standard", 1280, 720, 1280, 720, 2.0f, 2.0f},
        {"1.5x fractional", 1920, 1080, 1280, 720, 3.0f, 2.0f},
        {"2.0x Retina", 2560, 1440, 1280, 720, 4.0f, 2.0f},
    };

    for (const auto& testCase : cases)
    {
        CAPTURE(testCase.label);
        const auto metrics = ResolveWindowScaleMetrics(testCase.pixelWidthPx, testCase.pixelHeightPx,
                                                       testCase.logicalWidthPts, testCase.logicalHeightPts,
                                                       kRefWidth, kRefHeight);
        REQUIRE(metrics.has_value());
        CHECK(metrics->screenRateX == doctest::Approx(testCase.expectedScreenRateX));
        CHECK(metrics->inputRateX == doctest::Approx(testCase.expectedInputRateX));

        const auto bottomRight = LogicalPointerToReference(static_cast<float>(testCase.logicalWidthPts),
                                                           static_cast<float>(testCase.logicalHeightPts),
                                                           metrics->inputRateX, metrics->inputRateY,
                                                           kRefWidth, kRefHeight);
        CHECK(bottomRight.x == kRefWidth);
        CHECK(bottomRight.y == kRefHeight);

        const auto center = LogicalPointerToReference(static_cast<float>(testCase.logicalWidthPts) * 0.5f,
                                                      static_cast<float>(testCase.logicalHeightPts) * 0.5f,
                                                      metrics->inputRateX, metrics->inputRateY,
                                                      kRefWidth, kRefHeight);
        CHECK(center.x == 320);
        CHECK(center.y == 240);

        const auto clampedNegative = LogicalPointerToReference(-25.0f, -10.0f, metrics->inputRateX,
                                                               metrics->inputRateY, kRefWidth, kRefHeight);
        CHECK(clampedNegative.x == 0);
        CHECK(clampedNegative.y == 0);
    }
}

TEST_CASE("IME text input area stays within logical window bounds across 1.0x, 1.5x, and 2.0x HiDPI")
{
    const auto metrics1x = ResolveWindowScaleMetrics(1280, 720, 1280, 720, kRefWidth, kRefHeight);
    const auto metrics15x = ResolveWindowScaleMetrics(1920, 1080, 1280, 720, kRefWidth, kRefHeight);
    const auto metrics2x = ResolveWindowScaleMetrics(2560, 1440, 1280, 720, kRefWidth, kRefHeight);
    REQUIRE(metrics1x.has_value());
    REQUIRE(metrics15x.has_value());
    REQUIRE(metrics2x.has_value());

    for (const WindowScaleMetrics& metrics : {*metrics1x, *metrics15x, *metrics2x})
    {
        const auto area = ReferenceRectToLogicalTextInputArea(480, 360, 2, 14, metrics.inputRateX, metrics.inputRateY);
        CHECK(area.x == 960);
        CHECK(area.y == 540);
        CHECK(area.w == 4);
        CHECK(area.h == 21);
        CHECK(area.x + area.w <= metrics.logicalWidthPts);
        CHECK(area.y + area.h <= metrics.logicalHeightPts);
    }
}

TEST_CASE("Paired SDL resize events trigger a single pixel rebuild and keep exact pixel dimensions")
{
    unsigned int windowWidthPx  = 2560;
    unsigned int windowHeightPx = 1440;
    int          rebuildCount   = 0;

    // Simulate a single 2x HiDPI resize from 1280x720 pts (2560x1440 px)
    // to 1440x810 pts (2880x1620 px) emitting both WINDOW_RESIZED and
    // WINDOW_PIXEL_SIZE_CHANGED routed through SyncWindowSizeFromSDL().
    for (int eventIndex = 0; eventIndex < 2; ++eventIndex)
    {
        const auto metrics = ResolveWindowScaleMetrics(2880, 1620, 1440, 810, kRefWidth, kRefHeight);
        REQUIRE(metrics.has_value());
        const auto transition = EvaluateResizeTransition(windowWidthPx, windowHeightPx, *metrics);
        if (transition.pixelSizeChanged)
        {
            ++rebuildCount;
            windowWidthPx  = static_cast<unsigned int>(transition.metrics.pixelWidthPx);
            windowHeightPx = static_cast<unsigned int>(transition.metrics.pixelHeightPx);
        }
    }

    CHECK(rebuildCount == 1);
    CHECK(windowWidthPx == 2880u);
    CHECK(windowHeightPx == 1620u);
}

TEST_CASE("Scale resolution handles minimization zero-size fallbacks and DPI-only transitions")
{
    // SDL_GetWindowSize returning 0 during minimization falls back to physical size.
    const auto minimizedLogical = ResolveWindowScaleMetrics(2560, 1440, 0, 0, kRefWidth, kRefHeight);
    REQUIRE(minimizedLogical.has_value());
    CHECK(minimizedLogical->logicalWidthPts == 2560);
    CHECK(minimizedLogical->logicalHeightPts == 1440);
    CHECK(minimizedLogical->inputRateX == doctest::Approx(4.0f));
    CHECK(minimizedLogical->inputRateY == doctest::Approx(3.0f));

    // SDL_GetWindowSizeInPixels returning 0 falls back to logical size.
    const auto zeroPixel = ResolveWindowScaleMetrics(0, 0, 1280, 720, kRefWidth, kRefHeight);
    REQUIRE(zeroPixel.has_value());
    CHECK(zeroPixel->pixelWidthPx == 1280);
    CHECK(zeroPixel->pixelHeightPx == 720);
    CHECK(zeroPixel->screenRateX == doctest::Approx(2.0f));
    CHECK(zeroPixel->inputRateX == doctest::Approx(2.0f));

    // Both returning 0 preserves prior state by returning nullopt.
    const auto fullyMinimized = ResolveWindowScaleMetrics(0, 0, 0, 0, kRefWidth, kRefHeight);
    CHECK_FALSE(fullyMinimized.has_value());

    // Moving between displays where physical pixels stay 1920x1080 but logical scale
    // changes from 1.0x (1920x1080) to 1.5x (1280x720) updates inputRate without a pixel rebuild.
    const auto dpiOnly = ResolveWindowScaleMetrics(1920, 1080, 1280, 720, kRefWidth, kRefHeight);
    REQUIRE(dpiOnly.has_value());
    const auto transition = EvaluateResizeTransition(1920u, 1080u, *dpiOnly);
    CHECK_FALSE(transition.pixelSizeChanged);
    CHECK(transition.metrics.inputRateX == doctest::Approx(2.0f));
    CHECK(transition.metrics.screenRateX == doctest::Approx(3.0f));
}
