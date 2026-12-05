// Purpose: frame boundary for the world-item editor overlay cache.
// Caller: RenderObjects refreshes item debug settings before RenderItems.
// The editor is the owner of the underlying options; the cache stores only per-frame snapshots.
// Invariant: these declarations do not exist in a non-editor build.
// Cull radius, when overridden, is in world units.

#pragma once

#ifdef _EDITOR
void RefreshGroundItemEditorSettings();
#endif
