// Responsibility: step and clamp custom camera distance on special-camera terrain tiles.
// Entry point: StepCustomCameraDistance().
// Collaborators: DefaultCamera::UpdateCustomCameraDistance() and CameraConstants.h.
// Invariants: returned distance stays within [0.0f, CUSTOM_CAMERA_DISTANCE1] and never
// inverts direction when animationFactor is non-positive.
#pragma once

#include <algorithm>
#include <cmath>

#include "CameraConstants.h"

constexpr float CUSTOM_CAMERA_RAMP_UNITS_PER_TICK = 10.0f;

inline float StepCustomCameraDistance(
    float currentDistance,
    float animationFactor,
    bool isCameraUpTile)
{
    constexpr float maxCustomDistance =
        static_cast<float>(CUSTOM_CAMERA_DISTANCE1);
    const float clampedDistance = std::isfinite(currentDistance)
        ? std::clamp(currentDistance, 0.0f, maxCustomDistance)
        : 0.0f;
    if (!std::isfinite(animationFactor) || animationFactor <= 0.0f)
    {
        return clampedDistance;
    }

    const float rampStep =
        CUSTOM_CAMERA_RAMP_UNITS_PER_TICK * animationFactor;
    const float nextDistance = isCameraUpTile
        ? (clampedDistance + rampStep)
        : (clampedDistance - rampStep);
    return std::clamp(nextDistance, 0.0f, maxCustomDistance);
}
