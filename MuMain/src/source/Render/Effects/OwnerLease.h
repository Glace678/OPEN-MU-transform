#pragma once
#include <cstdint>

class OBJECT;
class CHARACTER;
namespace Render::Effects
{
// Non-owning identity watch. Only managed slots with a proven lifetime are
// dereferenced through this object; arbitrary legacy OBJECT* pointers are not.
struct OwnerLease
{
    OBJECT* atBirth{};
    const bool* live{};
    const std::uint64_t* generation{};
    std::uint64_t saved{};
    CHARACTER* roster{};
    int index{-1}, key{};
    bool requireLive{};

    static OwnerLease Capture(OBJECT* owner);
    bool Matches(OBJECT* current) const;
};
}
