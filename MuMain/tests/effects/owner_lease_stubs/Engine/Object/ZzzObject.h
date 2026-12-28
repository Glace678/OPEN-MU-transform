// Purpose: Project only the fixed world-pool arrays inspected by Render::Effects::OwnerLease.
// Entry points: ITEM_t and synthetic Items, Boids, Mounts, and Fishs arrays.
// Collaborators: Production Render/Effects/OwnerLease.cpp and WorldInstanceStamps.h.
// Invariant: World-pool capacities remain small and deterministic for headless native tests.
#pragma once

struct ITEM_t
{
    OBJECT Object{};
};

inline constexpr int MAX_ITEMS  = 8;
inline constexpr int MAX_BOIDS  = 8;
inline constexpr int MAX_MOUNTS = 8;
inline constexpr int MAX_FISHS  = 8;

extern ITEM_t Items[MAX_ITEMS];
extern OBJECT Boids[MAX_BOIDS];
extern OBJECT Mounts[MAX_MOUNTS];
extern OBJECT Fishs[MAX_FISHS];
