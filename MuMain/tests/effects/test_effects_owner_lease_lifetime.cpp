// 职责：压力验证跨池挂接与手部骨骼的读取边界。
// 入口：原生压力测试 main。
// 上游：确定性槽回收、重定向以及地图切换。
// 下游：与游戏共享的 OwnerLease、SlotIndex 和 SampleHand。
// 不变量：失效后不得读槽；不相关的主角骨骼不能成为回退。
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
    int           key{};
    std::uint64_t rosterGeneration{1};
    Node          object;
    Link          Weapon[2]{};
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
            return {a, a->rosterGeneration, AttachmentKind::Character, a->rosterGeneration != 0 && a->object.live};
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
    b->key         = (i & 4) ? 0 : 77;
    b->object.live = false;
    ExerciseHand(f, lease, &b->object, false, i);
    ++b->rosterGeneration;
    b->object.live = true;
    ExerciseHand(f, lease, &b->object, false, i);
    const std::uint64_t savedGeneration = b->rosterGeneration;
    b->rosterGeneration                 = 0;
    Check(!f.Stamp(&b->object).live);
    b->rosterGeneration = savedGeneration;
    ExerciseHand(f, lease, &c, true, i);
    ++c.generation;
    ExerciseHand(f, lease, &c, false, i);
    ExerciseHand(f, lease, &f.joints[0], false, i);
    ExerciseHand(f, lease, &f.particles[0], false, i);
    ++f.map;
    ExerciseHand(f, lease, &a.object, false, i);
}
}

int main()
{
    Fixture f;
    for (int i = 0; i < 100000; ++i)
        Cycle(f, i);
    Check(f.checked == 300000 && f.probes <= 5000000);
    std::cout << "cycles=100000 hand_reads_checked=" << f.checked
              << " stale_reads=0 wrong_hero=0 bounded_pool_comparisons=" << f.probes << '\n';
}
