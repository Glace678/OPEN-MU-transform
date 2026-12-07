// Purpose: simulate Raklion's animated statues and bone-attached water effects.
// Entry points: CGM_Raklion::StepAmbientObject.
// Collaborators: Raklion prop registration, fixed ticks and CPU bone evaluation.
// Invariant: each prop advances at most once per simulation tick, never on draw.
#include "stdafx.h"

#include "World/GameMaps/GM_Raklion.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include <bit>

namespace SEASON4A
{
namespace
{
bool IsAnimatedStatue(short type) noexcept
{
    return type == 16 || type == 17 || (type >= 19 && type <= 21);
}

bool IsSignalFire(short type) noexcept
{
    return type == 70 || type == 80;
}

void EmitSignalFire(OBJECT& object, std::minstd_rand& random)
{
    vec3_t light{};
    if (object.Type == 70)
    {
        Vector(0.1f, 0.4f, 1.0f, light);
    }
    else
    {
        Vector(0.7f, 0.2f, 0.1f, light);
    }

    constexpr int textures[]{BITMAP_FIRE_HIK1_MONO, BITMAP_FIRE_HIK2_MONO, BITMAP_FIRE_HIK3_MONO};
    const auto variant = random() % std::size(textures);
    CreateParticle(textures[variant], object.Position, object.Angle, light, variant == 1 ? 6 : 2, object.Scale);
    CreateParticle(BITMAP_FIRE_HIK1_MONO, object.Position, object.Angle, light, 2, object.Scale);
}

void ChangeStatueAnimation(OBJECT& object, std::minstd_rand& random)
{
    const auto action = object.CurrentAction;
    const float frame = object.AnimationFrame;
    if (object.Type == 16 && frame >= 19.0f)
    {
        SetAction(&object, static_cast<int>(random() % 2));
        return;
    }
    if (object.Type != 17)
        return;

    if (action <= 1 && frame >= 19.0f)
    {
        const auto roll = random() % 100;
        SetAction(&object, static_cast<int>(roll % 2 + (roll < 90 ? 0 : 2)));
    }
    else if ((action == 2 && frame >= 97.0f) || (action == 3 && frame >= 98.0f))
    {
        SetAction(&object, static_cast<int>(random() % 2));
    }
}

struct StatueEmitter
{
    OBJECT& object;
    int boneCount;
    vec3_t bones[MAX_BONES]{};

    void Water(int bone, int type, int subtype, float scale = 1.0f)
    {
        if (bone < 0 || bone >= boneCount)
            return;

        vec3_t light{1.0f, 1.0f, 1.0f};
        CreateParticle(type, bones[bone], object.Angle, light, subtype, scale);
    }
};

void EmitBrokenIce(StatueEmitter& emitter, float frame)
{
    if (frame >= 2.0f && frame <= 5.0f)
    {
        for (int bone = 0; bone < emitter.boneCount; ++bone)
            emitter.Water(bone, BITMAP_WATERFALL_5, 7);
    }
    else if (frame >= 11.0f && frame <= 14.0f)
    {
        if (frame > 12.0f && frame < 13.0f)
            return;
        const int first = frame <= 12.0f ? 6 : 9;
        for (int bone = first; bone < first + 3; ++bone)
            emitter.Water(bone, BITMAP_WATERFALL_5, 7);
    }
    else if (frame >= 15.0f && frame <= 17.0f)
    {
        for (int bone = 12; bone < 20; ++bone)
            emitter.Water(bone, BITMAP_WATERFALL_5, 7);
    }
}

void EmitWingedFountain(StatueEmitter& emitter)
{
    const float frame = emitter.object.AnimationFrame;
    emitter.Water(5, BITMAP_WATERFALL_3, 8, 2.0f);
    if (frame <= 8.0f || frame >= 12.0f)
    {
        emitter.Water(6, BITMAP_WATERFALL_3, 8, frame <= 8.0f ? 1.5f : 2.0f);
        emitter.Water(6, BITMAP_WATERFALL_5, 7, 0.1f);
    }

    if (frame > 15.0f)
        return;
    for (const int bone : {8, 11})
    {
        emitter.Water(bone, BITMAP_WATERFALL_3, 9, 2.0f);
        emitter.Water(bone, BITMAP_WATERFALL_5, 7, 0.1f);
    }
}

void EmitIceBreakingSmoke(StatueEmitter& emitter)
{
    const float frame = emitter.object.AnimationFrame;
    if (frame < 4.0f || frame > 8.0f)
        return;

    emitter.Water(7, BITMAP_WATERFALL_3, 9, 0.5f);
    emitter.Water(7, BITMAP_WATERFALL_5, 7);
    struct SmokePoint { int bone; float scale; };
    constexpr SmokePoint smoke[]{{7, 1.0f}, {16, 0.5f}, {17, 0.7f}, {20, 0.3f},
                                 {21, 0.3f}, {22, 0.5f}, {23, 0.3f}, {24, 0.3f}};
    for (const auto& point : smoke)
        emitter.Water(point.bone, BITMAP_WATERFALL_2, 5, point.scale);
}

void EmitStatueWater(OBJECT& object)
{
    if (!Models || object.Type < 0 || object.Type >= MAX_MODELS)
        return;

    auto& model = Models[object.Type];
    if (!model.Bones || model.NumBones <= 0 || model.NumBones > MAX_BONES)
        return;

    StatueEmitter emitter{object, model.NumBones};
    model.AnimationTransformOnlySelf(emitter.bones, &object);
    if (object.Type == 19)
    {
        EmitBrokenIce(emitter, object.AnimationFrame);
        for (int bone = 0; bone < model.NumBones; ++bone)
            emitter.Water(bone, BITMAP_WATERFALL_3, 8, 1.5f);
    }
    else if (object.Type == 20)
        EmitWingedFountain(emitter);
    else
        EmitIceBreakingSmoke(emitter);
}

int IdleTrigger(short type) noexcept
{
    if (type == 19)
        return 30;
    if (type == 20)
        return 25;
    return 19;
}
}

void CGM_Raklion::StepAmbientObject(OBJECT& object)
{
    if (!IsAnimatedStatue(object.Type) && !IsSignalFire(object.Type))
        return;

    auto [position, inserted] = m_ambientObjects.try_emplace(&object);
    auto& state = position->second;
    if (inserted)
    {
        const auto x = std::bit_cast<std::uint32_t>(object.Position[0]);
        const auto y = std::bit_cast<std::uint32_t>(object.Position[1]);
        state.random.seed(x ^ std::rotl(y, 9) ^ static_cast<std::uint32_t>(object.Type));
    }
    const int ticks = state.clock.Consume(WorldTime);
    for (int i = 0; i < ticks; ++i)
    {
        if (IsSignalFire(object.Type))
        {
            EmitSignalFire(object, state.random);
            continue;
        }

        if (object.Type <= 17)
        {
            ChangeStatueAnimation(object, state.random);
            continue;
        }

        if (object.CurrentAction == 0)
        {
            EmitStatueWater(object);
            const float endFrame = object.Type == 19 ? 19.5f : 19.0f;
            if (object.AnimationFrame >= endFrame)
                object.CurrentAction = 1;
        }
        else if (object.CurrentAction == 1 && state.random() % 40 == IdleTrigger(object.Type))
        {
            object.CurrentAction = 0;
        }
    }
}
}
