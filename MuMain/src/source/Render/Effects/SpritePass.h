// Responsibility: Pure sprite water-pass filtering, animation-frame stepping,
// additive batch ordering, explicit pool retirement, and scoped depth-mask
// alpha-test state restoration.
// Entry points: Render::Effects::SpritePass::{ComputeFrameDelta,
// AdvanceAnimationFrame, ShouldRenderInPass, NeedsDepthMaskedAlphaTest,
// IsAdditiveBatchable, BuildDrawOrder, AdvanceSprites, RetireSprites,
// ScopedDepthMaskAlphaTest}.
// Collaborators: zzzeffectsprite.cpp, ActiveSlots.h, JointTrail.h, and
// MuMain/tests/effects/test_sprite_water_pass_purity.cpp.
// Invariants: BuildDrawOrder never mutates sprite Live or AnimationFrame;
// water-pass height thresholds stay <= 350.f (pass 1) and > 300.f (pass 2);
// RetireSprites is O(active) with zero heap allocations.
#pragma once

#include "Render/Effects/JointTrail.h"

#include <algorithm>
#include <cstdint>

namespace Render::Effects::SpritePass
{
constexpr float kSpriteFrameMin  = 0.2f;
constexpr float kSpriteFrameMax  = 1.0f;
constexpr float kSpriteFrameStep = 0.1f;

constexpr float kWaterPass1MaxZ = 350.f;
constexpr float kWaterPass2MinZ = 300.f;

inline float ComputeFrameDelta(float fpsAnimationFactor)
{
    return kSpriteFrameStep * fpsAnimationFactor;
}

inline float AdvanceAnimationFrame(float currentFrame, bool isVisible, float delta)
{
    const float nextFrame = currentFrame + (isVisible ? delta : -delta);
    return std::clamp(nextFrame, kSpriteFrameMin, kSpriteFrameMax);
}

inline bool ShouldRenderInPass(float positionZ, std::uint8_t waterPass)
{
    if (waterPass == 1)
    {
        return positionZ <= kWaterPass1MaxZ;
    }
    if (waterPass == 2)
    {
        return positionZ > kWaterPass2MinZ;
    }
    return true;
}

inline bool NeedsDepthMaskedAlphaTest(int type, int subType, int formationMarkType)
{
    return type == formationMarkType || subType == 2;
}

inline bool IsAdditiveBatchable(int type, int subType, int formationMarkType)
{
    return type != formationMarkType && subType == 0;
}

template <class Slot, class Pool>
int BuildDrawOrder(const Slot* sprites, Pool& pool, std::uint8_t waterPass, int formationMarkType, bool suppress,
                   JointTrail::Draw* outOrder)
{
    if (suppress)
    {
        return 0;
    }

    int count = 0;
    for (const int index : pool.Visit(sprites))
    {
        const auto& sprite = sprites[index];
        if (!ShouldRenderInPass(sprite.Position[2], waterPass))
        {
            continue;
        }
        outOrder[count++] = {index, sprite.Type, IsAdditiveBatchable(sprite.Type, sprite.SubType, formationMarkType)};
    }
    JointTrail::GroupAdditive(outOrder, count);
    return count;
}

template <class Slot, class Pool>
void AdvanceSprites(Slot* sprites, Pool& pool, float fpsAnimationFactor)
{
    const float delta = ComputeFrameDelta(fpsAnimationFactor);
    for (const int index : pool.Visit(sprites))
    {
        auto& sprite          = sprites[index];
        sprite.AnimationFrame = AdvanceAnimationFrame(sprite.AnimationFrame, sprite.Visible, delta);
    }
}

template <class Slot, class Pool>
void RetireSprites(Slot* sprites, Pool& pool)
{
    for (const int index : pool.Visit(sprites))
    {
        sprites[index].Live = false;
    }
}

template <class EnableFn, class DisableFn>
class ScopedDepthMaskAlphaTest
{
public:
    ScopedDepthMaskAlphaTest(bool active, EnableFn enableAlphaTest, DisableFn disableDepthMask)
        : active_(active), disableDepthMask_(disableDepthMask)
    {
        if (active_)
        {
            enableAlphaTest();
        }
    }

    ~ScopedDepthMaskAlphaTest()
    {
        if (active_)
        {
            disableDepthMask_();
        }
    }

    ScopedDepthMaskAlphaTest(const ScopedDepthMaskAlphaTest&)            = delete;
    ScopedDepthMaskAlphaTest& operator=(const ScopedDepthMaskAlphaTest&) = delete;

private:
    bool      active_;
    DisableFn disableDepthMask_;
};
}  // namespace Render::Effects::SpritePass
