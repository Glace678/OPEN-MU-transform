#ifndef PLANAR_SHADOW_SHADER_H
#define PLANAR_SHADOW_SHADER_H

#pragma once

#include "stdafx.h"
#include <SDL3/SDL.h>

class CPlanarShadowShader
{
public:
    static CPlanarShadowShader& Instance();

    bool Init();
    void Shutdown();
    bool IsSupported() const { return m_bInitialized && m_bSupported; }

    // `mvp` is the camera view*projection matrix (DXP-06: replaces the old FFP
    // gl_ModelViewProjectionMatrix read) — callers already have this via BMD::RenderMesh()'s
    // GetCurrentMVP() cache, since shadow vertices are pre-transformed to world space on the CPU.
    bool Begin(const float* bodyOrigin, const float mvp[16], float sx = 2000.0f, float sy = 4000.0f,
               float alpha = 0.45f);
    void End();

    // Uploads `vertexCount` positions (flat vec3 array, `vertexCount*3` floats, non-indexed
    // triangle list — matches the CPU callers' existing glDrawArrays submission) and draws them
    // through this shader's own VAO/VBO. Only valid to call while Begin() is active.
    void Draw(const float* vertices, int vertexCount);

    // Draw a contiguous range from the model's indexed rest pose. The caller binds
    // the palette and supplies the same scale/origin used by the main body pass.
    void DrawGPUSkinned(GLuint vao, unsigned firstIndex, unsigned indexCount, const float* skinOrigin,
                        float skinScale, float restScale, float rotationScale);

    bool IsActive() const { return m_bActive; }

private:
    CPlanarShadowShader();
    ~CPlanarShadowShader();

    bool LoadGLFunctions();
    bool CompileShaders();
    void CreateBuffers();
    void DestroyBuffers();

    bool InitGL();
    void ShutdownGL();
    bool BeginGL(const float* bodyOrigin, const float mvp[16], float sx, float sy, float alpha);
    void EndGL();
    void DrawGL(const float* vertices, int vertexCount);
    void ResetUniformCache();
    void SetUniformInt(GLint location, int value, int& cached, bool& valid);
    void SetUniformFloat(GLint location, float value, float& cached, bool& valid);
    void SetUniformVec3(GLint location, const float value[3], float cached[3], bool& valid);
    void SetUniformMat4(GLint location, const float value[16], float cached[16], bool& valid);

    struct UniformCache
    {
        float bodyOrigin[3]{};
        float sx            = 0.0f;
        float sy            = 0.0f;
        float shadowAlpha   = 0.0f;
        float mvp[16]{};
        int   useGPUSkin    = 0;
        float skinOrigin[3]{};
        float skinScale     = 0.0f;
        float restScale     = 0.0f;
        float rotationScale = 0.0f;

        bool hasBodyOrigin    = false;
        bool hasSx            = false;
        bool hasSy            = false;
        bool hasShadowAlpha   = false;
        bool hasMVP           = false;
        bool hasUseGPUSkin    = false;
        bool hasSkinOrigin    = false;
        bool hasSkinScale     = false;
        bool hasRestScale     = false;
        bool hasRotationScale = false;
    };

    bool m_bInitialized = false;
    bool m_bSupported   = false;
    bool m_bActive      = false;

    GLuint m_hProgram        = 0;
    GLuint m_hVertexShader   = 0;
    GLuint m_hFragmentShader = 0;

    GLint m_locBodyOrigin    = -1;
    GLint m_locSx            = -1;
    GLint m_locSy            = -1;
    GLint m_locShadowAlpha   = -1;
    GLint m_locMVP           = -1;
    GLint m_locUseGPUSkin    = -1;  // DXP-20: 1 = skin a_Pos via BoneMatrices[a_BoneIndex] before the skew
    GLint m_locSkinOrigin    = -1;  // DXP-20: mirrors RenderMesh's gpuBodyOrigin (world placement of skinned rest pose)
    GLint m_locSkinScale     = -1;  // DXP-20: mirrors RenderMesh's gpuBodyScale
    GLint m_locRestScale     = -1;
    GLint m_locRotationScale = -1;

    UniformCache m_UniformCache{};

    GLuint m_VAO         = 0;
    GLuint m_VBO         = 0;
    size_t m_VBOCapacity = 0;
};

#endif  // PLANAR_SHADOW_SHADER_H
