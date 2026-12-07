// Purpose: Advance a rage fighter afterimage with a repeatable world-time clock.
// Entry points: Start, Advance, and WithinTravelLimit.
// Collaborators: CDummyUnit and the shared pet reference clock.
// Invariant: Preserve the original per-tick path, animation scaling and alpha.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "GameLogic/Pets/PetFixedStep.h"

namespace GameLogic::Social
{
class MonkDummyMotion
{
public:
    using Point = std::array<float, 3>;

    void Start(const Point& start, const Point& target, double nowMs)
    {
        m_position = start;
        m_start = start;
        for (std::size_t i = 0; i < m_direction.size(); ++i)
            m_direction[i] = target[i] - start[i];
        NormalizeDirection();
        ResetAnimation();
        m_clock = {};
        m_clock.Advance(nowMs, [](double) {});
    }

    void ResetAnimation()
    {
        m_distanceFrame = 0.0f;
        m_animationFrame = 0.0f;
        m_alpha = 0.2f;
    }

    void Advance(double nowMs, bool rescale)
    {
        m_clock.Advance(nowMs, [&](double) {
            if (WithinTravelLimit())
                Step(rescale);
        });
    }

    [[nodiscard]] Point& Position() { return m_position; }
    [[nodiscard]] Point& StartPosition() { return m_start; }
    [[nodiscard]] float Animation(bool rescale = false) const
    {
        return rescale ? m_animationFrame * AnimationScale : m_animationFrame;
    }

    [[nodiscard]] float Alpha() const { return m_alpha; }
    [[nodiscard]] bool WithinTravelLimit() const { return DistanceFromStart() <= 500.0f; }

private:
    static constexpr float AnimationScale = 30.0f;

    float DistanceFromStart() const
    {
        float squares = 0.0f;
        for (std::size_t i = 0; i < m_position.size(); ++i)
        {
            const float delta = m_start[i] - m_position[i];
            squares += delta * delta;
        }
        return std::sqrt(squares);
    }

    void NormalizeDirection()
    {
        float squares = 0.0f;
        for (float value : m_direction)
            squares += value * value;
        const float length = std::sqrt(squares);
        if (length != 0.0f)
        {
            for (float& value : m_direction)
                value /= length;
        }
    }

    void Step(bool rescale)
    {
        if (DistanceFromStart() > 300.0f)
            m_alpha = std::max(0.0f, m_alpha - 0.07f);
        else
            m_alpha = std::min(0.6f, m_alpha + 0.02f);

        m_distanceFrame += 0.7f;
        m_animationFrame += 0.05f;
        if (m_animationFrame >= 2.0f)
            m_animationFrame = 1.9f;

        const float distance = m_distanceFrame * 0.7f * (rescale ? AnimationScale : 1.0f);
        NormalizeDirection();
        for (std::size_t i = 0; i < m_position.size(); ++i)
            m_position[i] += m_direction[i] * distance;
    }

    Pets::FixedClock m_clock;
    Point m_position{};
    Point m_start{};
    Point m_direction{};
    float m_distanceFrame{};
    float m_animationFrame{};
    float m_alpha = 0.2f;
};
}
