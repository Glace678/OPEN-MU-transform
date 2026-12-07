// Purpose: Private Kalima map-lifetime state and water ownership.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kalima map hooks, creature models and water state.
// Invariant: map behavior stays scoped to its owning world.

#pragma once

#include <memory>
#include <queue>
#include <unordered_map>
#include "Render/Terrain/CSWaterTerrain.h"
#include "World/GameMaps/GMHellas.h"
#include "World/GameMaps/MapVisualTicks.h"

namespace hellas::detail
{
struct KundunPresentation
{
    World::Maps::MapVisualTicks clock;
    double flashUntilMs = -1.0;
};

struct HellasRuntime
{
    std::unique_ptr<CSWaterTerrain> water;
    std::queue<ObjectDescript> descriptions;
    std::unordered_map<const OBJECT*, World::Maps::MapVisualTicks> warcraftSmoke;
    std::unordered_map<const OBJECT*, KundunPresentation> kundunDeath;
    double lastAmbientSound = 0.0;
    double lastKundunSound = 0.0;
    double lastBigMonster = 0.0;
};


extern HellasRuntime runtime;

void UpdateKundunDeath(OBJECT& object, BMD& model);
bool KundunShudderVisible(const OBJECT& object, double nowMs);
}
