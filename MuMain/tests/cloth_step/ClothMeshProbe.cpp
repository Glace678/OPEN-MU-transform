// 职责：在 BMD 公共写回路径检查同一网格的位姿与法线插值。
// 不变量：不需要 OpenGL 上下文，不替换网格拓扑、求解或法线阶段。
#include "stdafx.h"
#include "Engine/Physics/PhysicsManager.h"
#include "ClothFixture.h"

#include <array>
#include <cmath>
#include <cstdio>

namespace
{
using Point = std::array<float, 3>;

struct SampleMesh
{
    ClothFixture::Scene scene;
    Mesh_t mesh;
    Vertex_t vertices[3]{};
    Normal_t normals[1]{};
    Triangle_t triangle[1]{};
    explicit SampleMesh(float spanX = 10.f)
    {
        scene.model.Meshs = &mesh;
        scene.model.NumMeshs = 1;
        mesh.Vertices = vertices;
        mesh.Normals = normals;
        mesh.Triangles = triangle;
        mesh.NumVertices = 3;
        mesh.NumNormals = mesh.NumTriangles = 1;
        vertices[0].Node = 0;
        vertices[1].Node = vertices[2].Node = 1;
        Vector(0.f, 0.f, 0.f, VertexTransform[0][0]);
        Vector(spanX, 0.f, -4.f, VertexTransform[0][1]);
        Vector(0.f, 12.f, 0.f, VertexTransform[0][2]);
        triangle[0].VertexIndex[0] = 0;
        triangle[0].VertexIndex[1] = 1;
        triangle[0].VertexIndex[2] = 2;
    }
    ~SampleMesh()
    {
        scene.model.Meshs = nullptr;
        scene.model.NumMeshs = 0;
    }
};

class FreeMeshProbe : public CPhysicsClothMesh
{
public:
    bool HasLooseLinks() const { return !m_topology.loose.empty(); }

    bool HasPendingOneTimeMoves()
    {
        for (std::size_t i = 1; i < m_pVertices.size(); ++i)
        {
            vec3_t before{}, after{}, probe{1.f, 0.f, 0.f};
            m_pVertices[i].GetPosition(&before);
            m_pVertices[i].AddOneTimeMove(probe);
            m_pVertices[i].DoOneTimeMove();
            m_pVertices[i].GetPosition(&after);
            if (std::abs((after[0] - before[0]) - 1.f) > 1.e-5f ||
                std::abs(after[1] - before[1]) > 1.e-5f ||
                std::abs(after[2] - before[2]) > 1.e-5f)
            {
                return true;
            }
        }
        return false;
    }
};

bool StepFreeMeshTicks(FreeMeshProbe& cloth, int tickCount)
{
    for (int tick = 1; tick <= tickCount; ++tick)
    {
        WorldTime = ClothFixture::periodMs * tick;
        if (!cloth.Move2(ClothFixture::timeStep, ClothFixture::substeps)) return false;
    }
    return true;
}

bool CheckFreeMeshNoLeakedMoves()
{
    SampleMesh model(20.f);
    FreeMeshProbe cloth;
    if (!cloth.Create(&model.scene.owner, 0, 0, PCT_COTTON, 0)) return false;
    if (!cloth.HasLooseLinks()) return false;
    if (!StepFreeMeshTicks(cloth, 50)) return false;
    return !cloth.HasPendingOneTimeMoves();
}

float MinSphereDistance(FreeMeshProbe& cloth, float centerX, float centerY, float centerZ)
{
    float minDistance = INFINITY;
    for (int i = 0; i < cloth.GetVerticesCount(); ++i)
    {
        vec3_t pos{}, vel{};
        cloth.GetSimulationState(i, pos, vel);
        const float dx = pos[0] - centerX;
        const float dy = pos[1] - centerY;
        const float dz = pos[2] - centerZ;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!std::isfinite(distance)) return -1.f;
        minDistance = (std::min)(minDistance, distance);
    }
    return minDistance;
}

bool CheckFreeMeshSphereCollision()
{
    SampleMesh model(20.f);
    FreeMeshProbe cloth;
    if (!cloth.Create(&model.scene.owner, 0, 0, PCT_COTTON, 0)) return false;
    if (!cloth.HasLooseLinks()) return false;
    constexpr float centerX = 0.f, centerY = 0.f, centerZ = -24.f, radius = 15.f;
    cloth.AddCollisionSphere(centerX, centerY, centerZ, radius, 0);
    const float minAllowedDistance = radius * 0.65f;
    float minDistance = radius * 2.f;
    for (int tick = 1; tick <= 50; ++tick)
    {
        WorldTime = ClothFixture::periodMs * tick;
        if (!cloth.Move2(ClothFixture::timeStep, ClothFixture::substeps)) return false;
        const float tickMin = MinSphereDistance(cloth, centerX, centerY, centerZ);
        if (tickMin < 0.f) return false;
        minDistance = (std::min)(minDistance, tickMin);
    }
    std::fprintf(stderr, "free_mesh_sphere min_distance=%.4f radius=%.2f min_allowed=%.4f\n",
                 minDistance, radius, minAllowedDistance);
    return minDistance >= minAllowedDistance;
}

Point DrawAt(CPhysicsClothMesh& cloth, double time)
{
    WorldTime = time;
    if (!cloth.Move2(ClothFixture::timeStep, ClothFixture::substeps)) return {};
    cloth.Render();
    const float* normal = NormalTransform[0][0];
    return {normal[0], normal[1], normal[2]};
}
}

bool CheckMeshInterpolation()
{
    SampleMesh model;
    CPhysicsClothMesh cloth;
    if (!cloth.Create(&model.scene.owner, 0, 0, PCT_COTTON, 0)) return false;
    const auto prior = DrawAt(cloth, 40.);
    const auto mid = DrawAt(cloth, 60.);
    const auto next = DrawAt(cloth, 80.);
    vec3_t expected;
    for (int axis = 0; axis < 3; ++axis) expected[axis] = (prior[axis] + next[axis]) * 0.5f;
    if (!(VectorNormalize(expected) > 0.5f)) return false;
    float motion = 0.f;
    for (int axis = 0; axis < 3; ++axis)
    {
        if (!(std::abs(expected[axis] - mid[axis]) <= 1.e-5f)) return false;
        motion += std::abs(prior[axis] - next[axis]);
    }
    return motion > 1.e-5f;
}

bool CheckFreeMeshLooseFlush()
{
    return CheckFreeMeshNoLeakedMoves() && CheckFreeMeshSphereCollision();
}
