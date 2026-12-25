// Purpose: testable helpers for ground item label cache teardown and afterimage passes.
// Entry points: ClearLabelTextureCache, TryGetAnimationKeyCount,
//   RenderObjectAfterImagePasses, RenderCharacterAfterImagePasses.
// Collaborators: ZzzInventory.cpp, ZzzObject.cpp, and render unit tests.
// Invariant: preserve draw pass order, restore caller Alpha/AnimationFrame/Position,
//   and never divide by zero or index out-of-bounds action metadata.

#pragma once

#include <array>

namespace WorldObject
{
template <class Cache, class DestroyTexture>
void ClearLabelTextureCache(Cache& cache, DestroyTexture destroyTexture)
{
    for (const auto& [key, entry] : cache)
    {
        if (entry.TextureId != 0)
        {
            destroyTexture(entry.TextureId);
        }
    }
    cache.clear();
}

template <class Model>
int TryGetAnimationKeyCount(const Model* models, int maxModels, int modelType, int currentAction)
{
    if (models == nullptr || modelType < 0 || modelType >= maxModels)
    {
        return 0;
    }

    const Model& model = models[modelType];
    if (model.Actions == nullptr || model.NumActions <= 0)
    {
        return 0;
    }

    if (currentAction < 0 || currentAction >= static_cast<int>(model.NumActions))
    {
        return 0;
    }

    const int keyCount = static_cast<int>(model.Actions[currentAction].NumAnimationKeys);
    return keyCount > 0 ? keyCount : 0;
}

template <class Object, class RenderPass>
void RenderObjectAfterImagePasses(Object* object, RenderPass renderPass)
{
    if (object == nullptr)
    {
        return;
    }

    const float originalAlpha = object->Alpha;
    const float originalFrame = object->AnimationFrame;
    const float firstGhostFrame = originalFrame - 1.4f;
    const float secondGhostFrame = originalFrame - 0.7f;

    if (firstGhostFrame > 0.0f)
    {
        object->Alpha = originalAlpha * 0.2f;
        object->AnimationFrame = firstGhostFrame;
        renderPass();
    }

    if (secondGhostFrame > 0.0f)
    {
        object->Alpha = originalAlpha * 0.6f;
        object->AnimationFrame = secondGhostFrame;
        renderPass();
    }

    object->Alpha = originalAlpha;
    object->AnimationFrame = originalFrame;
    renderPass();
}

template <class Object, class RenderPass>
void RenderCharacterAfterImageGhost(Object* object, const std::array<float, 3>& originPos,
                                    const std::array<float, 3>& startPos, float originalAlpha,
                                    float alphaScale, float ghostFrame, int animationKeyCount,
                                    RenderPass& renderPass)
{
    if (ghostFrame <= 0.0f || animationKeyCount <= 0)
    {
        return;
    }

    const float distanceRatio = ghostFrame / static_cast<float>(animationKeyCount);
    object->Alpha = originalAlpha * alphaScale;
    object->AnimationFrame = ghostFrame;
    for (int axis = 0; axis < 3; ++axis)
    {
        object->Position[axis] = startPos[axis] + (originPos[axis] - startPos[axis]) * distanceRatio;
    }
    renderPass();
}

template <class Object, class RenderPass>
void RenderCharacterAfterImagePasses(Object* object, int animationKeyCount, float aniInterval1,
                                     float aniInterval2, RenderPass renderPass)
{
    if (object == nullptr)
    {
        return;
    }

    const float originalAlpha = object->Alpha;
    const float originalFrame = object->AnimationFrame;
    const std::array<float, 3> originPos = {
        object->Position[0], object->Position[1], object->Position[2]
    };
    const std::array<float, 3> startPos = {
        object->StartPosition[0], object->StartPosition[1], object->StartPosition[2]
    };

    if (animationKeyCount > 0)
    {
        const float firstGhostFrame = originalFrame - aniInterval1;
        const float secondGhostFrame = originalFrame - aniInterval2;
        RenderCharacterAfterImageGhost(object, originPos, startPos, originalAlpha, 0.3f,
                                       firstGhostFrame, animationKeyCount, renderPass);
        RenderCharacterAfterImageGhost(object, originPos, startPos, originalAlpha, 0.5f,
                                       secondGhostFrame, animationKeyCount, renderPass);
    }

    for (int axis = 0; axis < 3; ++axis)
    {
        object->Position[axis] = originPos[axis];
    }
    object->Alpha = originalAlpha;
    object->AnimationFrame = originalFrame;
    renderPass();
}
}  // namespace WorldObject
