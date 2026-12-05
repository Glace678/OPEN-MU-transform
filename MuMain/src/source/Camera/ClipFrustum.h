#pragma once

#include <array>
#include <algorithm>
#include <limits>
#include <cmath>
#include <cstdint>

namespace Camera
{
// Six inward-facing planes from the actual OpenGL clip transform. Matrix input
// is column-major, clip = projection * view * position (not a model transform).
class ClipFrustum
{
public:
    using Mask = std::uint8_t;
    static constexpr Mask AllPlanes = 0x3f;

    struct Box
    {
        float min[3];
        float max[3];
    };

    void Build(const float* projection, const float* view)
    {
        // Extract from the product in double precision. In particular, keep
        // the small R3 - R2 difference on the perspective far plane.
        double clip[4][4]{};
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 4; ++col)
                for (int k = 0; k < 4; ++k)
                    clip[row][col] += static_cast<double>(projection[4 * k + row]) * view[4 * col + k];
        valid_ = true;
        for (int axis = 0; axis < 3; ++axis)
        {
            for (int side = 0; side < 2; ++side)
            {
                auto& plane = planes_[2 * axis + side];
                const double sign = side == 0 ? 1. : -1.;
                for (int i = 0; i < 4; ++i)
                    plane[i] = clip[3][i] + sign * clip[axis][i];
                const double length = std::sqrt(plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2]);
                if (!(length > 0.) || !std::isfinite(length) || !std::isfinite(plane[3]))
                {
                    valid_ = false;
                    return;
                }
                for (double& coefficient : plane)
                    coefficient /= length;
            }
        }
    }

    // Remove planes containing the entire box so its descendants need not
    // test them. An invalid view or non-finite geometry fails open.
    bool Refine(const Box& box, Mask& mask) const
    {
        if (!valid_)
        {
            mask = 0;
            return true;
        }
        for (int axis = 0; axis < 3; ++axis)
            if (!std::isfinite(box.min[axis]) || !std::isfinite(box.max[axis]))
                return true;

        for (int i = 0; i < 6; ++i)
        {
            const Mask bit = static_cast<Mask>(1U << i);
            if (!(mask & bit))
                continue;
            const auto& p = planes_[i];
            double best = p[3];
            double worst = p[3];
            for (int axis = 0; axis < 3; ++axis)
            {
                const bool positive = p[axis] >= 0.;
                best += p[axis] * (positive ? box.max[axis] : box.min[axis]);
                worst += p[axis] * (positive ? box.min[axis] : box.max[axis]);
            }
            if (best < -Tolerance)
                return false;
            if (worst > Tolerance)
                mask = static_cast<Mask>(mask & ~bit);
        }
        return true;
    }

    // A legacy caller supplying only XY cannot safely choose a terrain Z for
    // a tall building or flying actor. For each plane derive the necessary
    // interval of Z for the horizontal box; reject only if no common Z exists.
    // Maximizing over XY separately for each plane may keep a few extra boxes.
    bool MayIntersectColumn(double x, double y, double halfWidth) const
    {
        if (!valid_ || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(halfWidth)) return true;
        double low = -std::numeric_limits<double>::infinity();
        double high = std::numeric_limits<double>::infinity();
        for (const auto& p : planes_)
        {
            const double d = p[0]*x + p[1]*y + p[3] + (std::abs(p[0])+std::abs(p[1]))*halfWidth + Tolerance;
            if (p[2] > 0.) low = std::max(low, -d/p[2]);
            else if (p[2] < 0.) high = std::min(high, -d/p[2]);
            else if (d < 0.) return false;
            if (high < low) return false;
        }
        return true;
    }

    bool TestSphere(const float* center, float radius) const
    {
        if (!valid_ || !(radius >= 0.f))
            return true;
        for (const auto& p : planes_)
            if (p[0] * center[0] + p[1] * center[1] + p[2] * center[2] + p[3] < -radius - Tolerance)
                return false;
        return true;
    }

private:
    static constexpr double Tolerance = 0.05; // world units; conservative at raster edges
    std::array<std::array<double, 4>, 6> planes_{};
    bool valid_ = false;
};
}
