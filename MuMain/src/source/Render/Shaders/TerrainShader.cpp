// 职责：创建地形程序并更新纹理合成、水面与 UV 规则。
// 入口：CreateGL、BindGL、SetUVScale 与 SetWaterFlags。
// 上游：ZzzLodTerrain 在材质桶或逐瓦片路径提交状态。
// 下游：OpenGL uniform 与 GlobalMatrices。
// 不变量：初始哨兵值必须允许首次绘制覆盖启动默认值。
#include "stdafx.h"
#include "TerrainShader.h"
#include "ShaderLanguage.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GLProcAddress.h"
#include "Render/Terrain/TerrainConstants.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Core/Utilities/Log/ErrorReport.h"
#include <SDL3/SDL.h>
#include <cstdint>
#include <cstring>

#ifndef APIENTRY
#define APIENTRY
#endif

typedef GLuint(APIENTRY* PFNGLCREATESHADERPROC)(GLenum);
typedef void(APIENTRY* PFNGLSHADERSOURCEPROC)(GLuint, GLsizei, const GLchar* const*, const GLint*);
typedef void(APIENTRY* PFNGLCOMPILESHADERPROC)(GLuint);
typedef void(APIENTRY* PFNGLGETSHADERIVPROC)(GLuint, GLenum, GLint*);
typedef void(APIENTRY* PFNGLGETSHADERINFOLOGPROC)(GLuint, GLsizei, GLsizei*, GLchar*);
typedef GLuint(APIENTRY* PFNGLCREATEPROGRAMPROC)(void);
typedef void(APIENTRY* PFNGLATTACHSHADERPROC)(GLuint, GLuint);
typedef void(APIENTRY* PFNGLLINKPROGRAMPROC)(GLuint);
typedef void(APIENTRY* PFNGLGETPROGRAMIVPROC)(GLuint, GLenum, GLint*);
typedef void(APIENTRY* PFNGLGETPROGRAMINFOLOGPROC)(GLuint, GLsizei, GLsizei*, GLchar*);
typedef void(APIENTRY* PFNGLDELETESHADERPROC)(GLuint);
typedef void(APIENTRY* PFNGLDELETEPROGRAMPROC)(GLuint);
typedef GLint(APIENTRY* PFNGLGETUNIFORMLOCATIONPROC)(GLuint, const GLchar*);
typedef GLuint(APIENTRY* PFNGLGETUNIFORMBLOCKINDEXPROC)(GLuint, const GLchar*);
typedef void(APIENTRY* PFNGLUNIFORMBLOCKBINDINGPROC)(GLuint, GLuint, GLuint);
typedef void(APIENTRY* PFNGLUNIFORM1IPROC)(GLint, GLint);
typedef void(APIENTRY* PFNGLUNIFORM1FPROC)(GLint, GLfloat);
typedef void(APIENTRY* PFNGLUNIFORM2FPROC)(GLint, GLfloat, GLfloat);
typedef void(APIENTRY* PFNGLUNIFORM3FPROC)(GLint, GLfloat, GLfloat, GLfloat);
typedef void(APIENTRY* PFNGLACTIVETEXTUREPROC)(GLenum);

