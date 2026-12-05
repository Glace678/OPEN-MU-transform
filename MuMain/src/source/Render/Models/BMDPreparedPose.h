#pragma once

#include "BMDPoseMath.h"

class BMD;

namespace Render::Skeletal::Pose
{
struct PreparedPose
{
    const BMD* model;
    Matrix* output;
    const void* skeleton;
    const void* actions;
    unsigned int action;
    unsigned int priorAction;
    float frame;
    float priorFrame;
    float bodyHeight;
    int headBone;
    int boneCount;
    int actionCount;
    float angles[3];
    float headAngles[3];
    Matrix placement;

    [[nodiscard]] bool Matches(const PreparedPose& other) const
    {
        if (!model || !output || model != other.model || output != other.output || skeleton != other.skeleton ||
            actions != other.actions || action != other.action || priorAction != other.priorAction ||
            frame != other.frame || priorFrame != other.priorFrame || bodyHeight != other.bodyHeight ||
            headBone != other.headBone || boneCount != other.boneCount || actionCount != other.actionCount)
            return false;
        for (int axis = 0; axis < 3; ++axis)
            if (angles[axis] != other.angles[axis] || headAngles[axis] != other.headAngles[axis])
                return false;
        return true;
    }
};

// Render consumes only the current character's own scratch. Effects calling
// Animation with a different world placement or pose inputs invalidate reuse;
// worker lanes never bind this pointer.
inline thread_local PreparedPose* activePreparedPose = nullptr;

class UsePreparedPose
{
public:
    explicit UsePreparedPose(PreparedPose& prepared) : m_previous(activePreparedPose)
    {
        activePreparedPose = &prepared;
    }
    ~UsePreparedPose() { activePreparedPose = m_previous; }
    UsePreparedPose(const UsePreparedPose&) = delete;
    UsePreparedPose& operator=(const UsePreparedPose&) = delete;

private:
    PreparedPose* m_previous;
};
}
