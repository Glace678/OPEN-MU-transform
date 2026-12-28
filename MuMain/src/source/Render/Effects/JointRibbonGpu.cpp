// 职责：管理 GPU 刀光的程序、上下文和按绘制批次复用的几何。
// 入口：Ready、Maintain、Upload、Draw、Reset。
// 上游：ZzzEffectJoint 将符合叠加条件的连续刀光组织成批次。
// 下游：OpenGL 与原有透传着色器，失败则回到已有流式绘制。
// 不变量：上下文切换不会删除属于其他设备的 GL 名称。
#include "stdafx.h"
#include "JointRibbonGpu.h"

#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GLContextEpoch.h"
#include "Render/Core/GLProcAddress.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Shaders/ShaderLanguage.h"
#include "Render/Textures/ZzzOpenglUtil.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl_glext.h>
#include <algorithm>
#include <span>
#include <cstddef>
#include <cstdlib>
#include <limits>

namespace Render::Effects::Ribbon
{
namespace
{
    // A dedicated shader retains the original passthrough transform,
    // texture combine and fog. Additive is the only eligible render state.
constexpr const char* vertex = MU_GLSL_SOURCE_PREFIX R"(
layout(std140) uniform GlobalMatrices { mat4 u_View; mat4 u_Proj; mat4 u_Model; mat4 u_MVP; vec4 u_Time; };
layout(location=0) in vec3 a_Pos;
layout(location=1) in vec4 a_Info;
uniform vec4 joints[128];
uniform float phase;
out vec2 v_UV;
out vec3 v_Color;
void main() {
    int i = int(a_Info.y) * 2;
    vec4 color = joints[i], p = joints[i+1];
    int flags = int(p.w), side = int(a_Info.z);
    bool tiled = (flags & 1) != 0, thunder = (flags & 2) != 0;
    bool back = side >= 2;
    float a = a_Info.x, scroll = phase;
    int reverse = int(p.z);
    float u;
    if (tiled) {
        u = (p.x-a)/16.0;
    } else if (reverse == 3) {
        u = 1.0-a/p.y;
    } else {
        u = (p.x-a)/p.y;
    }
    if (thunder) u = u * 2.0 - scroll;
    if (tiled) { scroll *= 2.0; u = u * 2.0 - scroll; }
    if (reverse == 2) u = 1.0 - u;
    if (thunder && back) u += scroll * 2.0;
    bool v = (((side & 1) == 0) != back) != (reverse == 1);
    v_UV = vec2(u, v ? 1.0 : 0.0);
    int shade = int(a_Info.w);
    if (shade == 0) {
        v_Color = color.rgb;
    } else if (shade == 1) {
        v_Color = vec3(0.0);
    } else if (shade == 2) {
        v_Color = vec3(color.w);
    } else {
        v_Color = vec3(0.7);
    }
    gl_Position = u_MVP * vec4(a_Pos, 1.0);
}
)";
constexpr const char* fragment = MU_GLSL_SOURCE_PREFIX R"(
uniform sampler2D ribbonTex;
uniform int combineAdd;
uniform int useFog;
in vec2 v_UV;
in vec3 v_Color;
layout(std140) uniform SceneData {
    vec4 u_FogColor;
    float u_FogStart;
    float u_FogEnd;
    float u_FogEnabled;
    float u_ScenePadding;
};
out vec4 fragColor;
void main() {
    vec3 c = clamp(v_Color, 0.0, 1.0);
    vec4 texel = texture(ribbonTex, v_UV);
    fragColor = vec4(combineAdd != 0 ? texel.rgb + c : texel.rgb * c, texel.a);
    if (useFog != 0 && u_FogEnabled > 0.5) {
        float depth = gl_FragCoord.z / gl_FragCoord.w;
        float factor = clamp((u_FogEnd-depth)/(u_FogEnd-u_FogStart), 0.0, 1.0);
        fragColor.rgb = mix(u_FogColor.rgb, fragColor.rgb, factor);
    }
}
)";

void DrainRibbonGlErrors()
{
#if defined(MU_RIBBON_GL_CHECK)
    while (glGetError() != GL_NO_ERROR) {}
#endif
}

bool CheckRibbonGlError()
{
#if defined(MU_RIBBON_GL_CHECK)
    return glGetError() == GL_NO_ERROR;
#else
    return true;
#endif
}

ContextStamp CurrentStamp(GLuint standardProgram)
{
    return ContextStamp{
        SDL_GL_GetCurrentContext(),
        SDL_GL_GetCurrentWindow(),
        MuGL::ContextEpoch::Current(),
        standardProgram,
    };
}
} // namespace

