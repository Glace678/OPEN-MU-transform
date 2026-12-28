#pragma once

#include "Core/Time/FrameScaling.h"

#include <algorithm>
#include <cmath>

namespace Render::Effects::JointTrail
{
// Logical index 0 always means newest, even after the fixed storage wraps.
// The caller owns the lifetime and NumTails (-1 when completely empty).
template<int Capacity>
class Ring
{
public:
    void Reset() { head_ = 0; }

    int Index(int age) const
    {
        const int slot = head_ + age;
        return slot < Capacity ? slot : slot - Capacity;
    }

    void Push(int& lastAge, int count)
    {
        head_ = head_ ? head_ - 1 : Capacity - 1;
        lastAge = std::min(lastAge + 1, std::min(count, Capacity) - 1);
    }

private:
    int head_ = 0;
};

class Clock
{
public:
    static constexpr double TickMs = 40.0;

    template<class Step>
    void Advance(double now, const Step& step)
    {
        if (!std::isfinite(now))
            return;
        constexpr int maxCatchUp = 5;
        if (!initialized_ || now < lastFrame_)
        {
            lastTick_ = lastFrame_ = now;
            initialized_ = true;
            accumulator_.Reset();
            return;
        }
        const double elapsed = now - lastFrame_;
        lastFrame_ = now;
        if (elapsed > maxCatchUp * TickMs)
        {
            accumulator_.Reset();
            lastTick_ = now - maxCatchUp * TickMs;
        }
        int count = accumulator_.Advance(static_cast<float>(std::min(elapsed / TickMs, double(maxCatchUp))));
        while (count-- > 0)
        {
            lastTick_ += TickMs;
            step(lastTick_);
        }
    }

private:
    Core::Time::ReferenceTickAccumulator accumulator_;
    double lastFrame_ = 0.;
    double lastTick_ = 0.;
    bool initialized_ = false;
};

// A fixed 60-unit cap hid valid 25 Hz lightning/projectile segments. Preserve
// normal speed-dependent gaps but never join a stale endpoint across the map.
inline float SegmentLimit(float referenceVelocity)
{
    constexpr float minimumGap = 240.f;
    constexpr float maximumGap = 800.f;
    return std::clamp(std::abs(referenceVelocity) * 2.1f, minimumGap, maximumGap);
}

inline bool PositionGapWithin(const float* a, const float* b, float limit)
{
    float distanceSquared = 0.f;
    for (int axis = 0; axis < 3; ++axis)
    {
        const float offset = a[axis] - b[axis];
        distanceSquared += offset * offset;
    }
    return distanceSquared <= limit * limit;
}

inline int AttachmentSampleCount(const float* prior, const float* current, float limit, int subdivisions)
{
    return PositionGapWithin(prior, current, limit) ? subdivisions : 1;
}

inline bool SegmentUsable(const float (&a)[4][3], const float (&b)[4][3], float velocity)
{
    float start[3]{};
    float end[3]{};
    for (int axis = 0; axis < 3; ++axis)
    {
        for (int vertex = 0; vertex < 4; ++vertex)
        {
            if (!std::isfinite(a[vertex][axis]) || !std::isfinite(b[vertex][axis]))
                return false;
        }
        start[axis] = (a[0][axis] + a[1][axis]) * 0.5f;
        end[axis] = (b[0][axis] + b[1][axis]) * 0.5f;
    }
    return PositionGapWithin(start, end, SegmentLimit(velocity));
}
// Group only commutative draws, never cross a blend/depth/side-effect
// barrier. Keep the final draw of each run last so downstream code sees
// the same last-bound texture and immediate vertex colour.
struct Draw
{
    int index;
    int texture;
    bool commutative;
};

inline void GroupAdditive(Draw* order, int count)
{
    for (int first = 0; first < count;)
    {
        if (!order[first].commutative)
        {
            ++first;
            continue;
        }
        int end = first + 1;
        while (end < count && order[end].commutative)
            ++end;
        std::sort(order + first, order + end - 1, [](const Draw& a, const Draw& b) {
            return a.texture != b.texture ? a.texture < b.texture : a.index < b.index;
        });
        first = end;
    }
}
}
