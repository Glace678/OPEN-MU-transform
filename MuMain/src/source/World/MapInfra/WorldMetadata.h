// Purpose: resolve world family and shared map data identifiers.
// Entry points: AssetWorldNumber.
// Collaborators: CMapManager capability queries and the asset pipeline.
// Invariant: legacy family aliases keep their data.
#pragma once

class CMapManager;

namespace World::Maps
{
int AssetWorldNumber(CMapManager& manager, int requestedMap);
}
