#pragma once

#include "stdafx.h"
#include "Render/RHI/RHI.h"

constexpr int GPU_MAX_BONES = 200;

// DXP-14 increment 3: backed by RHI::CreateUniformBlock/UpdateUniformBlock instead of raw GL
// calls (same mechanical, GL-behavior-preserving migration GlobalUBO/SceneUBO got in increment
// 1) -- BMDMeshShader's BoneMatrices cbuffer depends on it existing under both backends.
class BoneUBO
{
public:
    static BoneUBO& Instance();

    void Create();
    void Destroy();
    void Bind();

    // Upload bone matrix palette for current character (numBones <= GPU_MAX_BONES).
    // boneTransforms is vec3_t[MAX_BONES][3][4] or vec3_t BoneTransform[MAX_BONES][4].
    // `version` is g_BoneTransformVersion (ZzzBMD.h) at the time of the call — combined
    // with the pointer and clamped bone count, it lets repeated calls with the same
    // (pointer, version, numBones) tuple (e.g. body + every equipped armor piece of one
    // character sharing the same active bone palette) skip the repack + UBO upload.
    // Pointer identity alone is NOT safe here — see SetActiveBoneTransform()'s callers.
    void UploadBones(const void* boneTransforms, int numBones, unsigned int version);

    bool IsCreated() const { return m_UBOHandle.IsValid(); }

private:
    BoneUBO() = default;
    ~BoneUBO();

    BoneUBO(const BoneUBO&)            = delete;
    BoneUBO& operator=(const BoneUBO&) = delete;

    void ResetCacheState();

    RHI::BufferHandle m_UBOHandle;
    // GLP-11: 3x vec4 affine rows per bone (row-major, straight from BoneTransform), not a
    // column-major mat4 -- the GPU no longer needs the constant (0,0,0,1) 4th row shipped to it.
    float m_BoneRows[GPU_MAX_BONES * 12];  // std140 vec4[3*GPU_MAX_BONES]

    const void*  m_LastUploadedPtr      = nullptr;
    unsigned int m_LastUploadedVersion  = 0xFFFFFFFFu;  // sentinel: never matches a real version
    int          m_LastUploadedNumBones = 0;
    int          m_HighWaterBones       = 0;
};