static PFNGLCREATESHADERPROC         fn_glCreateShader         = nullptr;
static PFNGLSHADERSOURCEPROC         fn_glShaderSource         = nullptr;
static PFNGLCOMPILESHADERPROC        fn_glCompileShader        = nullptr;
static PFNGLGETSHADERIVPROC          fn_glGetShaderiv          = nullptr;
static PFNGLGETSHADERINFOLOGPROC     fn_glGetShaderInfoLog     = nullptr;
static PFNGLCREATEPROGRAMPROC        fn_glCreateProgram        = nullptr;
static PFNGLATTACHSHADERPROC         fn_glAttachShader         = nullptr;
static PFNGLLINKPROGRAMPROC          fn_glLinkProgram          = nullptr;
static PFNGLGETPROGRAMIVPROC         fn_glGetProgramiv         = nullptr;
static PFNGLGETPROGRAMINFOLOGPROC    fn_glGetProgramInfoLog    = nullptr;
static PFNGLDELETESHADERPROC         fn_glDeleteShader         = nullptr;
static PFNGLDELETEPROGRAMPROC        fn_glDeleteProgram        = nullptr;
static PFNGLGETUNIFORMLOCATIONPROC   fn_glGetUniformLocation   = nullptr;
static PFNGLGETUNIFORMBLOCKINDEXPROC fn_glGetUniformBlockIndex = nullptr;
static PFNGLUNIFORMBLOCKBINDINGPROC  fn_glUniformBlockBinding  = nullptr;
static PFNGLUNIFORM1IPROC            fn_glUniform1i            = nullptr;
static PFNGLUNIFORM1FPROC            fn_glUniform1f            = nullptr;
static PFNGLUNIFORM2FPROC            fn_glUniform2f            = nullptr;
static PFNGLUNIFORM3FPROC            fn_glUniform3f            = nullptr;
static PFNGLACTIVETEXTUREPROC        fn_glActiveTexture        = nullptr;

static bool LoadGLShaderFunctions()
{
    static bool loaded = false;
    if (loaded)
        return true;

    fn_glCreateShader         = (PFNGLCREATESHADERPROC)MuGL::GetProcAddress("glCreateShader");
    fn_glShaderSource         = (PFNGLSHADERSOURCEPROC)MuGL::GetProcAddress("glShaderSource");
    fn_glCompileShader        = (PFNGLCOMPILESHADERPROC)MuGL::GetProcAddress("glCompileShader");
    fn_glGetShaderiv          = (PFNGLGETSHADERIVPROC)MuGL::GetProcAddress("glGetShaderiv");
    fn_glGetShaderInfoLog     = (PFNGLGETSHADERINFOLOGPROC)MuGL::GetProcAddress("glGetShaderInfoLog");
    fn_glCreateProgram        = (PFNGLCREATEPROGRAMPROC)MuGL::GetProcAddress("glCreateProgram");
    fn_glAttachShader         = (PFNGLATTACHSHADERPROC)MuGL::GetProcAddress("glAttachShader");
    fn_glLinkProgram          = (PFNGLLINKPROGRAMPROC)MuGL::GetProcAddress("glLinkProgram");
    fn_glGetProgramiv         = (PFNGLGETPROGRAMIVPROC)MuGL::GetProcAddress("glGetProgramiv");
    fn_glGetProgramInfoLog    = (PFNGLGETPROGRAMINFOLOGPROC)MuGL::GetProcAddress("glGetProgramInfoLog");
    fn_glDeleteShader         = (PFNGLDELETESHADERPROC)MuGL::GetProcAddress("glDeleteShader");
    fn_glDeleteProgram        = (PFNGLDELETEPROGRAMPROC)MuGL::GetProcAddress("glDeleteProgram");
    fn_glGetUniformLocation   = (PFNGLGETUNIFORMLOCATIONPROC)MuGL::GetProcAddress("glGetUniformLocation");
    fn_glGetUniformBlockIndex = (PFNGLGETUNIFORMBLOCKINDEXPROC)MuGL::GetNativeProcAddress("glGetUniformBlockIndex");
    fn_glUniformBlockBinding  = (PFNGLUNIFORMBLOCKBINDINGPROC)MuGL::GetNativeProcAddress("glUniformBlockBinding");
    fn_glUniform1i            = (PFNGLUNIFORM1IPROC)MuGL::GetProcAddress("glUniform1i");
    fn_glUniform1f            = (PFNGLUNIFORM1FPROC)MuGL::GetProcAddress("glUniform1f");
    fn_glUniform2f            = (PFNGLUNIFORM2FPROC)MuGL::GetProcAddress("glUniform2f");
    fn_glUniform3f            = (PFNGLUNIFORM3FPROC)MuGL::GetProcAddress("glUniform3f");
    fn_glActiveTexture        = (PFNGLACTIVETEXTUREPROC)MuGL::GetProcAddress("glActiveTexture");

    loaded = (fn_glCreateShader != nullptr && fn_glShaderSource != nullptr && fn_glCompileShader != nullptr &&
              fn_glGetShaderiv != nullptr && fn_glCreateProgram != nullptr && fn_glAttachShader != nullptr &&
              fn_glLinkProgram != nullptr && fn_glGetProgramiv != nullptr && fn_glDeleteShader != nullptr &&
              fn_glDeleteProgram != nullptr && fn_glGetUniformLocation != nullptr && fn_glUniform1i != nullptr &&
              fn_glUniform1f != nullptr && fn_glUniform2f != nullptr && fn_glUniform3f != nullptr &&
              fn_glActiveTexture != nullptr);
    return loaded;
}

