// Purpose: Keep pet flight randomness independent of shared effects and rendering.
// Entry points: Reset, Range and OneIn.
// Collaborators: The dark spirit's 25 Hz flight and attack transitions.
// Invariant: The same seed and simulated decisions produce the same float sequence.
#pragma once

#include <cstdint>

namespace GameLogic::Pets
{
class PetMotionRandom
{
public:
    void Reset(std::uint32_t seed)
    {
        m_state = seed == 0 ? 0x8c032fc1u : seed;
    }

    [[nodiscard]] float Range(float low, float high)
    {
        constexpr float unit = 1.0f / 16777216.0f;
        return low + (high - low) * (static_cast<float>(Next() >> 8) * unit);
    }

    [[nodiscard]] bool OneIn(std::uint32_t period)
    {
        return period != 0 && Next() % period == 0;
    }

private:
    std::uint32_t Next()
    {
        m_state ^= m_state << 13;
        m_state ^= m_state >> 17;
        m_state ^= m_state << 5;
        return m_state;
    }

    std::uint32_t m_state = 0x8c032fc1u;
};
}
