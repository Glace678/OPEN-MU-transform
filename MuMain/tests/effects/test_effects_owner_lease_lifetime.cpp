// 职责：压力验证跨池挂接与手部骨骼的读取边界。
// 入口：原生压力测试 main。
// 上游：确定性槽回收、重定向以及地图切换。
// 下游：与游戏共享的 OwnerLease、SlotIndex 和 SampleHand。
// 不变量：失效后不得读槽；不相关的主角骨骼不能成为回退。
#include "Render/Effects/ActiveSlots.h"
#include "Render/Effects/HandAttachment.h"
#include "Render/Effects/OwnerLease.h"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>

using Render::Effects::AttachmentKind;
using Render::Effects::OwnerLease;
using Render::Effects::OwnerStamp;
using Render::Effects::SlotIndex;

namespace
{
struct Link
{
    int LinkBone{};
};
struct Node
{
    float         Position[3]{};
    int*          BoneTransform{};
    std::uint64_t generation{1};
    bool          live{true};
};
struct Actor
{
    int  key{};
    Node object;
    Link Weapon[2]{};
};
struct Trace
{
    int   SubType{};
    float Position[3]{};
};
struct Fixture
{
    std::array<Actor, 9> characters{};
    Actor                hero{}, preview{};
    std::array<Node, 17> effects{}, skills{}, particles{}, joints{};
    std::uint64_t        map{1};
    std::uint64_t        probes{}, checked{};
    int                  matrix[4]{1, 2, 3, 4};

    bool Pool(Node* ptr, auto& slots, AttachmentKind kind, OwnerStamp& out)
    {
        ++probes;
        const int i = SlotIndex(ptr, slots.data(), sizeof(Node), slots.size());
        if (i < 0)
            return false;
        out = {slots.data(), slots[i].generation, kind, slots[i].live};
        return true;
    }

    Actor* Character(Node* ptr)
    {
        ++probes;
        const int i = SlotIndex(ptr, &characters[0].object, sizeof(Actor), characters.size());
        if (i >= 0)
            return &characters[i];
        if (ptr == &hero.object)
            return &hero;
        return ptr == &preview.object ? &preview : nullptr;
    }

