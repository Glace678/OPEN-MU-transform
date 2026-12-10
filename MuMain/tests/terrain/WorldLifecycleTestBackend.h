// Purpose: define deterministic file/GPU boundaries for production map lifecycle contracts.
// Entry points: world lifecycle tests, not an alternate texture ownership implementation.
// Invariant: CGlobalBitmap remains the only reference counter and bitmap decoder.
#pragma once

#include <string>
#include <vector>

namespace World::Maps::TestBackend
{
extern std::vector<std::wstring> bitmapLoads;
extern std::vector<std::wstring> terrainLoads;
extern bool failFirstLeaf;
void Reset();
}
