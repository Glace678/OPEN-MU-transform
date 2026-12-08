// Purpose: Private siege map-lifetime state and spatial checks.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Siege map runtime state, models and the active world.
// Invariant: map behavior stays scoped to its owning world.

#pragma once

#include <vector>

namespace battleCastle::detail
{
struct BuildTime
{
    vec3_t m_vPosition{};
    BYTE m_byBuildTime{};
};

struct BattleCastleRuntime
{
    BYTE guardAi = 0;
    bool gatePresent = false;
    bool crownActive = false;
    bool active = false;
    float lifeStonePosition[2]{};
    DWORD lastMusicTime = 0;
    double lastHealingParticle = 0.0;
    double lastStoneFlyEffect = 0.0;
    double lastBattlefieldArrow = 0.0;
    double lastStampRoomArrow = 0.0;
    std::vector<BuildTime> buildTimes;
};

extern BattleCastleRuntime runtime;
inline constexpr BYTE g_byGateLocation[6][2] = {{67, 114}, {93, 114}, {119, 114}, {81, 161}, {107, 161}, {93, 204}};
inline constexpr float g_fGuardStoneLocation[4][2] = {{8200, 13000}, {10700, 13000}, {9400, 18200}, {9400, 22700}};
inline constexpr double HealingParticleInterval = 400.0;
inline constexpr double StoneFlyEffectInterval = 800.0;
inline constexpr double ArrowEffectOnBattlefieldInterval = 2400.0;
inline constexpr double ArrowEffectInStampRoomInterval = 400.0;

enum
{
    GUARD_STOP = 0,
    GUARD_READY,
    GUARD_ATTACK_READY,
    GUARD_ATTACK
};

void ApplyFortificationMesh(OBJECT& object);
bool InArea(float x, float y, vec3_t position, float range);
bool CalcDistanceChrToChr(OBJECT* object, BYTE type, float range);
}
