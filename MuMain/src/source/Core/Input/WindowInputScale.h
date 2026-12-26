// Responsibility: Separate SDL3 logical window input scale (points) from physical
//   drawable viewport scale (pixels) when converting pointer and IME coordinates.
// Entry points: ResolveWindowScaleMetrics, LogicalPointerToReference,
//   ReferenceRectToLogicalTextInputArea, EvaluateResizeTransition.
// Collaborators: Winmain.cpp (SDL3 window sync, mouse, and portable text input).
// Invariants:
//   - Physical pixel dimensions drive g_fScreenRate_x/y (OpenGL viewport & fonts).
//   - Logical window dimensions drive g_fInputRate_x/y (SDL3 mouse & IME rects).
//   - When SDL_GetWindowSize returns <= 0 (e.g. minimized), logical size falls back
//     to physical pixel size; when both are <= 0, no metrics are emitted.
#pragma once

#include <algorithm>
#include <optional>

namespace Core::Input
{

struct WindowScaleMetrics
{
    int   pixelWidthPx    = 0;
    int   pixelHeightPx   = 0;
    int   logicalWidthPts = 0;
    int   logicalHeightPts = 0;
    float screenRateX     = 1.0f;
    float screenRateY     = 1.0f;
    float inputRateX      = 1.0f;
    float inputRateY      = 1.0f;
};

struct ReferencePoint
{
    int x = 0;
    int y = 0;
};

struct LogicalTextInputArea
{
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

struct ResizeTransitionResult
{
    bool               pixelSizeChanged = false;
    WindowScaleMetrics metrics{};
};

inline std::optional<WindowScaleMetrics> ResolveWindowScaleMetrics(int pixelWidthPx, int pixelHeightPx,
                                                                   int logicalWidthPts, int logicalHeightPts,
                                                                   int referenceWidth, int referenceHeight)
{
    if (referenceWidth <= 0 || referenceHeight <= 0)
        return std::nullopt;

    const bool hasPixelSize   = (pixelWidthPx > 0 && pixelHeightPx > 0);
    const bool hasLogicalSize = (logicalWidthPts > 0 && logicalHeightPts > 0);
    if (!hasPixelSize && !hasLogicalSize)
        return std::nullopt;

    const int resolvedPixelW   = hasPixelSize ? pixelWidthPx : logicalWidthPts;
    const int resolvedPixelH   = hasPixelSize ? pixelHeightPx : logicalHeightPts;
    const int resolvedLogicalW = hasLogicalSize ? logicalWidthPts : resolvedPixelW;
    const int resolvedLogicalH = hasLogicalSize ? logicalHeightPts : resolvedPixelH;

    WindowScaleMetrics metrics{};
    metrics.pixelWidthPx     = resolvedPixelW;
    metrics.pixelHeightPx    = resolvedPixelH;
    metrics.logicalWidthPts  = resolvedLogicalW;
    metrics.logicalHeightPts = resolvedLogicalH;
    metrics.screenRateX      = static_cast<float>(resolvedPixelW) / static_cast<float>(referenceWidth);
    metrics.screenRateY      = static_cast<float>(resolvedPixelH) / static_cast<float>(referenceHeight);
    metrics.inputRateX       = static_cast<float>(resolvedLogicalW) / static_cast<float>(referenceWidth);
    metrics.inputRateY       = static_cast<float>(resolvedLogicalH) / static_cast<float>(referenceHeight);
    return metrics;
}

inline ReferencePoint LogicalPointerToReference(float logicalX, float logicalY, float inputRateX, float inputRateY,
                                                int referenceWidth, int referenceHeight)
{
    if (referenceWidth <= 0 || referenceHeight <= 0)
        return {};

    const float safeRateX = (inputRateX > 0.0f) ? inputRateX : 1.0f;
    const float safeRateY = (inputRateY > 0.0f) ? inputRateY : 1.0f;
    const int   rawX      = static_cast<int>(logicalX / safeRateX);
    const int   rawY      = static_cast<int>(logicalY / safeRateY);

    return {std::clamp(rawX, 0, referenceWidth), std::clamp(rawY, 0, referenceHeight)};
}

inline LogicalTextInputArea ReferenceRectToLogicalTextInputArea(int refX, int refY, int refW, int refH,
                                                                float inputRateX, float inputRateY)
{
    const float safeRateX = (inputRateX > 0.0f) ? inputRateX : 1.0f;
    const float safeRateY = (inputRateY > 0.0f) ? inputRateY : 1.0f;

    return {static_cast<int>(refX * safeRateX), static_cast<int>(refY * safeRateY),
            static_cast<int>(refW * safeRateX), static_cast<int>(refH * safeRateY)};
}

inline ResizeTransitionResult EvaluateResizeTransition(unsigned int currentPixelWidthPx,
                                                       unsigned int currentPixelHeightPx,
                                                       const WindowScaleMetrics& metrics)
{
    const bool changed = (currentPixelWidthPx != static_cast<unsigned int>(metrics.pixelWidthPx) ||
                          currentPixelHeightPx != static_cast<unsigned int>(metrics.pixelHeightPx));
    return {changed, metrics};
}

}  // namespace Core::Input