static_assert(TERRAIN_SCALE == 100.f, "Keep kInvTerrainScale in g_szTerrainVert in sync with TERRAIN_SCALE");

static const char* g_szTerrainVert = MU_GLSL_SOURCE_PREFIX R"(

layout(std140) uniform GlobalMatrices {
    mat4 u_View;
    mat4 u_Proj;
    mat4 u_Model;
    mat4 u_MVP;
    vec4 u_Time;
};

layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Light;
layout(location = 2) in float a_Alpha;

// TASK-30 phase 2 + OMU-14: water UV scroll (signed per map on CPU) and per-column sinusoidal
// V-axis wind ripple, matching FaceTexture()'s TerrainWindAtColumn(col, true) * windScale.
// u_WaterMove and u_WaterWind (phase, radiansPerTile, scaledAmplitude) are set once per frame;
// u_BaseIsWater/u_OverlayIsWater once per tile bucket draw.
uniform float u_WaterMove;
uniform vec3  u_WaterWind;
uniform int   u_BaseIsWater;
uniform int   u_OverlayIsWater;

// Per-tile UV scale mirroring legacy FaceTexture()'s `Width = 64.f/b->Width` (pre-divided by
// TERRAIN_SCALE on the CPU side, see TerrainShader::SetUVScale / RenderTerrainFace's caller) --
// different terrain tile bitmaps are packed at different pixel resolutions (64/128/256px seen in
// this tree's assets), so a single fixed constant here can only ever match one of them. Base and
// overlay are independent because tex1/tex2 can be differently-sized bitmaps on the same tile.
uniform vec2 u_BaseUVScale;
uniform vec2 u_OverlayUVScale;

out vec2 v_UVBase;
out vec2 v_UVOverlay;
out vec3 v_Light;
out float v_Alpha;

void main() {
    vec2 uvBase    = a_Pos.xy * u_BaseUVScale;
    vec2 uvOverlay = a_Pos.xy * u_OverlayUVScale;
    float waterRippleV = 0.0;
    if (u_BaseIsWater == 1 || u_OverlayIsWater == 1) {
        const float kInvTerrainScale = 0.01;
        float col = floor(a_Pos.x * kInvTerrainScale + 0.5);
        waterRippleV = sin(u_WaterWind.x + col * u_WaterWind.y) * u_WaterWind.z;
    }
    vec2 waterOffset = vec2(u_WaterMove, waterRippleV);
    v_UVBase    = (u_BaseIsWater    == 1) ? uvBase    + waterOffset : uvBase;
    v_UVOverlay = (u_OverlayIsWater == 1) ? uvOverlay + waterOffset : uvOverlay;
    v_Light = a_Light;
    v_Alpha = a_Alpha;
    gl_Position = u_MVP * vec4(a_Pos, 1.0);
}
)";

static const char* g_szTerrainFrag = MU_GLSL_SOURCE_PREFIX R"(

in vec2 v_UVBase;
in vec2 v_UVOverlay;
in vec3 v_Light;
in float v_Alpha;

uniform sampler2D u_BaseTex;
uniform sampler2D u_OverlayTex;
// Fixed-function alpha test threshold (DXP-01), mirrored from glAlphaFunc/GL_ALPHA_TEST state.
// -1.0 means alpha test is disabled (no discard); otherwise the GL_GREATER reference value.
uniform float u_AlphaRef;

out vec4 FragColor;

