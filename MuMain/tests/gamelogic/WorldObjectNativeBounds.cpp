// Purpose: exercise the actual client BMD and OBJECT bounding-box transformation.
// Entry points: main and CheckBounds.
// Collaborators: WorldObject::TransformBounds and the full native MuClient target.
// Invariant: local and shared palettes preserve gameplay bounds exactly for both translate modes.

#include "stdafx.h"
#include "Engine/Object/WorldObjectVisibility.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Models/ZzzBMD.h"
#include <cstdio>

namespace
{
bool CheckBounds(BMD& model, int index, bool local, bool translate)
{
    OBJECT prop;
    vec34_t privatePalette[1]{};
    prop.EnableBoneMatrix = local;
    prop.BoneTransform = local ? privatePalette : nullptr;
    model.LightEnable = false;
    for (int axis = 0; axis < 3; ++axis)
    {
        prop.Position[axis] = float(index * (axis + 1) - 550);
        prop.BoundingBoxMin[axis] = float(-index % 13 - axis);
        prop.BoundingBoxMax[axis] = float(index % 37 + axis);
        model.BodyOrigin[axis] = prop.Position[axis];
    }
    WorldObject::TransformBounds(model, prop, BoneTransform, translate);
    for (int axis = 0; axis < 3; ++axis)
    {
        const float low = prop.BoundingBoxMin[axis] + prop.Position[axis];
        if (prop.OBB.StartPos[axis] != low)
            return false;
    }
    const float* axes[] = {prop.OBB.XAxis, prop.OBB.YAxis, prop.OBB.ZAxis};
    for (int axis = 0; axis < 3; ++axis)
        for (int k = 0; k < 3; ++k)
        {
            const float span = prop.BoundingBoxMax[axis] - prop.BoundingBoxMin[axis];
            if (axes[axis][k] != (k == axis ? span : 0.0f))
                return false;
        }
    return true;
}
}
int main()
{
    BMD model;
    for (int i = 0; i < 1536; ++i)
    {
        if (!CheckBounds(model, i, i % 2 == 0, i % 3 == 0))
        {
            std::fprintf(stderr, "native bounding-box mismatch: object %d\n", i);
            return 1;
        }
    }
    std::puts("1536 native BMD bounds matched; both palette sources and translate modes exercised");
    return 0;
}
