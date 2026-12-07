// 职责：解析真实粒子上的手部锚点。
// 入口：HandPosition。
// 上游：出生策略与固定步。
// 下游：可验证的模型或出生位置的值快照。
// 不变量：未知来源不允许触达骨骼，且不补用主角骨骼。
#include "stdafx.h"
#include "HandAttachment.h"
#include "ZzzEffect.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Models/ZzzBMD.h"
void HandPosition(PARTICLE* o)
{
    if (o == nullptr)
    {
        return;
    }

    OBJECT*    owner = o->Target;
    const auto slot  = Render::Effects::SlotIndex(o, Particles, sizeof(PARTICLE), MAX_PARTICLES);
    if (!owner && slot >= 0 && Render::Effects::ReadHandAnchor(slot, o->Position))
        return;
    if (!owner || slot < 0 || !Render::Effects::ParticleLease(slot).SyncAndValidate(owner))
    {
        o->Live = false;
        return;
    }

    const auto* character = Render::Effects::OwnerLease::CharacterFor(owner);
    const bool  valid     = Models && owner->Type >= 0 && owner->Type < MAX_MODELS;
    const int   count     = valid ? Models[owner->Type].NumBones : 0;
    Render::Effects::SampleHand(*o, *owner, character, count, MAX_BONES, [&](int bone) {
        vec3_t offset{};
        if (o->Type == BITMAP_FLARE_RED || o->Type == BITMAP_SHINY + 2)
            offset[1] = -120.f;
        auto& model = Models[owner->Type];
        VectorCopy(owner->Position, model.BodyOrigin);
        model.TransformPosition(owner->BoneTransform[bone], offset, o->Position, true);
    });
}