void main() {
    vec4 texBase = texture(u_BaseTex, v_UVBase);
    vec4 texOverlay = texture(u_OverlayTex, v_UVOverlay);
    vec4 blendedTex = mix(texBase, texOverlay, clamp(v_Alpha, 0.0, 1.0));

    // <= matches GL_GREATER exactly (fixed-function alpha test passes when a > ref).
    if (u_AlphaRef >= 0.0 && blendedTex.a <= u_AlphaRef) discard;

    FragColor = vec4(blendedTex.rgb * v_Light, blendedTex.a);
}
)";

TerrainShader& TerrainShader::Instance()
{
    static TerrainShader instance;
    return instance;
}

TerrainShader::~TerrainShader()
{
    Destroy();
}

void TerrainShader::Create()
{
    CreateGL();
}

void TerrainShader::Destroy()
{
    DestroyGL();
}

void TerrainShader::Bind()
{
    BindGL();
}

void TerrainShader::Unbind()
{
    BindProgram(0);
}

void TerrainShader::CreateGL()
{
    if (m_Program != 0)
        return;
    if (!LoadGLShaderFunctions())
        return;

    if (!CompileAndLinkProgram())
        return;
    BindUniformBlocks();
    InitializeUniforms();
}

bool TerrainShader::CompileAndLinkProgram()
{
    GLint success = 0;
    char  infoLog[512];

    m_VertShader = fn_glCreateShader(GL_VERTEX_SHADER);
    fn_glShaderSource(m_VertShader, 1, &g_szTerrainVert, nullptr);
    fn_glCompileShader(m_VertShader);
    fn_glGetShaderiv(m_VertShader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        if (fn_glGetShaderInfoLog)
            fn_glGetShaderInfoLog(m_VertShader, 512, nullptr, infoLog);
        SDL_Log("[TerrainShader] Vert compile error: %s", infoLog);
        fn_glDeleteShader(m_VertShader);
        m_VertShader = 0;
        return false;
    }

    m_FragShader = fn_glCreateShader(GL_FRAGMENT_SHADER);
    fn_glShaderSource(m_FragShader, 1, &g_szTerrainFrag, nullptr);
    fn_glCompileShader(m_FragShader);
    fn_glGetShaderiv(m_FragShader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        if (fn_glGetShaderInfoLog)
            fn_glGetShaderInfoLog(m_FragShader, 512, nullptr, infoLog);
        SDL_Log("[TerrainShader] Frag compile error: %s", infoLog);
        fn_glDeleteShader(m_VertShader);
        fn_glDeleteShader(m_FragShader);
        m_VertShader = m_FragShader = 0;
        return false;
    }

    m_Program = fn_glCreateProgram();
    fn_glAttachShader(m_Program, m_VertShader);
    fn_glAttachShader(m_Program, m_FragShader);
    fn_glLinkProgram(m_Program);
    fn_glGetProgramiv(m_Program, GL_LINK_STATUS, &success);
    if (!success)
    {
        if (fn_glGetProgramInfoLog)
            fn_glGetProgramInfoLog(m_Program, 512, nullptr, infoLog);
        SDL_Log("[TerrainShader] Program link error: %s", infoLog);
        fn_glDeleteProgram(m_Program);
        InvalidateProgramCache();
        fn_glDeleteShader(m_VertShader);
        fn_glDeleteShader(m_FragShader);
        m_Program = m_VertShader = m_FragShader = 0;
        return false;
    }
    return true;
}

void TerrainShader::BindUniformBlocks()
{
    // Bind GlobalMatrices uniform block to binding point 0
    if (fn_glGetUniformBlockIndex != nullptr && fn_glUniformBlockBinding != nullptr)
    {
        GLuint blockIdx = fn_glGetUniformBlockIndex(m_Program, "GlobalMatrices");
        if (blockIdx != GL_INVALID_INDEX)
        {
            fn_glUniformBlockBinding(m_Program, blockIdx, 0);
        }
    }
}

