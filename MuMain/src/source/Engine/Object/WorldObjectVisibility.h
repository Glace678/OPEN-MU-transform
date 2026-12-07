// Purpose: shared rules for world visibility, fixed-time fades and spatial traversal.
// Entry points: VisitBlocks, VisitBlock, LoginDrawMode and AdvanceLoginFade.
// Collaborators: object simulation, world pass dispatch and synthetic spatial tests.
// Invariant: querying visibility neither writes the object list nor advances a clock.

#pragma once

#include "Core/Time/FrameScaling.h"
#include <array>

namespace WorldObject
{
constexpr int GridWidth = 16;
constexpr float BlockRadius = -180.0f;
constexpr float WorldToTile = 0.01f;

inline float EffectPhase(double milliseconds)
{
    return static_cast<float>(std::fmod(std::max(0.0, milliseconds) / 40.0, 40.0));
}

inline bool AdvanceSmokeTimer(float& timer, int phase, bool triggered)
{
    if (!triggered)
        return false;
    const int key = static_cast<int>(timer + phase);
    timer += 1.0f;
    return key % 4 == 0;
}

template<class Model, class Object, class Bones>
void TransformBounds(Model& model, Object& object, Bones* sceneBones, bool translate)
{
    auto* bones = object.EnableBoneMatrix ? object.BoneTransform : sceneBones;
    model.Transform(bones, object.BoundingBoxMin, object.BoundingBoxMax, &object.OBB, translate);
}

inline float BlockCenter(int coordinate) { return float(coordinate * GridWidth + GridWidth / 2); }

template<class Block, class Visit>
void VisitBlocks(Block (&blocks)[GridWidth * GridWidth], Visit visit)
{
    for (int row = 0; row < GridWidth; ++row)
        for (int column = 0; column < GridWidth; ++column)
            visit(blocks[row * GridWidth + column], row, column);
}

template<class Block, class Visit>
void VisitLive(const Block& block, Visit visit)
{
    for (auto* object = block.Head; object; object = object->Next)
        if (object->Live)
            visit(*object);
}

template<class Block, class Special, class Normal>
void VisitBlock(const Block& block, bool inView, bool hasSpecialPass, Special special, Normal normal)
{
    if (!block.Head)
        return;
    if (hasSpecialPass)
        for (auto* object = block.Head; object; object = object->Next)
            special(*object);
    if (inView)
        VisitLive(block, normal);
}

template<class Object, class Frustum>
bool ObjectInView(const Object& object, float range, Frustum frustum)
{
    return frustum(object.Position[0] * WorldToTile, object.Position[1] * WorldToTile,
                   range + object.CollisionRange);
}

// Some legacy map mesh hooks borrow OBJECT as scratch, and effect owners must retain its real address.
// Keep the presentation changes visible during a pass, never after it. Do not copy or replace an OBJECT.
template<class Object>
class ScopedDrawFields
{
public:
    explicit ScopedDrawFields(Object& value)
        : o(value), position(std::to_array(value.Position)), light(std::to_array(value.Light)),
          alpha(value.Alpha), target(value.AlphaTarget), timer(value.Timer), blend(value.BlendMeshLight),
          u(value.BlendMeshTexCoordU), v(value.BlendMeshTexCoordV), frame(value.AnimationFrame),
          prior(value.PriorAnimationFrame), scale(value.Scale), mesh(value.BlendMesh), hidden(value.HiddenMesh),
          after(value.m_bRenderAfterCharacter) {}
    ~ScopedDrawFields()
    {
        std::copy(position.begin(), position.end(), o.Position);
        std::copy(light.begin(), light.end(), o.Light);
        o.Alpha = alpha;
        o.AlphaTarget = target;
        o.Timer = timer;
        o.BlendMeshLight = blend;
        o.BlendMeshTexCoordU = u;
        o.BlendMeshTexCoordV = v;
        o.AnimationFrame = frame;
        o.PriorAnimationFrame = prior;
        o.Scale = scale;
        o.BlendMesh = mesh;
        o.HiddenMesh = hidden;
        o.m_bRenderAfterCharacter = after;
    }
    ScopedDrawFields(const ScopedDrawFields&) = delete;
    ScopedDrawFields& operator=(const ScopedDrawFields&) = delete;

private:
    Object& o;
    std::array<float, 3> position, light;
    float alpha, target, timer, blend, u, v, frame, prior, scale;
    decltype(Object::BlendMesh) mesh;
    decltype(Object::HiddenMesh) hidden;
    bool after;
};

enum class LoginVisibility { Outside, Hidden, Normal, Landmark };

inline LoginVisibility LoginDrawMode(int type, int maxType, float distance, float limit, bool inFrustum)
{
    const bool landmark = (type >= 122 && type <= 124) || type == 159 || type == 126 || type == 129 || type == 127;
    if (landmark && inFrustum && distance < limit * 2.0f)
        return LoginVisibility::Landmark;
    if (inFrustum && distance < limit && type <= maxType)
        return LoginVisibility::Normal;
    return distance > limit ? LoginVisibility::Outside : LoginVisibility::Hidden;
}

template<class Object>
void AdvanceLoginFade(Object& object, LoginVisibility mode, float referenceScale)
{
    const float step = Core::Time::ScaleLinearStep(0.03f, referenceScale);
    if (mode == LoginVisibility::Landmark)
        object.BlendMeshLight = std::min(1.0f, object.BlendMeshLight + step);
    if (mode == LoginVisibility::Normal || mode == LoginVisibility::Landmark)
        object.AlphaTarget = std::min(1.0f, object.AlphaTarget + step);
    else if (mode == LoginVisibility::Outside && object.AlphaTarget != 0.0f)
        object.AlphaTarget = object.BlendMeshLight = object.Alpha = 0.0f;
}
}