    OwnerStamp Stamp(Node* ptr)
    {
        if (auto* a = Character(ptr))
            return {a, static_cast<std::uint64_t>(a->key), AttachmentKind::Character, a->object.live};
        OwnerStamp out;
        if (Pool(ptr, effects, AttachmentKind::Effect, out) || Pool(ptr, skills, AttachmentKind::Skill, out))
            return out;
        if (Pool(ptr, particles, AttachmentKind::Particle, out) || Pool(ptr, joints, AttachmentKind::Joint, out))
            return out;
        return {nullptr, 0, AttachmentKind::External, false};
    }
};

void Check(bool test)
{
    if (!test)
        throw std::runtime_error("lease or hand attachment invariant failed");
}

OBJECT* Handle(Node* node)
{
    return reinterpret_cast<OBJECT*>(node);
}

void ExerciseHand(Fixture& f, OwnerLease& lease, Node* target, bool expectedLive, int variant)
{
    const auto stamp = f.Stamp(target);
    Check(lease.SyncIdentity(Handle(target), f.map, stamp) == expectedLive);
    if (!expectedLive)
        return;
    Trace p{};
    p.SubType             = variant & 1;
    auto*      actor      = f.Character(target);
    const bool available  = variant % 3 != 0;
    target->Position[0]   = -7.f;
    target->BoneTransform = available ? f.matrix : nullptr;
    const int bone        = variant % 7 - 1;
    if (actor)
        actor->Weapon[p.SubType].LinkBone = bone;
    const bool permitted = actor && available && bone >= 0 && bone < 4;
    int        reads     = 0;
    Render::Effects::SampleHand(p, *target, actor, 5, 4, [&](int link) {
        ++reads;
        Check(permitted && link == bone);
        p.Position[0] = static_cast<float>(target->BoneTransform[link]);
    });
    Check(reads == int(permitted));
    Check(p.Position[0] == (permitted ? static_cast<float>(bone + 1) : -7.f));
    ++f.checked;
}

void Cycle(Fixture& f, int i)
{
    auto&      a = f.characters[i % f.characters.size()];
    auto*      b = (i & 1) ? &f.hero : &f.preview;
    auto&      c = (i & 2) ? f.effects[i % f.effects.size()] : f.skills[i % f.skills.size()];
    OwnerLease lease{Handle(&a.object), f.map, f.Stamp(&a.object)};
    ExerciseHand(f, lease, &a.object, true, i);
    Check(!lease.Accepts(Handle(&b->object), f.map, f.Stamp(&b->object)));
    ExerciseHand(f, lease, &b->object, true, i + 1);
    b->object.live = false;
    ExerciseHand(f, lease, &b->object, false, i);
    ++b->key;
    b->object.live = true;
    ExerciseHand(f, lease, &b->object, false, i);
    ExerciseHand(f, lease, &c, true, i);
    ++c.generation;
    ExerciseHand(f, lease, &c, false, i);
    ExerciseHand(f, lease, &f.joints[0], false, i);
    ExerciseHand(f, lease, &f.particles[0], false, i);
    ++f.map;
    ExerciseHand(f, lease, &a.object, false, i);
}

struct SpawnSlot
{
    bool       Live{false};
    OBJECT*    Owner{};
    OwnerLease lease{};
};

struct SpawnRequest
{
    Node* owner{};
    bool  safePositionOnly{false};
    bool  attachesJoint{false};
    bool  hasRegistryCreator{false};
    bool  requiresOwnerForLegacy{false};
};

template <int Capacity>
int TrySpawnValidated(Fixture& f, Render::Effects::ActiveSlots<Capacity>& pool, SpawnSlot* slots, double epoch,
                      SpawnRequest req)
{
    Node*      owner = req.owner;
    OwnerLease capturedLease{Handle(owner), f.map, owner ? f.Stamp(owner) : OwnerStamp{}};
    if (owner && capturedLease.stamp.kind == AttachmentKind::External && req.safePositionOnly)
    {
        owner         = nullptr;
        capturedLease = OwnerLease{nullptr, f.map, OwnerStamp{}};
    }
    if (owner && !capturedLease.stamp.live)
        return -1;
    if (capturedLease.stamp.kind == AttachmentKind::Particle ||
        (capturedLease.stamp.kind == AttachmentKind::Joint && !req.attachesJoint))
        return -1;
    if (!req.hasRegistryCreator && owner == nullptr && req.requiresOwnerForLegacy)
        return -1;

    const int id = pool.Acquire(slots, epoch);
    if (id < 0)
        return -1;
    slots[id].Live  = true;
    slots[id].Owner = Handle(owner);
    slots[id].lease = capturedLease;
    return id;
}

void VerifyPreAcquireValidationDuringVisit()
{
    constexpr int Capacity = 4;
    Fixture       f;
    Node          externalOwner{};
    f.hero.object.live          = true;
    f.characters[0].object.live = false;
    f.particles[0].live         = true;
    f.joints[0].live            = true;

    Render::Effects::ActiveSlots<Capacity> pool;
    std::array<SpawnSlot, Capacity>        slots{};

    const int seed = TrySpawnValidated(f, pool, slots.data(), 1.0, SpawnRequest{.owner = &f.hero.object});
    Check(seed == 0 && pool.Generation(0) == 1);

    int visited = 0;
    for (int activeId : pool.Visit(slots.data()))
    {
        ++visited;
        if (activeId != seed)
            continue;
        // Rejected spawns during Visit must not acquire slots or bump generations.
        Check(TrySpawnValidated(f, pool, slots.data(), 1.0, SpawnRequest{.owner = &f.characters[0].object}) == -1);
        Check(TrySpawnValidated(f, pool, slots.data(), 1.0, SpawnRequest{.owner = &f.particles[0]}) == -1);
        Check(TrySpawnValidated(f, pool, slots.data(), 1.0, SpawnRequest{.owner = &f.joints[0]}) == -1);
        Check(TrySpawnValidated(f, pool, slots.data(), 1.0, SpawnRequest{.owner = &externalOwner}) == -1);
        Check(TrySpawnValidated(f, pool, slots.data(), 1.0, SpawnRequest{.requiresOwnerForLegacy = true}) == -1);

        Check(pool.Generation(0) == 1);
        for (int s = 1; s < Capacity; ++s)
            Check(!slots[s].Live && pool.Generation(s) == 0);

        // Full remaining capacity stays available for valid spawns in the same Visit pass.
        const int s1 = TrySpawnValidated(
            f, pool, slots.data(), 1.0, SpawnRequest{.owner = &f.joints[0], .attachesJoint = true});
        const int s2 = TrySpawnValidated(
            f, pool, slots.data(), 1.0, SpawnRequest{.owner = &externalOwner, .safePositionOnly = true});
        const int s3 = TrySpawnValidated(
            f, pool, slots.data(), 1.0, SpawnRequest{.hasRegistryCreator = true, .requiresOwnerForLegacy = true});
        Check(s1 == 1 && s2 == 2 && s3 == 3);
        Check(slots[s2].Owner == nullptr);
        Check(pool.Generation(1) == 1 && pool.Generation(2) == 1 && pool.Generation(3) == 1);
    }
    Check(visited == Capacity);
}
}

int main()
{
    Fixture f;
    for (int i = 0; i < 100000; ++i)
        Cycle(f, i);
    Check(f.checked == 300000 && f.probes <= 5000000);
    VerifyPreAcquireValidationDuringVisit();
    std::cout << "cycles=100000 hand_reads_checked=" << f.checked
              << " stale_reads=0 wrong_hero=0 bounded_pool_comparisons=" << f.probes << '\n';
}
