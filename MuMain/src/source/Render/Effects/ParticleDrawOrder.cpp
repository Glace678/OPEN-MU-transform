#include "ParticleDrawOrder.h"

#include "Render/Models/ModelConstants.h"
#include "Core/Globals/_TextureIndex.h"

#include <algorithm>

namespace Render::Effects::DrawOrder
{
namespace
{
// Groups one stretch [first, last) of reorderable entries by (textureKey, particleIndex).
//
// In-place std::sort avoids the per-stretch merge buffer heap allocation that
// std::stable_sort performs. Ordering ties by ascending particleIndex preserves slot
// order within each texture group, which matches input order whenever callers populate
// entries from ActiveSlots::Visit (strictly ascending slot indices).
void GroupStretch(Entry* first, Entry* last)
{
    std::sort(first, last, [](const Entry& a, const Entry& b) {
        if (a.textureKey != b.textureKey)
            return a.textureKey < b.textureKey;
        return a.particleIndex < b.particleIndex;
    });
}
}

bool DrawCaseOverridesBlend(int type, int subType)
{
    switch (type)
    {
        case BITMAP_CLUD64:
            return subType == 0 || subType == 5 || subType == 11;
        case BITMAP_SMOKE:
            return subType == 2 || subType == 5 || subType == 12 || subType == 14 || subType == 15 ||
                   subType == 20 || subType == 21 || subType == 29 || subType == 37 || subType == 38 ||
                   subType == 59;
        case BITMAP_TWINTAIL_WATER:
        case BITMAP_SMOKE + 1:
        case BITMAP_SMOKE + 3:
        case BITMAP_SMOKE + 4:
        case BITMAP_ADV_SMOKE + 1:
            return true;
        case BITMAP_FIRE:
        case BITMAP_FIRE + 2:
        case BITMAP_FIRE + 3:
            return subType == 18;
        case BITMAP_LIGHT + 2:
            return subType == 3 || subType == 4 || subType == 6;
        case BITMAP_CLOUD:
            return subType == 7 || subType == 10 || subType == 12 || subType == 14 || subType == 16;
        case BITMAP_SPARK:
            return subType == 10;
        case BITMAP_SMOKELINE2:
            return subType == 3;
        default:
            return false;
    }
}

bool DrawCaseBindsMultipleTextures(int type)
{
    return type == BITMAP_SHINY + 6;
}

void GroupByTexture(Entry* entries, size_t count)
{
    if (entries == nullptr || count < 2)
        return;

    size_t stretchStart = 0;
    for (size_t i = 0; i <= count; i++)
    {
        const bool endOfStretch = (i == count) || !entries[i].reorderable;
        if (!endOfStretch)
            continue;

        // A stretch of one cannot be reordered into anything different.
        if (i - stretchStart >= 2)
        {
            GroupStretch(entries + stretchStart, entries + i);
        }
        stretchStart = i + 1;
    }
}
}
