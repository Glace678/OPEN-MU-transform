// 职责：在 BMD 公共写回路径检查同一网格的位姿与法线插值。
// 不变量：不需要 OpenGL 上下文，不替换网格拓扑、求解或法线阶段。
#include "stdafx.h"
#include "Engine/Physics/PhysicsManager.h"
#include "ClothFixture.h"

#include <array>
#include <cmath>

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
    SampleMesh()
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
        Vector(10.f, 0.f, -4.f, VertexTransform[0][1]);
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
