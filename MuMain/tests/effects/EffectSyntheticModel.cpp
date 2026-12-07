// 职责：构造三角网格与十六骨骼的合成 BMD。
// 入口：MakeModel。
// 上游：原生无资产测试。
// 下游：真实客户端绘制与固定步入口。
// 不变量：业务状态与渲染缓存分开检查。
#include "EffectTestScene.h"
#include "Render/Models/ZzzBMD.h"
#include <algorithm>
namespace FXFixture
{
namespace
{
void Triangle(Mesh_t& m)
{
    m.NumVertices = m.NumNormals = m.NumTexCoords = 3;
    m.NumTriangles                                = 1;
    m.Texture                                     = 0;
    m.Vertices                                    = new Vertex_t[3]{};
    m.Normals                                     = new Normal_t[3]{};
    m.TexCoords                                   = new TexCoord_t[3]{};
    m.Triangles                                   = new Triangle_t[1]{};
    constexpr float positions[][3]                = {{-0.7f, -0.6f, 0.f}, {0.7f, -0.6f, 0.f}, {0.f, 0.7f, 0.f}};
    auto&           tri                           = m.Triangles[0];
    tri.Polygon                                   = 3;
    for (int i = 0; i < 3; ++i)
    {
        std::copy_n(positions[i], 3, m.Vertices[i].Position);
        m.Normals[i].Normal[2]  = 1.f;
        m.Normals[i].BindVertex = i;
        tri.VertexIndex[i] = tri.NormalIndex[i] = tri.TexCoordIndex[i] = i;
    }
}

void Skeleton(BMD& m)
{
    m.NumActions                  = 1;
    m.Actions                     = new Action_t[1]{};
    m.Actions[0].NumAnimationKeys = 2;
    m.NumBones                    = 16;
    m.Bones                       = new Bone_t[m.NumBones]{};
    for (int i = 0; i < m.NumBones; ++i)
    {
        auto& bone             = m.Bones[i];
        bone.Parent            = i ? 0 : -1;
        bone.BoneMatrixes      = new BoneMatrix_t[1]{};
        auto& frame            = bone.BoneMatrixes[0];
        frame.Position         = new vec3_t[2]{};
        frame.Rotation         = new vec3_t[2]{};
        frame.Quaternion       = new vec4_t[2]{};
        frame.Quaternion[0][3] = frame.Quaternion[1][3] = 1.f;
    }
}
}
void MakeModel(BMD& m)
{
    Skeleton(m);
    m.NumMeshs     = 1;
    m.Meshs        = new Mesh_t[1]{};
    m.IndexTexture = new GLuint[1]{4};
    Triangle(m.Meshs[0]);
    m.BodyScale  = 1.f;
    m.BoneHead   = -1;
    m.StreamMesh = -1;
    m.PrepareSkinStorage();
    m.UploadStaticVBOs();
}
}
