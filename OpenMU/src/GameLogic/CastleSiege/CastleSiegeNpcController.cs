// <copyright file="CastleSiegeNpcController.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.CastleSiege;

using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.CastleSiege.Intelligence;
using MUnique.OpenMU.GameLogic.CastleSiege.NPC;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.CastleSiege;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Creates and synchronizes the configured Castle Siege NPCs.
/// </summary>
public sealed partial class CastleSiegeNpcController
{
    private readonly CastleSiegeContext _context;
    private readonly object _gateTerrainLock = new();
    private readonly object _runtimeLock = new();
    private readonly Dictionary<Point, (bool WasWalkable, int ReferenceCount)> _gateTerrain = new();

    /// <summary>
    /// Initializes a new instance of the <see cref="CastleSiegeNpcController"/> class.
    /// </summary>
    /// <param name="context">The Castle Siege context.</param>
    public CastleSiegeNpcController(CastleSiegeContext context)
    {
        this._context = context;
    }

    /// <summary>
    /// Spawns persistent structures and static interactive NPCs for the Ready phase.
    /// Siege machines are intentionally excluded.
    /// </summary>
    /// <returns>A task that represents the asynchronous preparation.</returns>
    public async ValueTask PrepareAsync()
    {
        foreach (var definition in this._context.Configuration.NpcDefinitions
                     .Where(definition => !IsMachine(definition)))
        {
            var runtime = this.GetOrCreateRuntime(definition);
            if (runtime.Definition.IsPersistedToDatabase
                && runtime.PersistedState is { CurrentHp: <= 0 })
            {
                runtime.IsAlive = false;
                continue;
            }

            await this.EnsureSpawnedAsync(runtime).ConfigureAwait(false);
        }

        this.AssociateLevers();
    }

