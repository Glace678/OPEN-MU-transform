# Pathfinding

OpenMU uses up to 256 × 256 cells. The low seven bits of a tile are its **entry cost** (zero is blocked); bit seven marks a safe zone. Diagonal and orthogonal entry into the same tile cost the same, and diagonal corner passage retains the original game rules.

The default lower bound is Chebyshev distance on an eight-direction grid, Manhattan on a four-direction grid, with multiplier one. Octile distance with a √2 diagonal cost would overestimate this game's diagonals. A custom non-grid network keeps the zero heuristic by default. Explicit weighted/custom heuristics are supported but need not be admissible.

A monotone route of unit-cost cells proves the lower bound, so only one representative of symmetric open-ground paths is needed. If a step is blocked or weighted, ordinary weighted A* takes over. This is not general JPS: pruning weighted safe-zone terrain using uniform-cost JPS can lose optimal paths. Default queue priorities are immutable, ties prefer greater progress, and search state is reset lazily by generation (one full clear on wrap). Scoped searches still operate inside their configured segment and honour the search budget and maximum-distance ellipse.

`FindPath` keeps the original independently owned, mutable list contract, excluding start and including end; null indicates failure. `FindPathPrefix` instead writes into caller-owned storage, returning the **full** path length (possibly larger than the buffer), zero for start=end, or -1 on failure/cancellation. A monster provides space for the first 16 walking steps; no rented/result buffer survives its lease. Initialized fixed-shape queries can use the span entry point without managed heap allocations. First visits, frontier growth, arbitrary custom networks/queues, or retaining a list are not covered by that claim.

A shared network serializes searches; independent networks in the game pool still run concurrently. Configure a finder before leasing it; do not mutate externally supplied terrain/heuristics/queues while they're in use. `PreCalculation/` is the separate optional precomputed-path format.

The reproducible dense-map comparison and fixtures live under `OpenMU/tests/SpatialPerformance/`.
