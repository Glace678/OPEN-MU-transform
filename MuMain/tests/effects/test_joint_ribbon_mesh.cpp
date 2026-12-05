#include "Render/Effects/JointRibbonMesh.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace Ribbon = Render::Effects::Ribbon;

void Require(bool condition, const char* why)
{
    if (!condition) { std::fprintf(stderr, "%s\n", why); std::exit(1); }
}

int main()
{
    using Point = std::array<float, 3>;
    std::array<std::array<Point, 4>, 200> quad{};
    for (int age = 0; age < 200; ++age)
        for (int side = 0; side < 4; ++side) quad[age][side] = {float(age), float(side), float(age + side)};

    // Independent reference: emit the six vertices of every old GL_QUADS face
    // explicitly, keeping each segment's face order and discrete color boundary.
    for (unsigned mask : {1u, 2u, 3u})
        for (int reverse = 0; reverse <= 3; ++reverse)
            for (bool tiled : {false, true})
                for (bool thunder : {false, true})
                    for (double fade : {-2.2, -0.1, 7.999, 46.5, 201.})
                    {
                        constexpr int count = 199;
                        Ribbon::Mesh mesh;
                        auto visible = [](int a) { return a != 2 && a != 5 && a != 77; };
                        mesh.Append(31, count, mask, visible, [&](int a) -> const auto& { return quad[a]; },
                            [&](int a){ return Ribbon::Shade(a, fade); });
                        std::size_t cursor{};
                        for (int a = 0; a < count; ++a)
                        {
                            if (!visible(a)) continue;
                            const int legacyWhole = static_cast<int>(fade);
                            const int shade = legacyWhole == a ? 2 : legacyWhole < a ? 1 : 3;
                            for (int f = 0; f < 2; ++f)
                            {
                                if (!(mask & (1u << f))) continue;
                                constexpr int localSides[] = {0,1,1,0,1,0};
                                constexpr int localAge[] = {0,0,1,0,1,1};
                                for (int k = 0; k < 6; ++k)
                                {
                                    Require(cursor < mesh.indices.size(), "missing triangle index");
                                    const auto& v = mesh.vertices.at(mesh.indices[cursor++]);
                                    const int age = a + localAge[k];
                                    const int side = localSides[k] + (f ? 0 : 2);
                                    Require(v.x == float(age) && v.y == float(side) && v.z == float(age + side),
                                            "triangle vertex mismatch");
                                    Require(v.info[0] == age && v.info[1] == 31 && v.info[2] == f*2 + localSides[k] &&
                                            v.info[3] == shade, "triangle metadata mismatch");
                                    constexpr float phase = .43f;
                                    float legacyU = tiled ? (count-age)/16.f : reverse == 3 ? 1.f-age/198.f : (count-age)/198.f;
                                    float scroll = phase;
                                    if (thunder) { legacyU *= 2.f; legacyU -= scroll; }
                                    if (tiled) { scroll *= 2.f; legacyU *= 2.f; legacyU -= scroll; }
                                    if (reverse == 2) legacyU = 1.f - legacyU;
                                    if (f && thunder) legacyU += scroll * 2.f;
                                    const bool isV2 = f ? localSides[k] == 1 : localSides[k] == 0;
                                    const float legacyV = reverse == 1 ? float(!isV2) : float(isV2);
                                    const auto uv = Ribbon::UV(age, v.info[2], count, 198, reverse, tiled, thunder, phase);
                                    Require(uv[0] == legacyU && uv[1] == legacyV, "per-face scroll or reverse UV mismatch");
                                }
                            }
                        }
                        Require(cursor == mesh.indices.size(), "extra geometry");
                    }
    Ribbon::Mesh maxRun;
    for (int i = 0; i < 64; ++i)
        maxRun.Append(i, 199, 3, [](int) { return true; }, [&](int a)->const auto& { return quad[a]; },
            [](int a) { return Ribbon::Shade(a, 22.5); });
    Require(maxRun.vertices.size() < 65536 && maxRun.indices.size() == 64u*199u*12u,
            "16-bit draw capacity or topology drift");
    const std::size_t resident = maxRun.vertices.size()*sizeof(Ribbon::Vertex) + maxRun.indices.size()*2;
    const std::size_t legacy = maxRun.indices.size()*36;
    Require(resident * 4 < legacy, "compact resident representation no longer reduces bytes 4x");
    std::printf("joint ribbon indexed topology / UV / capacity OK: %zu vs %zu geometry bytes\n", resident, legacy);
}
