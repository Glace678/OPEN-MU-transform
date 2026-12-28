// 职责：管理 GPU 刀光的程序、上下文和按绘制批次复用的几何。
// 入口：Ready、Maintain、Upload、Draw、Reset。
// 上游：ZzzEffectJoint 将符合叠加条件的连续刀光组织成批次。
// 下游：OpenGL 与原有透传着色器，失败则回到已有流式绘制。
// 不变量：上下文切换不会删除属于其他设备的 GL 名称。
#pragma once

#include "JointRibbonMesh.h"
#include "JointRibbonState.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>
#include <array>
#include <span>

namespace Render::Effects::Ribbon
{
inline constexpr int MaxJointsPerDraw = 64;
struct Key
{
    int id;
    std::uint64_t generation, revision;
    int count, faces;
    bool fade;
    float fadeValue, velocity;
    bool operator==(const Key&) const = default;
};
struct Params
{
    float r, g, b, fraction;
    float count, denominator, reverse, flags;
};
static_assert(sizeof(Params) == 8*sizeof(float));

class Device
{
public:
    struct Batch
    {
        GLuint vao{}, vbo{}, ebo{};
        std::size_t vboCapacity{}, eboCapacity{};
        int count{};
        bool ready{};
        std::vector<Key> key;
        std::vector<std::uint16_t> indices;
    };
private:
    ContextStamp boundContext{};
    GLuint program{};
    GLint params{-1}, scroll{-1}, texture{-1}, combine{-1}, fog{-1};
    // Pools are reused by logical run index across frames, separately for water
    // under/over passes. Never allocate one GPU buffer per segment.
    std::array<std::vector<Batch>, 3> batches;
    std::array<double, 3> lastUse{};
    std::uint64_t mapGeneration{};
    int world{-1}, scene{-1};

#define RIBBON_GL(name, type) type name{};
    RIBBON_GL(CreateShader, PFNGLCREATESHADERPROC)
    RIBBON_GL(ShaderSource, PFNGLSHADERSOURCEPROC)
    RIBBON_GL(CompileShader, PFNGLCOMPILESHADERPROC)
    RIBBON_GL(GetShaderiv, PFNGLGETSHADERIVPROC)
    RIBBON_GL(DeleteShader, PFNGLDELETESHADERPROC)
    RIBBON_GL(CreateProgram, PFNGLCREATEPROGRAMPROC)
    RIBBON_GL(AttachShader, PFNGLATTACHSHADERPROC)
    RIBBON_GL(LinkProgram, PFNGLLINKPROGRAMPROC)
    RIBBON_GL(GetProgramiv, PFNGLGETPROGRAMIVPROC)
    RIBBON_GL(DeleteProgram, PFNGLDELETEPROGRAMPROC)
    RIBBON_GL(GetUniformLocation, PFNGLGETUNIFORMLOCATIONPROC)
    RIBBON_GL(Uniform1f, PFNGLUNIFORM1FPROC)
    RIBBON_GL(Uniform1i, PFNGLUNIFORM1IPROC)
    RIBBON_GL(Uniform4fv, PFNGLUNIFORM4FVPROC)
    RIBBON_GL(GetUniformBlockIndex, PFNGLGETUNIFORMBLOCKINDEXPROC)
    RIBBON_GL(UniformBlockBinding, PFNGLUNIFORMBLOCKBINDINGPROC)
    RIBBON_GL(GenVertexArrays, PFNGLGENVERTEXARRAYSPROC)
    RIBBON_GL(DeleteVertexArrays, PFNGLDELETEVERTEXARRAYSPROC)
    RIBBON_GL(GenBuffers, PFNGLGENBUFFERSPROC)
    RIBBON_GL(DeleteBuffers, PFNGLDELETEBUFFERSPROC)
    RIBBON_GL(BindBuffer, PFNGLBINDBUFFERPROC)
    RIBBON_GL(BufferData, PFNGLBUFFERDATAPROC)
    RIBBON_GL(BufferSubData, PFNGLBUFFERSUBDATAPROC)
    RIBBON_GL(VertexAttribPointer, PFNGLVERTEXATTRIBPOINTERPROC)
    RIBBON_GL(EnableVertexAttribArray, PFNGLENABLEVERTEXATTRIBARRAYPROC)
#undef RIBBON_GL

    bool Load();

    GLuint Compile(GLenum type, const char* source);

    bool Initialize();

    void Release(Batch& batch);

    void ReleaseAll();

    void Trim(std::size_t pass, std::size_t retained);

    bool CreateBatch(Batch& batch);

    bool UploadBuffer(GLenum target, GLuint buffer, std::size_t& capacity, const void* data, std::size_t bytes);

public:
    void Reset();

    bool Ready();

    void Maintain(double now, std::uint64_t generation, int currentWorld, int currentScene);

    void Finish(unsigned pass, unsigned used, double now);

    Batch& Get(unsigned pass, unsigned run);

    bool Upload(Batch& batch, const Mesh& mesh, std::span<const Key> key);

    void Draw(const Batch& batch, int material, float phase, std::span<const Params> settings);
};

void ResetDefaultDevice();
}
