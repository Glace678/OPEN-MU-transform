#pragma once

#include "ZzzBMD.h"
#include <algorithm>
#include <cstring>

extern thread_local float ParentMatrix[3][4];
extern float              BoneScale;

namespace Render::Skeletal
{
// Linked items still call legacy effects which directly index the global BoneTransform array.
// Saving its address does not save its contents. Bracket the whole draw (including attached
// light sprites and every early return), not just the mesh submission inside it.
class ScopedLinkedPose final
{
public:
    explicit ScopedLinkedPose(BMD& model)
        : m(model), active(g_pActiveBoneTransform), palette(m.m_pCurrentBoneTransform), stamp(m.m_SkinStamp),
          external(m.m_ExternalMask), sourcePose(m.m_SourcePose), bodyScale(m.BodyScale), height(m.BodyHeight),
          extent(m.fTransformedSize), boneScale(BoneScale), skinScale(m.m_LastSkinScale), edgeScale(m.m_LastBoneScale),
          lastBodyScale(m.m_LastBodyScale), currentAnimation(m.CurrentAnimation), currentFrame(m.CurrentAnimationFrame),
          action(m.CurrentAction), prior(m.PriorAction), head(m.BoneHead), stream(m.StreamMesh), skin(m.Skin),
          hidden(m.HideSkin), light(m.LightEnable), contrast(m.ContrastEnable), translate(m.m_LastTranslate),
          lastLight(m.m_LastLightEnable), clothStart(clothUsed)
    {
        size_t required = 0;
        ForOuterCloth([&](float*, size_t count) { required += count; });
        if (required > clothArenaSize - clothUsed)
            return;  // A pathological nesting chain must not draw over a live cloth snapshot.
        ForOuterCloth([&](float* data, size_t count) {
            std::memcpy(clothArena + clothUsed, data, count * sizeof(float));
            clothUsed += count;
        });
        std::memcpy(globalBones, BoneTransform, sizeof(globalBones));
        if (palette && palette == m.m_PaletteCopy.get())
            std::memcpy(modelBones, palette, sizeof(modelBones));
        std::memcpy(parent, ParentMatrix, sizeof(parent));
        Copy(origin, m.BodyOrigin);
        Copy(angle, m.BodyAngle);
        Copy(tint, m.BodyLight);
        Copy(shadow, m.ShadowAngle);
        Copy(lastOrigin, m.m_LastBodyOrigin);
        Copy(lightPosition, m.m_LastLightPosition);
        valid = true;
    }

    ScopedLinkedPose(const ScopedLinkedPose&)            = delete;
    ScopedLinkedPose& operator=(const ScopedLinkedPose&) = delete;
    explicit          operator bool() const { return valid; }

    ~ScopedLinkedPose()
    {
        if (!valid)
            return;
        size_t cursor = clothStart;
        ForOuterCloth([&](float* data, size_t count) {
            std::memcpy(data, clothArena + cursor, count * sizeof(float));
            cursor += count;
        });
        clothUsed = clothStart;
        std::memcpy(BoneTransform, globalBones, sizeof(globalBones));
        if (palette && palette == m.m_PaletteCopy.get())
            std::memcpy(palette, modelBones, sizeof(modelBones));
        std::memcpy(ParentMatrix, parent, sizeof(parent));
        Copy(m.BodyOrigin, origin);
        Copy(m.BodyAngle, angle);
        Copy(m.BodyLight, tint);
        Copy(m.ShadowAngle, shadow);
        Copy(m.m_LastBodyOrigin, lastOrigin);
        Copy(m.m_LastLightPosition, lightPosition);
        m.BodyScale               = bodyScale;
        m.BodyHeight              = height;
        m.fTransformedSize        = extent;
        BoneScale                 = boneScale;
        m.m_LastSkinScale         = skinScale;
        m.m_LastBoneScale         = edgeScale;
        m.m_LastBodyScale         = lastBodyScale;
        m.CurrentAction           = action;
        m.PriorAction             = prior;
        m.CurrentAnimation        = currentAnimation;
        m.CurrentAnimationFrame   = currentFrame;
        m.BoneHead                = head;
        m.StreamMesh              = stream;
        m.Skin                    = skin;
        m.HideSkin                = hidden;
        m.LightEnable             = light;
        m.ContrastEnable          = contrast;
        m.m_LastTranslate         = translate;
        m.m_LastLightEnable       = lastLight;
        m.m_pCurrentBoneTransform = palette;
        m.m_SkinStamp             = stamp;
        m.m_SourcePose            = sourcePose;
        m.m_ExternalMask          = external;
        ResetActiveBoneTransform(active);
    }

private:
    static void             Copy(vec3_t& to, const vec3_t& from) { std::memcpy(to, from, sizeof(to)); }
    template <class F> void ForOuterCloth(F&& visit)
    {
        if (!external || !m.m_ClothCopy)
            return;
        for (int i = 0; i < std::min<int>(m.NumMeshs, MAX_MESH); ++i)
            if ((external & (uint64_t{1} << i)) && m.Meshs[i].NumVertices > 0)
                visit(m.m_ClothCopy->positions.data() + m.m_ClothCopy->offset[i],
                      3u * std::min<int>(m.Meshs[i].NumVertices, MAX_VERTICES));
    }
    // Render-thread-only, proportional writes. No copies/commit for ordinary rigid attachments.
    static constexpr size_t clothArenaSize = 3u * MAX_MESH * MAX_VERTICES;
    static inline float     clothArena[clothArenaSize];
    static inline size_t    clothUsed{};
    BMD&                    m;
    const BMD::BoneRows*    active;
    BMD::BoneRows*          palette;
    uint64_t                stamp, external;
    BMD::SourcePoseIdentity sourcePose;
    float                   bodyScale, height, extent, boneScale, skinScale, edgeScale, lastBodyScale, currentAnimation;
    short                   currentFrame;
    unsigned short          action, prior;
    int                     head;
    char                    stream, skin;
    bool                    hidden, light, contrast, translate, lastLight;
    size_t                  clothStart;
    bool                    valid{};
    BMD::BoneRows           globalBones[MAX_BONES], modelBones[MAX_BONES], parent;
    vec3_t                  origin, angle, tint, shadow, lastOrigin, lightPosition;
};
}
