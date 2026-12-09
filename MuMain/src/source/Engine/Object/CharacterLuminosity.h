// Purpose: Pure read-only deterministic luminosity sampling without mutating PRNG state.
// Entry points: DeterministicLuminositySample and DeterministicHalfLuminositySample.
// Collaborators: CharacterRenderAvatarAndCloth.cpp, CharacterRenderEquipment.cpp, CharacterWeaponAndBuffAuras.cpp.
// Invariant: Repeated evaluations at identical (worldTimeMs, key, salt) return identical floats with zero rand() calls.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Engine::Characters
{
inline std::uint32_t MixVisualHash(std::uint64_t tickIndex, int key, std::uint32_t salt) noexcept
{
    std::uint64_t h = tickIndex * 0x9e3779b97f4a7c15ULL;
    h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(key)) * 0xbf58476d1ce4e5b9ULL;
    h ^= static_cast<std::uint64_t>(salt) * 0x94d049bb133111ebULL;
    h ^= h >> 30;
    h *= 0xbf58476d1ce4e5b9ULL;
    h ^= h >> 27;
    h *= 0x94d049bb133111ebULL;
    h ^= h >> 31;
    return static_cast<std::uint32_t>(h);
}

inline float DeterministicLuminositySample(double worldTimeMs, int key, std::uint32_t salt = 0u) noexcept
{
    const double clampedTime = std::isfinite(worldTimeMs) ? std::max(0.0, worldTimeMs) : 0.0;
    const auto tickIndex = static_cast<std::uint64_t>(clampedTime / 40.0);
    const std::uint32_t bucket = MixVisualHash(tickIndex, key, salt) % 30u;
    return static_cast<float>(bucket + 70u) * 0.01f;
}

inline float DeterministicHalfLuminositySample(double worldTimeMs, int key, std::uint32_t salt = 0u) noexcept
{
    return DeterministicLuminositySample(worldTimeMs, key, salt) * 0.5f;
}
}