    /// <summary>
    /// Spawns the non-persistent siege machines at battle start.
    /// </summary>
    /// <returns>A task that represents the asynchronous spawn operation.</returns>
    public async ValueTask SpawnMachinesAsync()
    {
        foreach (var definition in this._context.Configuration.NpcDefinitions.Where(IsMachine))
        {
            var runtime = this.GetOrCreateRuntime(definition);
            await this.EnsureSpawnedAsync(runtime).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Closes every alive Castle Siege gate.
    /// </summary>
    /// <returns>A task that represents the asynchronous close operation.</returns>
    public async ValueTask CloseGatesAsync()
    {
        foreach (var gate in this.GetRuntimeSnapshot()
                     .Select(runtime => runtime.SpawnedInstance)
                     .OfType<CastleSiegeGate>())
        {
            await gate.CloseAsync().ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Synchronizes persisted HP and alive flags with spawned NPC objects.
    /// </summary>
    public void SynchronizeNpcStates()
    {
        foreach (var runtime in this.GetRuntimeSnapshot())
        {
            if (runtime.SpawnedInstance is CastleSiegeAttackableNpc attackable)
            {
                runtime.IsAlive = attackable.IsAlive;
                if (runtime.PersistedState is { } state)
                {
                    state.CurrentHp = attackable.Health;
                }
            }
            else if (runtime.Definition.IsPersistedToDatabase)
            {
                runtime.IsAlive = runtime.PersistedState is { CurrentHp: > 0 };
            }
            else
            {
                runtime.IsAlive = runtime.SpawnedInstance is not null;
            }
        }
    }

    /// <summary>
    /// Gets an attackable NPC runtime by its packet identity.
    /// </summary>
    /// <param name="monsterNumber">The monster number.</param>
    /// <param name="npcIndex">The spawned object or configured instance identifier.</param>
    /// <returns>The matching runtime, or <see langword="null"/>.</returns>
    public CastleSiegeNpcRuntime? FindDefenseStructure(uint monsterNumber, uint npcIndex)
    {
        // Management packets use the configured instance id, while the gate interface returns the live map object id.
        return this.GetRuntimeSnapshot().FirstOrDefault(runtime =>
            runtime.Definition.MonsterDefinition?.Number == monsterNumber
            && (runtime.Definition.InstanceId == npcIndex || runtime.SpawnedInstance?.Id == npcIndex));
    }

    /// <summary>
    /// Gets an immutable management snapshot of one defense-structure type.
    /// </summary>
    /// <param name="monsterNumber">The gate or Guardian Statue monster number.</param>
    /// <returns>The configured defense structures in management-index order.</returns>
    public async ValueTask<IReadOnlyList<CastleSiegeNpcInfo>> GetDefenseStructureSnapshotAsync(short monsterNumber)
    {
        await this._context.ExecutionLock.WaitAsync().ConfigureAwait(false);
        try
        {
            return this.GetDefenseStructures(monsterNumber)
                .Select(this.CreateInfo)
                .ToList();
        }
        finally
        {
            this._context.ExecutionLock.Release();
        }
    }

    /// <summary>
    /// Gets the configured maximum health of a defense structure at its persisted life level.
    /// </summary>
    /// <param name="runtime">The defense-structure runtime.</param>
    /// <returns>The configured maximum health, or 0 when no matching level exists.</returns>
    public int GetMaximumHealth(CastleSiegeNpcRuntime runtime)
    {
        var monsterNumber = runtime.Definition.MonsterDefinition?.Number ?? 0;
        var lifeLevel = runtime.PersistedState?.LifeLevel ?? byte.MaxValue;
        return this._context.Configuration.GetUpgrades(monsterNumber, CastleSiegeUpgradeType.Life)?.GetValue(lifeLevel) ?? 0;
    }

    /// <summary>
    /// Gets a gate by its spawned object or configured instance identifier.
    /// </summary>
    /// <param name="gateId">The gate identifier.</param>
    /// <returns>The matching gate, or <see langword="null"/>.</returns>
    public CastleSiegeGate? FindGate(ushort gateId)
    {
        return this.GetRuntimeSnapshot()
            .Where(runtime => runtime.Definition.MonsterDefinition?.Number == CastleSiegeGate.MonsterNumber)
            .Where(runtime => runtime.Definition.InstanceId == gateId || runtime.SpawnedInstance?.Id == gateId)
            .Select(runtime => runtime.SpawnedInstance)
            .OfType<CastleSiegeGate>()
            .FirstOrDefault();
    }

    /// <summary>
    /// Spawns a re-purchased defense structure.
    /// </summary>
    /// <param name="runtime">The structure runtime.</param>
    /// <returns>A task that represents the asynchronous respawn operation.</returns>
    public ValueTask RespawnAsync(CastleSiegeNpcRuntime runtime)
    {
        return this.EnsureSpawnedAsync(runtime);
    }

    /// <summary>
    /// Despawns all battle-only siege machines.
    /// </summary>
    /// <returns>A task that represents the asynchronous despawn operation.</returns>
    public async ValueTask DespawnMachinesAsync()
    {
        foreach (var runtime in this.GetRuntimeSnapshot().Where(runtime => IsMachine(runtime.Definition)))
        {
            await DespawnAsync(runtime).ConfigureAwait(false);
            this.RemoveRuntime(runtime);
        }
    }

    /// <summary>
    /// Despawns all Castle Siege-owned NPC objects.
    /// </summary>
    /// <returns>A task that represents the asynchronous despawn operation.</returns>
    public async ValueTask DespawnAllAsync()
    {
        foreach (var runtime in this.GetRuntimeSnapshot())
        {
            await DespawnAsync(runtime).ConfigureAwait(false);
        }

        lock (this._runtimeLock)
        {
            this._context.ActiveNpcs.RemoveAll(runtime => !runtime.Definition.IsPersistedToDatabase);
        }
    }

    /// <summary>
    /// Applies a reference-counted terrain block for one gate area.
    /// </summary>
    /// <param name="map">The Castle Siege map.</param>
    /// <param name="area">The gate terrain area.</param>
    internal void BlockGateTerrain(
        GameMap map,
        (byte StartX, byte StartY, byte EndX, byte EndY) area)
    {
        lock (this._gateTerrainLock)
        {
            for (int x = area.StartX; x <= area.EndX; x++)
            {
                for (int y = area.StartY; y <= area.EndY; y++)
                {
                    var bx = (byte)x;
                    var by = (byte)y;
                    var point = new Point(bx, by);
                    if (this._gateTerrain.TryGetValue(point, out var state))
                    {
                        this._gateTerrain[point] = (state.WasWalkable, state.ReferenceCount + 1);
                    }
                    else
                    {
                        this._gateTerrain[point] = (map.Terrain.WalkMap[bx, by], 1);
                    }

                    map.Terrain.WalkMap[bx, by] = false;
                    map.Terrain.UpdateAiGridValue(bx, by);
                }
            }
        }
    }

    /// <summary>
    /// Releases one gate's terrain block and returns tiles which must remain blocked.
    /// </summary>
    /// <param name="map">The Castle Siege map.</param>
    /// <param name="area">The gate terrain area.</param>
    /// <returns>Tiles which were originally blocked or are still covered by another closed gate.</returns>
    internal IReadOnlyCollection<(byte StartX, byte StartY, byte EndX, byte EndY)> ReleaseGateTerrain(
        GameMap map,
        (byte StartX, byte StartY, byte EndX, byte EndY) area)
    {
        var blockedAreas = new List<(byte StartX, byte StartY, byte EndX, byte EndY)>();
        lock (this._gateTerrainLock)
        {
            for (int x = area.StartX; x <= area.EndX; x++)
            {
                for (int y = area.StartY; y <= area.EndY; y++)
                {
                    var bx = (byte)x;
                    var by = (byte)y;
                    var point = new Point(bx, by);
                    if (!this._gateTerrain.Remove(point, out var state))
                    {
                        continue;
                    }

                    if (state.ReferenceCount > 1)
                    {
                        this._gateTerrain[point] = (state.WasWalkable, state.ReferenceCount - 1);
                        map.Terrain.WalkMap[bx, by] = false;
                    }
                    else
                    {
                        map.Terrain.WalkMap[bx, by] = state.WasWalkable;
                    }

                    map.Terrain.UpdateAiGridValue(bx, by);
                    if (!map.Terrain.WalkMap[bx, by])
                    {
                        blockedAreas.Add((bx, by, bx, by));
                    }
                }
            }
        }

        return blockedAreas;
    }

    /// <summary>
    /// Initializes the persistent defense-structure runtimes after the siege data has been loaded.
    /// </summary>
    internal void InitializePersistentStructures()
    {
        foreach (var definition in this._context.Configuration.NpcDefinitions
                     .Where(definition => definition.IsPersistedToDatabase))
        {
            this.GetOrCreateRuntime(definition);
        }
    }

    /// <summary>
    /// Sends the current state of all Castle Siege structures which affect a player's client.
    /// </summary>
    /// <param name="player">The player entering the Castle Siege map.</param>
    /// <returns>A task that represents the asynchronous synchronization.</returns>
    internal async ValueTask SynchronizePlayerAsync(Player player)
    {
        foreach (var gate in this.GetRuntimeSnapshot()
                     .Select(runtime => runtime.SpawnedInstance)
                     .OfType<CastleSiegeGate>())
        {
            await gate.SynchronizeStateAsync(player).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Gets a stable snapshot of the active Castle Siege NPC runtimes.
    /// </summary>
    /// <returns>The runtime snapshot.</returns>
    internal IReadOnlyList<CastleSiegeNpcRuntime> GetRuntimeSnapshot()
    {
        lock (this._runtimeLock)
        {
            return this._context.ActiveNpcs.ToArray();
        }
    }

    private static bool IsMachine(CastleSiegeNpcDefinition definition)
    {
        var monsterNumber = definition.MonsterDefinition?.Number;
        return monsterNumber == CastleSiegeMachine.AttackMonsterNumber
               || monsterNumber == CastleSiegeMachine.DefenseMonsterNumber;
    }

    private List<CastleSiegeNpcRuntime> GetDefenseStructures(short monsterNumber)
    {
        if (monsterNumber != CastleSiegeGate.MonsterNumber
            && monsterNumber != CastleSiegeStatue.MonsterNumber)
        {
            return [];
        }

        return this.GetRuntimeSnapshot()
            .Where(runtime => runtime.Definition.IsPersistedToDatabase
                              && runtime.Definition.MonsterDefinition?.Number == monsterNumber)
            .OrderBy(runtime => runtime.Definition.InstanceId)
            .ToList();
    }

    private CastleSiegeNpcInfo CreateInfo(CastleSiegeNpcRuntime runtime)
    {
        var state = runtime.PersistedState;
        var attackable = runtime.SpawnedInstance as CastleSiegeAttackableNpc;
        return new CastleSiegeNpcInfo(
            (uint)(runtime.Definition.MonsterDefinition?.Number ?? 0),
            runtime.Definition.InstanceId,
            state?.DefenseLevel ?? 0,
            state?.RegenLevel ?? 0,
            attackable?.MaximumHealth ?? this.GetMaximumHealth(runtime),
            attackable?.Health ?? state?.CurrentHp ?? 0,
            runtime.Definition.SpawnX,
            runtime.Definition.SpawnY,
            runtime.IsAlive);
    }

}
