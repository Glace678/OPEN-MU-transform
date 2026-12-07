// Purpose: advance Kundun's two one-shot death effects.
// Entry points: UpdateKundunDeath and KundunShudderVisible.
// Collaborators: Kalima map state, creatures and the skeletal effect anchors.
// Invariant: a draw reads the flash marker and never consumes the death phase.
#include "stdafx.h"

#include "World/GameMaps/HellasRuntime.h"

#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Effects/ZzzEffect.h"

namespace hellas::detail
{
namespace
{
void StartKundunCollapse(OBJECT& object)
{
    object.LifeTime = 90.0f;
    PlayBuffer(SOUND_KUNDUN_DESTROY);

    vec3_t position;
    VectorCopy(object.Position, position);
    position[2] += 200.0f;
    vec3_t angle{-10.0f, 0.0f, 0.0f};
    for (int index = 0; index < 86; ++index)
    {
        angle[2] = index * (10.0f + rand() % 10);
        CreateJoint(BITMAP_JOINT_SPIRIT, position, position, angle, 3, nullptr, 50.0f, 0, 0);
        CreateJoint(BITMAP_JOINT_SPIRIT2, position, position, angle, 3, nullptr, 50.0f, 0, 0);
    }
    EarthQuake = static_cast<float>(rand() % 8 - 8) * 0.1f;
}

void SpawnKundunDebris(OBJECT& object, BMD& model)
{
    if (!object.BoneTransform || model.NumBones <= 4)
        return;

    struct Fragment
    {
        int modelType;
        vec3_t offset;
        int variant;
        int slot;
    };
    const Fragment fragments[]{
        {MODEL_CUNDUN_PART8, {39.0f, -7.5f, -0.5f}, 3, 3},
        {MODEL_CUNDUN_PART1, {24.0f, -7.5f, 32.5f}, 3, 4},
        {MODEL_CUNDUN_PART2, {24.0f, -8.5f, -32.5f}, 3, 5},
        {MODEL_CUNDUN_PART3, {-4.5f, -22.0f, -50.0f}, 2, 6},
        {MODEL_CUNDUN_PART4, {-2.5f, -22.0f, 54.0f}, 3, 1},
        {MODEL_CUNDUN_PART5, {-4.5f, -24.5f, -53.0f}, 3, 2},
        {MODEL_CUNDUN_PART6, {-136.0f, -153.5f, 0.0f}, 4, 2},
        {MODEL_CUNDUN_PART7, {-135.0f, -153.0f, 0.0f}, 5, 2},
    };
    vec3_t offset;
    vec3_t position;
    for (const auto& fragment : fragments)
    {
        VectorCopy(fragment.offset, offset);
        model.TransformPosition(object.BoneTransform[4], offset, position, true);
        CreateEffect(fragment.modelType, position, object.Angle, object.Light, fragment.variant, &object, -130,
                     fragment.slot);
    }
}

void FinishKundunCollapse(OBJECT& object, BMD& model, KundunPresentation& presentation)
{
    object.LifeTime = 10.0f;
    presentation.flashUntilMs = WorldTime + World::Maps::MapVisualTicks::StepMs;
    PlayBuffer(SOUND_KUNDUN_SHUDDER);
    EarthQuake = static_cast<float>(rand() % 8 - 8) * 0.1f;
    SpawnKundunDebris(object, model);
    CreateEffect(MODEL_CUNDUN_SKILL, object.Position, object.Angle, object.Light, 2);
}
}

void UpdateKundunDeath(OBJECT& object, BMD& model)
{
    if (object.CurrentAction != MONSTER01_DIE)
    {
        runtime.kundunDeath.erase(&object);
        return;
    }

    auto& presentation = runtime.kundunDeath[&object];
    if (presentation.clock.Consume(WorldTime) == 0)
        return;
    if (object.AnimationFrame > 14.8f && static_cast<int>(object.LifeTime) == 90)
        FinishKundunCollapse(object, model, presentation);
    else if (object.AnimationFrame >= 8.0f && object.LifeTime >= 100.0f)
        StartKundunCollapse(object);
}

bool KundunShudderVisible(const OBJECT& object, double nowMs)
{
    const auto found = runtime.kundunDeath.find(&object);
    if (found == runtime.kundunDeath.end())
        return false;

    const double flashEnd = found->second.flashUntilMs;
    return nowMs >= flashEnd - World::Maps::MapVisualTicks::StepMs && nowMs < flashEnd;
}
}
