#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Render::Effects::Ribbon
{
// Order-preserving indexed strip: each new segment references its predecessor's
// end pair if the surface and constant segment color did not change. Faces are
// still emitted in original A/B order, so no draw or triangle is approximated.
struct Vertex
{
    float x, y, z;
    std::array<std::uint8_t, 4> info; // age, local joint index, surface/side, color region
};
static_assert(sizeof(Vertex) == 16);
struct Mesh
{
    std::vector<Vertex> vertices;
    std::vector<std::uint16_t> indices;

    template<class Segment, class Sample, class Color>
    void Append(int joint, int count, unsigned faces, Segment accepted, Sample sample, Color color)
    {
        std::uint16_t end[2][2]{};
        int previousColor = -1;
        auto push = [&](int age, int face, int side, int shade) {
            constexpr int source[2][2] = {{2, 3}, {0, 1}};
            const auto& p = sample(age)[source[face][side]];
            const auto i = static_cast<std::uint16_t>(vertices.size());
            vertices.push_back({p[0], p[1], p[2],
                {static_cast<std::uint8_t>(age), static_cast<std::uint8_t>(joint),
                 static_cast<std::uint8_t>(face * 2 + side), static_cast<std::uint8_t>(shade)}});
            return i;
        };
        for (int j = 0; j < count; ++j)
        {
            if (!accepted(j)) { previousColor = -1; continue; }
            const int shade = color(j);
            for (int face = 0; face < 2; ++face)
            {
                if (!(faces & (1u << face))) continue;
                const auto a = previousColor == shade ? end[face][0] : push(j, face, 0, shade);
                const auto b = previousColor == shade ? end[face][1] : push(j, face, 1, shade);
                const auto c = push(j + 1, face, 1, shade);
                const auto d = push(j + 1, face, 0, shade);
                indices.insert(indices.end(), {a, b, c, a, c, d});
                end[face][0] = d; end[face][1] = c;
            }
            previousColor = shade;
        }
    }
};

inline int Shade(int age, double fadeValue)
{
    const double whole = std::trunc(fadeValue);
    if (whole == age) return 2;
    return whole < age ? 1 : 3;
}

inline std::array<float,2> UV(int age, int surfaceSide, int count, int denominator, int reverse,
                              bool tiled, bool thunder, float scroll)
{
    const bool rear = surfaceSide >= 2;
    float u = 0.f;
    if (tiled)
    {
        u = (count - age) / 16.f;
    }
    else if (reverse == 3)
    {
        u = 1.f - float(age) / denominator;
    }
    else
    {
        u = float(count - age) / denominator;
    }
    if (thunder) u = u * 2.f - scroll;
    if (tiled) { scroll *= 2.f; u = u * 2.f - scroll; }
    if (reverse == 2) u = 1.f - u;
    if (thunder && rear) u += scroll * 2.f;
    return {u, static_cast<float>(((surfaceSide % 2 == 0) != rear) != (reverse == 1))};
}
}
