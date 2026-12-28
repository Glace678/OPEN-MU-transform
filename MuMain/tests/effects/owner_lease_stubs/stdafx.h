// Purpose: Provide a minimal client preamble for standalone OwnerLease production tests.
// Entry points: Compilation of production Render/Effects/OwnerLease.cpp.
// Collaborators: Minimal OBJECT, PARTICLE, JOINT, and engine stubs under owner_lease_stubs.
// Invariant: No platform, UI, or rendering runtime dependencies are pulled into this fixture.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>

using BYTE   = std::uint8_t;
using WORD   = std::uint16_t;
using BOOL   = int;
using vec3_t = float[3];

inline void VectorCopy(const vec3_t src, vec3_t dst)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

class OBJECT
{
public:
    bool    Live{};
    OBJECT* Owner{};
};

struct PARTICLE
{
    bool Live{};
};

struct JOINT
{
    bool Live{};
};