bool Device::Load()
{
#define LOAD(name) if (!(name = reinterpret_cast<decltype(name)>(MuGL::GetProcAddress("gl" #name)))) return false;
    LOAD(CreateShader) LOAD(ShaderSource) LOAD(CompileShader) LOAD(GetShaderiv) LOAD(DeleteShader)
    LOAD(CreateProgram) LOAD(AttachShader) LOAD(LinkProgram) LOAD(GetProgramiv) LOAD(DeleteProgram)
    LOAD(GetUniformLocation) LOAD(Uniform1f) LOAD(Uniform1i) LOAD(Uniform4fv)
    LOAD(GetUniformBlockIndex) LOAD(UniformBlockBinding)
    LOAD(GenVertexArrays) LOAD(DeleteVertexArrays)
    LOAD(GenBuffers) LOAD(DeleteBuffers) LOAD(BindBuffer) LOAD(BufferData) LOAD(BufferSubData)
    LOAD(VertexAttribPointer) LOAD(EnableVertexAttribArray)
#undef LOAD
    return true;
}

GLuint Device::Compile(GLenum type, const char* source)
{
    GLuint id = CreateShader(type);
    if (!id) return 0;
    ShaderSource(id, 1, &source, nullptr);
    CompileShader(id);
    GLint ok = GL_FALSE;
    GetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) { DeleteShader(id); return 0; }
    return id;
}

bool Device::Initialize()
{
    const GLuint vertexShader = Compile(GL_VERTEX_SHADER, vertex);
    const GLuint fragmentShader = Compile(GL_FRAGMENT_SHADER, fragment);
    if (!vertexShader || !fragmentShader)
    {
        if (vertexShader) DeleteShader(vertexShader);
        if (fragmentShader) DeleteShader(fragmentShader);
        return false;
    }
    program = CreateProgram();
    if (program)
    {
        AttachShader(program, vertexShader);
        AttachShader(program, fragmentShader);
        LinkProgram(program);
    }
    DeleteShader(vertexShader); DeleteShader(fragmentShader);
    GLint ok = GL_FALSE;
    if (program) GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok)
    {
        params = GetUniformLocation(program, "joints[0]");
        scroll = GetUniformLocation(program, "phase");
        texture = GetUniformLocation(program, "ribbonTex");
        combine = GetUniformLocation(program, "combineAdd");
        fog = GetUniformLocation(program, "useFog");
        const GLuint matrices = GetUniformBlockIndex(program, "GlobalMatrices");
        const GLuint scene = GetUniformBlockIndex(program, "SceneData");
        if (params >= 0 && scroll >= 0 && texture >= 0 && combine >= 0 && fog >= 0 &&
            matrices != GL_INVALID_INDEX && scene != GL_INVALID_INDEX)
        {
            UniformBlockBinding(program, matrices, 0);
            UniformBlockBinding(program, scene, 1);
            return true;
        }
    }
    if (program) DeleteProgram(program);
    program = 0;
    return false;
}

void Device::Release(Batch& batch)
{
    if (!batch.vao && !batch.vbo && !batch.ebo) return;
    if (batch.vao) DeleteVertexArrays(1, &batch.vao);
    if (batch.vbo) DeleteBuffers(1, &batch.vbo);
    if (batch.ebo) DeleteBuffers(1, &batch.ebo);
    batch = {};
    InvalidateVAOCache();
}

void Device::ReleaseAll()
{
    if (!program) return;
    BindVAO(0);
    BindProgram(0);
    for (auto& pass : batches)
        for (auto& batch : pass) Release(batch);
    DeleteProgram(program);
    InvalidateProgramCache();
}

void Device::Trim(std::size_t pass, std::size_t retained)
{
    auto& list = batches[pass];
    if (list.size() <= retained) return;
    for (std::size_t i = retained; i < list.size(); ++i)
        Release(list[i]);
    list.resize(retained);
}

void Device::Reset()
{
    const auto current = CurrentStamp(boundContext.standardProgram);
    if (current.SameContext(boundContext))
        ReleaseAll();
    boundContext = {};
    lastUse.fill(0.);
    program = 0;
    for (auto& pass : batches) pass.clear();
}

bool Device::Ready()
{
    // A/B option also gives older/mobile drivers a manual escape hatch.
    static const bool forceLegacy = std::getenv("MU_LEGACY_JOINT_STREAM") != nullptr;
    if (forceLegacy) return false;
    const auto currentContext = SDL_GL_GetCurrentContext();
    if (!currentContext) return false;
    const GLuint original = PassthroughShader::Instance().GetProgram();
    if (!original) return false;
    const ContextStamp current{
        currentContext,
        SDL_GL_GetCurrentWindow(),
        MuGL::ContextEpoch::Current(),
        original,
    };
    const auto action = EvaluateContext(boundContext, current);
    if (action == ContextAction::Keep)
        return program != 0;
    // Context-owned names are never deleted from a different context or epoch.
    if (action == ContextAction::RebuildSameContext)
        ReleaseAll();
    boundContext = current;
    lastUse.fill(0.);
    program = 0;
    for (auto& pass : batches) pass.clear();
    return Load() && Initialize();
}