void TerrainShader::InitializeUniforms()
{
    // Resolve uniform locations
    m_LocBaseTex        = fn_glGetUniformLocation(m_Program, "u_BaseTex");
    m_LocOverlayTex     = fn_glGetUniformLocation(m_Program, "u_OverlayTex");
    m_LocWaterMove      = fn_glGetUniformLocation(m_Program, "u_WaterMove");
    m_LocWaterWind      = fn_glGetUniformLocation(m_Program, "u_WaterWind");
    m_LocBaseIsWater    = fn_glGetUniformLocation(m_Program, "u_BaseIsWater");
    m_LocOverlayIsWater = fn_glGetUniformLocation(m_Program, "u_OverlayIsWater");
    m_LocAlphaRef       = fn_glGetUniformLocation(m_Program, "u_AlphaRef");
    m_LocBaseUVScale    = fn_glGetUniformLocation(m_Program, "u_BaseUVScale");
    m_LocOverlayUVScale = fn_glGetUniformLocation(m_Program, "u_OverlayUVScale");

    // Assign default texture unit slots (u_BaseTex = 0, u_OverlayTex = 1)
    BindProgram(m_Program);
    if (m_LocBaseTex != -1)
    {
        fn_glUniform1i(m_LocBaseTex, 0);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
    }
    if (m_LocOverlayTex != -1)
    {
        fn_glUniform1i(m_LocOverlayTex, 1);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
    }
    if (m_LocWaterMove != -1)
    {
        fn_glUniform1f(m_LocWaterMove, 0.0f);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
    }
    if (m_LocWaterWind != -1)
    {
        fn_glUniform3f(m_LocWaterWind, 0.0f, 0.0f, 0.0f);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
    }
    m_LastWaterWind[0] = m_LastWaterWind[1] = m_LastWaterWind[2] = 0.0f;
    if (m_LocBaseIsWater != -1)
    {
        fn_glUniform1i(m_LocBaseIsWater, 0);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
    }
    if (m_LocOverlayIsWater != -1)
    {
        fn_glUniform1i(m_LocOverlayIsWater, 0);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
    }
    if (m_LocAlphaRef != -1)
    {
        fn_glUniform1f(m_LocAlphaRef, -1.0f);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
    }
    m_LastAlphaRef = -1.0f;
    // GLP-04: reset to "unset", not 0 -- even though the default upload above sends 0/0, the
    // sentinel must not assume it always precedes the first real SetWaterFlags() call.
    m_LastBaseIsWater    = -1;
    m_LastOverlayIsWater = -1;

    // Standard 64px-tile scale (64/64/TERRAIN_SCALE = 0.01) as a sane pre-first-draw default;
    // every real tile draw overwrites this via SetUVScale() before use.
    if (m_LocBaseUVScale != -1)
        fn_glUniform2f(m_LocBaseUVScale, 0.01f, 0.01f);
    if (m_LocOverlayUVScale != -1)
        fn_glUniform2f(m_LocOverlayUVScale, 0.01f, 0.01f);
    m_LastBaseUVScale[0] = m_LastBaseUVScale[1] = 0.01f;
    m_LastOverlayUVScale[0] = m_LastOverlayUVScale[1] = 0.01f;
    BindProgram(0);

    g_ErrorReport.Write(L"[TerrainShader] Created program ID %d, u_BaseTex loc %d, u_OverlayTex loc %d\r\n", m_Program,
                        m_LocBaseTex, m_LocOverlayTex);
}

void TerrainShader::DestroyGL()
{
    if (!m_Program)
        return;

    BindProgram(0);
    if (fn_glDeleteProgram)
    {
        fn_glDeleteProgram(m_Program);
        InvalidateProgramCache();
    }
    if (fn_glDeleteShader)
    {
        if (m_VertShader)
            fn_glDeleteShader(m_VertShader);
        if (m_FragShader)
            fn_glDeleteShader(m_FragShader);
    }
    m_Program = m_VertShader = m_FragShader = 0;
}

void TerrainShader::BindGL()
{
    if (m_Program != 0)
    {
        BindProgram(m_Program);
    }
}

extern int CachTexture;

