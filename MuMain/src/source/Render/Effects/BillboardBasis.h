#pragma once
#include <array>
#include <cmath>

namespace Render::Effects
{
// The sprite pass renders in eye space. Snapshot the camera's right/up/depth
// rows once per pass; transform one centre, then form the four corners from
// the two 2D basis vectors. There is no per-corner matrix or trig evaluation.
class BillboardBasis
{
    std::array<std::array<float, 4>, 3> row;
public:
    explicit BillboardBasis(const float (&view)[3][4])
    {
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 4; ++j) row[i][j] = view[i][j];
    }
    template<class Emit>
    void Quad(const float* p, float hx, float hy, float degrees, Emit emit) const
    {
        auto transform = [&](int i) { const auto& r = row[i]; return p[0]*r[0]+p[1]*r[1]+p[2]*r[2]+r[3]; };
        const float x = transform(0), y = transform(1), z = transform(2);
        float cx = hx, sx = 0.f, cy = hy, sy = 0.f;
        if (degrees != 0.f)
        {
            constexpr float rad = 3.14159265358979323846f / 180.f;
            const float cosine = std::cos(degrees*rad), sine = std::sin(degrees*rad);
            cx = hx*cosine; sx = hx*sine; cy = hy*cosine; sy = hy*sine;
        }
        emit(0.f,1.f,x-cx+sy,y-sx-cy,z);
        emit(1.f,1.f,x+cx+sy,y+sx-cy,z);
        emit(1.f,0.f,x+cx-sy,y+sx+cy,z);
        emit(0.f,0.f,x-cx-sy,y-sx+cy,z);
    }
};
}