void Device::Maintain(double now, std::uint64_t generation, int currentWorld, int currentScene)
{
    if (!program || !CurrentStamp(boundContext.standardProgram).SameContext(boundContext))
        return;
    const bool sceneChanged = generation != mapGeneration || currentWorld != world || currentScene != scene;
    mapGeneration = generation;
    world = currentWorld;
    scene = currentScene;
    for (std::size_t p = 0; p < batches.size(); ++p)
        if (sceneChanged || now < lastUse[p] || now - lastUse[p] > 1000.)
            Trim(p, 0);
}

void Device::Finish(unsigned pass, unsigned used, double now)
{
    const auto p = std::min(pass, 2u);
    lastUse[p] = now;
    Trim(p, used);
}

Device::Batch& Device::Get(unsigned pass, unsigned run)
{
    auto& list = batches[std::min(pass, 2u)];
    if (list.size() <= run) list.resize(run + 1);
    return list[run];
}

bool Device::CreateBatch(Batch& batch)
{
    GenVertexArrays(1, &batch.vao);
    GenBuffers(1, &batch.vbo);
    GenBuffers(1, &batch.ebo);
    if (!batch.vao || !batch.vbo || !batch.ebo)
    {
        Release(batch);
        return false;
    }
    BindVAO(batch.vao);
    BindBuffer(GL_ARRAY_BUFFER, batch.vbo);
    VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(Vertex),
                        reinterpret_cast<const void*>(offsetof(Vertex, info)));
    EnableVertexAttribArray(0);
    EnableVertexAttribArray(1);
    BindBuffer(GL_ELEMENT_ARRAY_BUFFER, batch.ebo);
    if (!CheckRibbonGlError())
    {
        Release(batch);
        return false;
    }
    return true;
}

bool Device::UploadBuffer(GLenum target, GLuint buffer, std::size_t& capacity, const void* data, std::size_t bytes)
{
    constexpr auto maxBytes = static_cast<std::size_t>(std::numeric_limits<GLint>::max());
    return StreamOrphanUpload(
        capacity, bytes, maxBytes,
        [&](std::size_t orphanCapacity) {
            BindBuffer(target, buffer);
            BufferData(target, static_cast<GLsizeiptr>(orphanCapacity), nullptr, GL_STREAM_DRAW);
            FrameProfiler::CountGLCall(FrameProfiler::Counter::BufferUpdates);
            FrameProfiler::TagBufferOrphan();
            return CheckRibbonGlError();
        },
        [&](std::size_t writeBytes) {
            BufferSubData(target, 0, static_cast<GLsizeiptr>(writeBytes), data);
            FrameProfiler::CountGLCall(FrameProfiler::Counter::BufferUpdates);
            return CheckRibbonGlError();
        });
}

bool Device::Upload(Batch& batch, const Mesh& mesh, std::span<const Key> key)
{
    IR::Flush(IR::FlushCause::Draw);
    DrainRibbonGlErrors();
    if (!batch.vao)
    {
        if (!CreateBatch(batch)) return false;
    }
    else
    {
        BindVAO(batch.vao);
    }
    batch.ready = false;
    const std::size_t vertexBytes = mesh.vertices.size() * sizeof(Vertex);
    const std::size_t indexBytes = mesh.indices.size() * sizeof(std::uint16_t);
    auto uploadVbo = [&]() {
        return UploadBuffer(GL_ARRAY_BUFFER, batch.vbo, batch.vboCapacity, mesh.vertices.data(), vertexBytes);
    };
    auto uploadEbo = [&]() {
        return UploadBuffer(GL_ELEMENT_ARRAY_BUFFER, batch.ebo, batch.eboCapacity, mesh.indices.data(), indexBytes);
    };
    const bool ok = UploadGeometry(batch.indices, mesh.indices, uploadVbo, uploadEbo);
    BindBuffer(GL_ARRAY_BUFFER, 0);
    if (!ok) return false;
    batch.key.assign(key.begin(), key.end());
    batch.count = static_cast<int>(mesh.indices.size());
    return batch.ready = true;
}

void Device::Draw(const Batch& batch, int material, float phase, std::span<const Params> settings)
{
    // Flush legacy geometry before switching shader/VAO, even when the
    // material matches. Restore its shader/sampler protocol for callers.
    IR::Flush(IR::FlushCause::Draw);
    EnableAlphaBlend();
    BindTexture(material);
    auto& standard = PassthroughShader::Instance();
    const auto state = standard.GetStateSnapshot();
    if (batch.count)
    {
        BindVAO(batch.vao);
        BindProgram(program);
        Uniform1f(scroll, phase);
        Uniform1i(texture, 0);
        Uniform1i(combine, state.texCombineAdd == 1);
        Uniform1i(fog, state.useFog == 1);
        Uniform4fv(params, static_cast<GLsizei>(settings.size()*2), &settings.front().r);
        glDrawElements(GL_TRIANGLES, batch.count, GL_UNSIGNED_SHORT, nullptr);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::DrawCalls);
    }
    standard.Bind();
    standard.SetUseTexture(true);
}
} // namespace Render::Effects::Ribbon
