// Purpose: sample authored material phases and isolate shared mesh lighting.
// Entry points: StormAtlasU, SymbolLight and ScopedBodyLight.
// Collaborators: part-material families, character previews and headless tests.
// Invariant: samples depend on time only; no draw advances simulation.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace PartMaterial
{
inline double TickInCycle(double milliseconds, double cycleTicks)
{
    if (!std::isfinite(milliseconds) || milliseconds <= 0.0)
        return 0.0;
    return std::fmod(std::floor(milliseconds / 40.0), cycleTicks);
}

inline float StormAtlasU(double milliseconds)
{
    const int column = static_cast<int>(TickInCycle(milliseconds, 16.0)) / 4;
    return static_cast<float>(column) * 0.25f;
}

inline float ShieldJitter(double milliseconds, int model, unsigned channel)
{
    auto key = static_cast<std::uint32_t>(TickInCycle(milliseconds, 4294967296.0));
    key ^= static_cast<std::uint32_t>(model) * 0x9e3779b9u + channel;
    key ^= key >> 16;
    key *= 0x85ebca6bu;
    key ^= key >> 13;
    return static_cast<float>(key % 10u) * 0.1f;
}

inline float SymbolLight(double milliseconds)
{
    // 0.50 at birth, 1.00 at tick 50, 0.01 at tick 149, then up again.
    const auto phase = std::fmod(TickInCycle(milliseconds, 198.0) + 49.0, 198.0);
    return static_cast<float>((100.0 - std::abs(99.0 - phase)) * 0.01);
}

class ScopedBodyLight
{
public:
    explicit ScopedBodyLight(float (&value)[3]) noexcept
        : light(value), before{value[0], value[1], value[2]} {}
    ~ScopedBodyLight() { std::copy(before.begin(), before.end(), light); }
    ScopedBodyLight(const ScopedBodyLight&) = delete;
    ScopedBodyLight& operator=(const ScopedBodyLight&) = delete;

private:
    float (&light)[3];
    std::array<float, 3> before;
};

template<class Mesh>
class ScopedMaterialState
{
public:
    explicit ScopedMaterialState(Mesh& value) noexcept
        : model(value), light(value.BodyLight), stream(value.StreamMesh), hide(value.HideSkin),
          origin(std::to_array(value.BodyOrigin)), angle(std::to_array(value.BodyAngle)) {}
    ~ScopedMaterialState()
    {
        model.StreamMesh = stream;
        model.HideSkin = hide;
        std::copy(origin.begin(), origin.end(), model.BodyOrigin);
        std::copy(angle.begin(), angle.end(), model.BodyAngle);
    }
    ScopedMaterialState(const ScopedMaterialState&) = delete;
    ScopedMaterialState& operator=(const ScopedMaterialState&) = delete;

private:
    Mesh& model;
    ScopedBodyLight light;
    decltype(Mesh::StreamMesh) stream;
    decltype(Mesh::HideSkin) hide;
    std::array<float, 3> origin, angle;
};

}
