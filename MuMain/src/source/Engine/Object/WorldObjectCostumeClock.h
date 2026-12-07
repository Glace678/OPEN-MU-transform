// Purpose: remember an individual character's last sampled costume animation frame.
// Entry points: FrameCursor::Observe and Reset.
// Collaborators: the fixed-rate costume effects update and the material regression.
// Invariant: drawing, slot reuse or a different actor never advances an old costume.

#pragma once

#include <cstdint>

namespace WorldObject
{
class FrameCursor
{
public:
    int Observe(int owner, int motion, int current, int world, int scene, std::uint64_t epoch)
    {
        const bool same = active && owner == lastOwner && motion == lastMotion && world == lastWorld
            && scene == lastScene && epoch == lastEpoch;
        const int prior = same ? lastFrame : current;
        lastOwner = owner;
        lastMotion = motion;
        lastWorld = world;
        lastScene = scene;
        lastEpoch = epoch;
        lastFrame = current;
        active = true;
        return prior;
    }
    void Reset() { active = false; }

private:
    bool active{};
    int lastOwner{}, lastMotion{}, lastWorld{}, lastScene{}, lastFrame{};
    std::uint64_t lastEpoch{};
};
}
