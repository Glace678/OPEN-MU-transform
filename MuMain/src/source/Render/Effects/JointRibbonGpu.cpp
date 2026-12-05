// 职责：管理 GPU 刀光的程序、上下文和按绘制批次复用的几何。
// 入口：Ready、Maintain、Upload、Draw。
// 上游：ZzzEffectJoint 将符合叠加条件的连续刀光组织成批次。
// 下游：OpenGL 与原有透传着色器，失败则回到已有流式绘制。
// 不变量：上下文切换不会删除属于其他设备的 GL 名称。
#include "stdafx.h"
#include "JointRibbonGpu.h"

#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/BindState.h"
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
} // namespace

bool Device::Load()
{
#define LOAD(name) if (!(name = reinterpret_cast<decltype(name)>(MuGL::GetProcAddress("gl" #name)))) return false;
    LOAD(CreateShader) LOAD(ShaderSource) LOAD(CompileShader) LOAD(GetShaderiv) LOAD(DeleteShader)
    LOAD(CreateProgram) LOAD(AttachShader) LOAD(LinkProgram) LOAD(GetProgramiv) LOAD(DeleteProgram) LOAD(IsProgram)
    LOAD(GetUniformLocation) LOAD(Uniform1f) LOAD(Uniform1i) LOAD(Uniform4fv)
    LOAD(GetUniformBlockIndex) LOAD(UniformBlockBinding)
    LOAD(GenVertexArrays) LOAD(DeleteVertexArrays)
    LOAD(GenBuffers) LOAD(DeleteBuffers) LOAD(BindBuffer) LOAD(BufferData)
    LOAD(GetBufferParameteriv) LOAD(VertexAttribPointer) LOAD(EnableVertexAttribArray)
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

void Device::Trim(std::size_t pass, std::size_t retained)
{
    auto& list = batches[pass];
    if (list.size() <= retained) return;
    for (std::size_t i = retained; i < list.size(); ++i)
        Release(list[i]);
    list.resize(retained);
}

bool Device::Ready()
{
    // A/B option also gives older/mobile drivers a manual escape hatch.
    static const bool forceLegacy = std::getenv("MU_LEGACY_JOINT_STREAM") != nullptr;
    if (forceLegacy) return false;
    const auto current = SDL_GL_GetCurrentContext();
    if (!current) return false;
    const GLuint original = PassthroughShader::Instance().GetProgram();
    if (!original) return false;
    auto* const currentWindow = SDL_GL_GetCurrentWindow();
    if (current != context || currentWindow != window || original != standardProgram ||
        (program && !IsProgram(program)))
    {
        // Context-owned names are never deleted from a different context.
        // A broken/reset context cannot carry any old geometry keys forward.
        if (current == context && currentWindow == window && program && IsProgram(program))
        {
            BindVAO(0);
            BindProgram(0);
            for (auto& pass : batches)
                for (auto& batch : pass) Release(batch);
            DeleteProgram(program);
        }
        context = current; window = currentWindow; standardProgram = original;
        lastUse.fill(0.);
        program = 0;
        for (auto& pass : batches) pass.clear();
        return Load() && Initialize();
    }
    return program != 0;
}

void Device::Maintain(double now, std::uint64_t generation, int currentWorld, int currentScene)
{
    if (!program || SDL_GL_GetCurrentContext() != context ||
        SDL_GL_GetCurrentWindow() != window || !IsProgram(program)) return;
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

bool Device::Upload(Batch& batch, const Mesh& mesh, std::span<const Key> key)
{
    IR::Flush(IR::FlushCause::Draw);
    // An error on entry can indicate a lost context. Never cache that draw
    // as resident; let the established renderer handle this pass instead.
    if (glGetError() != GL_NO_ERROR) return false;
    if (!batch.vao)
    {
        GenVertexArrays(1, &batch.vao);
        GenBuffers(1, &batch.vbo); GenBuffers(1, &batch.ebo);
        if (!batch.vao || !batch.vbo || !batch.ebo) { Release(batch); return false; }
        BindVAO(batch.vao);
        BindBuffer(GL_ARRAY_BUFFER, batch.vbo);
        VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
        VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(Vertex),
                            reinterpret_cast<const void*>(offsetof(Vertex, info)));
        EnableVertexAttribArray(0); EnableVertexAttribArray(1);
        BindBuffer(GL_ELEMENT_ARRAY_BUFFER, batch.ebo);
        if (glGetError() != GL_NO_ERROR) { Release(batch); return false; }
    }
    else BindVAO(batch.vao);
    batch.ready = false;
    auto send = [&](GLenum target, GLuint buf, const void* ptr, std::size_t bytes) {
        if (bytes > static_cast<std::size_t>(std::numeric_limits<GLint>::max())) return false;
        BindBuffer(target, buf);
        BufferData(target, static_cast<GLsizeiptr>(bytes), ptr, GL_STREAM_DRAW);
        // Size alone is not an error test: failed reallocation may leave
        // an old buffer of exactly the requested size alive.
        if (glGetError() != GL_NO_ERROR) return false;
        GLint resident{-1};
        GetBufferParameteriv(target, GL_BUFFER_SIZE, &resident);
        return resident >= 0 && static_cast<std::size_t>(resident) == bytes && glGetError() == GL_NO_ERROR;
    };
    bool ok = send(GL_ARRAY_BUFFER, batch.vbo, mesh.vertices.data(), mesh.vertices.size() * sizeof(Vertex));
    if (ok && batch.indices != mesh.indices)
    {
        const std::size_t indexBytes = mesh.indices.size() * sizeof(std::uint16_t);
        ok = send(GL_ELEMENT_ARRAY_BUFFER, batch.ebo, mesh.indices.data(), indexBytes);
        if (ok) batch.indices = mesh.indices;
    }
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
