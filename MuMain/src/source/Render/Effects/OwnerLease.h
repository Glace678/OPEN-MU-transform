// 职责：校验非拥有型挂接句柄。
// 入口：Capture、SyncAndValidate 与 Matches。
// 上游：特效、粒子和飘带。
// 下游：定长槽索引与角色键。
// 不变量：绘制仅读取；旧世代及已回收的引用不得自动续租。
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <unordered_map>

class OBJECT;
class CHARACTER;

namespace Render::Effects
{
inline int SlotIndex(const void* candidate, const void* first, std::size_t stride, int count)
{
    if (!candidate || !first || !stride || count <= 0)
        return -1;
    const auto address = reinterpret_cast<std::uintptr_t>(candidate);
    const auto base    = reinterpret_cast<std::uintptr_t>(first);
    if (address < base)
        return -1;
    const auto offset = address - base;
    if (offset % stride || offset / stride >= static_cast<std::size_t>(count))
        return -1;
    return static_cast<int>(offset / stride);
}

enum class AttachmentKind
{
    None,
    Character,
    WorldPool,
    Effect,
    Skill,
    Sprite,
    Particle,
    Joint,
    External
};

struct OwnerStamp
{
    const void*    pool{};
    std::uint64_t  generation{};
    AttachmentKind kind{};
    bool           live{};
    bool           SameIdentity(const OwnerStamp& next) const
    {
        return pool == next.pool && kind == next.kind && generation == next.generation;
    }
};

const std::uint64_t& SkillSlotGeneration(int i);
void                 NoteSkillBirth(int i, double now);

inline std::uint64_t NextWorldObjectGeneration() noexcept
{
    static std::atomic<std::uint64_t> s_nextGeneration{1u};
    std::uint64_t gen = s_nextGeneration.fetch_add(1u, std::memory_order_relaxed);
    if (gen == 0u)
        gen = s_nextGeneration.fetch_add(1u, std::memory_order_relaxed);
    return gen;
}

namespace Detail
{
struct WorldObjectRegistry
{
    std::mutex                                       mutex;
    std::unordered_map<const OBJECT*, std::uint64_t> active;
};

inline WorldObjectRegistry& GetWorldObjectRegistry()
{
    static WorldObjectRegistry s_registry;
    return s_registry;
}
}

inline void RegisterWorldObjectGeneration(const OBJECT* object, std::uint64_t generation)
{
    if (!object || generation == 0u)
        return;
    auto&                       reg = Detail::GetWorldObjectRegistry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    reg.active[object] = generation;
}

inline void UnregisterWorldObjectGeneration(const OBJECT* object)
{
    if (!object)
        return;
    auto&                       reg = Detail::GetWorldObjectRegistry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    reg.active.erase(object);
}

inline std::uint64_t LookupWorldObjectGeneration(const OBJECT* object)
{
    if (!object)
        return 0u;
    auto&                       reg = Detail::GetWorldObjectRegistry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    const auto                  it = reg.active.find(object);
    return it != reg.active.end() ? it->second : 0u;
}

OBJECT* LinkedEffectOwner(OBJECT* effect);
OBJECT* LinkedJointTarget(const void* joint);

struct OwnerLease
{
    OBJECT*                 tracked{};
    std::uint64_t           epoch{};
    OwnerStamp              stamp{};
    OBJECT*                 secondaryPtr{};
    OwnerStamp              secondaryStamp{};
    OBJECT*                 ResolveSecondary(OBJECT* primary) const;
    void                    SyncSecondary(OBJECT* primary, bool retargeted);
    static OwnerLease       Capture(OBJECT* owner);
    bool                    SyncAndValidate(OBJECT* owner);
    bool                    Matches(OBJECT* owner) const;
    static const CHARACTER* CharacterFor(const OBJECT* owner);

    bool SyncIdentity(OBJECT* current, std::uint64_t map, OwnerStamp next)
    {
        if (map != epoch)
            return false;
        if (current != tracked)
        {
            if (current && !next.live)
                return false;
            tracked = current;
            stamp   = next;
        }
        if (current == tracked && (!next.live || !stamp.SameIdentity(next)))
            stamp.live = false;
        return Accepts(current, map, next);
    }

    bool Accepts(OBJECT* current, std::uint64_t map, const OwnerStamp& next) const
    {
        if (map != epoch || current != tracked)
            return false;
        if (!current)
            return true;
        if (next.kind == AttachmentKind::Particle || next.kind == AttachmentKind::Joint)
            return false;
        return stamp.live && next.live && stamp.SameIdentity(next);
    }
};
}