void TerrainShader::SetBaseTexture(GLuint texID)
{
    BindTexture2D(0, texID);
    CachTexture = -1;  // Invalidate engine texture cache
}

void TerrainShader::SetOverlayTexture(GLuint texID)
{
    // GLP-05: no raw glActiveTexture(GL_TEXTURE0) restore anymore -- BindState now owns the
    // active texture unit as part of its bind-state monopoly (see BindState.cpp's BindTexture2D).
    BindTexture2D(1, texID);
}

void TerrainShader::SetUVScale(float baseScaleX, float baseScaleY, float overlayScaleX, float overlayScaleY)
{
    // Dirty-checked like SyncAlphaRef -- adjacent tiles on the same map very often share both
    // textures, so this is usually a no-op glUniform-wise.
    if (m_LocBaseUVScale != -1 && fn_glUniform2f &&
        (baseScaleX != m_LastBaseUVScale[0] || baseScaleY != m_LastBaseUVScale[1]))
    {
        fn_glUniform2f(m_LocBaseUVScale, baseScaleX, baseScaleY);
        m_LastBaseUVScale[0] = baseScaleX;
        m_LastBaseUVScale[1] = baseScaleY;
    }
    if (m_LocOverlayUVScale != -1 && fn_glUniform2f &&
        (overlayScaleX != m_LastOverlayUVScale[0] || overlayScaleY != m_LastOverlayUVScale[1]))
    {
        fn_glUniform2f(m_LocOverlayUVScale, overlayScaleX, overlayScaleY);
        m_LastOverlayUVScale[0] = overlayScaleX;
        m_LastOverlayUVScale[1] = overlayScaleY;
    }
}

void TerrainShader::SetWaterMove(float waterMove)
{
    if (m_LocWaterMove != -1 && fn_glUniform1f)
    {
        fn_glUniform1f(m_LocWaterMove, waterMove);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
    }
}

void TerrainShader::SetWaterWind(float phase, float radiansPerTile, float scaledAmplitude)
{
    if (m_LocWaterWind != -1 && fn_glUniform3f &&
        (phase != m_LastWaterWind[0] || radiansPerTile != m_LastWaterWind[1] ||
         scaledAmplitude != m_LastWaterWind[2]))
    {
        fn_glUniform3f(m_LocWaterWind, phase, radiansPerTile, scaledAmplitude);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
        m_LastWaterWind[0] = phase;
        m_LastWaterWind[1] = radiansPerTile;
        m_LastWaterWind[2] = scaledAmplitude;
    }
}

void TerrainShader::SetWaterFlags(bool baseIsWater, bool overlayIsWater)
{
    // GLP-04: dirty-checked, matching SyncAlphaRef/PassthroughShader's tri-state setters --
    // called once per visible terrain tile and almost always 0/0, so an unconditional write
    // here was two redundant glUniform1i per tile for the overwhelming majority of tiles.
    const int base = baseIsWater ? 1 : 0;
    if (m_LocBaseIsWater != -1 && fn_glUniform1i && base != m_LastBaseIsWater)
    {
        fn_glUniform1i(m_LocBaseIsWater, base);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
        m_LastBaseIsWater = base;
    }
    const int overlay = overlayIsWater ? 1 : 0;
    if (m_LocOverlayIsWater != -1 && fn_glUniform1i && overlay != m_LastOverlayIsWater)
    {
        fn_glUniform1i(m_LocOverlayIsWater, overlay);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
        m_LastOverlayIsWater = overlay;
    }
}

void TerrainShader::SyncAlphaRef()
{
    // Dirty-checked plain float compare — TerrainShader stays bound across many tile draws per
    // frustrum pass, so this must not cost a glUniform1f per tile (per the TASK-24 Lorencia FPS
    // lesson: per-tile GL calls are the enemy).
    if (m_LocAlphaRef != -1 && fn_glUniform1f && g_AlphaRef != m_LastAlphaRef)
    {
        fn_glUniform1f(m_LocAlphaRef, g_AlphaRef);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::UniformWrites);
        m_LastAlphaRef = g_AlphaRef;
    }
}
