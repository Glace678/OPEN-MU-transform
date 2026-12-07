// <copyright file="CastleSiegeNpcController.Spawning.cs" company="MUnique">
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

// Spawning operations for one runtime; lifecycle and persistence ownership stay with the context.
public sealed partial class CastleSiegeNpcController
{
    private static async ValueTask RemoveConfiguredDuplicateAsync(GameMap map, CastleSiegeNpcRuntime runtime)
    {
        var position = new Point(
            runtime.Definition.SpawnX,
            runtime.Definition.SpawnY);
        var duplicates = map.GetNpcsInRange(position, 1)
            .Where(npc => npc is not ICastleSiegeNpc
                          && npc.Definition.Number == runtime.Definition.MonsterDefinition?.Number
                          && npc.Position == position)
            .ToList();
        foreach (var duplicate in duplicates)
        {
            await map.RemoveAsync(duplicate).ConfigureAwait(false);
            duplicate.Dispose();
        }
    }

    private static async ValueTask DespawnAsync(CastleSiegeNpcRuntime runtime)
    {
        if (runtime.SpawnedInstance is CastleSiegeGate gate)
        {
            await gate.OpenAsync().ConfigureAwait(false);
        }

        if (runtime.SpawnedInstance is NonPlayerCharacter npc)
        {
            await npc.CurrentMap.RemoveAsync(npc).ConfigureAwait(false);
            npc.Dispose();
        }

        runtime.SpawnedInstance = null;
        runtime.IsAlive = runtime.PersistedState is { CurrentHp: > 0 };
    }

    private CastleSiegeNpcRuntime GetOrCreateRuntime(CastleSiegeNpcDefinition definition)
    {
        lock (this._runtimeLock)
        {
            var runtime = this._context.ActiveNpcs.FirstOrDefault(candidate =>
                candidate.Definition.MonsterDefinition?.Number == definition.MonsterDefinition?.Number
                && candidate.Definition.InstanceId == definition.InstanceId);
            if (runtime is not null)
            {
                return runtime;
            }

            CastleSiegeNpcState? state = null;
            if (definition.IsPersistedToDatabase)
            {
                var monsterNumber = definition.MonsterDefinition?.Number
                    ?? throw Error.NotInitializedProperty(definition, nameof(definition.MonsterDefinition));
                state = this._context.SiegeData.NpcStates.FirstOrDefault(candidate =>
                    candidate.MonsterNumber == monsterNumber
                    && candidate.InstanceId == definition.InstanceId);
                if (state is null)
                {
                    state = new CastleSiegeNpcState
                    {
                        MonsterNumber = monsterNumber,
                        InstanceId = definition.InstanceId,
                        CurrentHp = this.GetInitialHealth(monsterNumber),
                    };
                    // A missing row stays transient until SaveNpcStates creates the provider-specific entity.
                }
            }

            runtime = new CastleSiegeNpcRuntime
            {
                Definition = definition,
                PersistedState = state,
                IsAlive = state?.CurrentHp > 0 || !definition.IsPersistedToDatabase,
            };
            this._context.ActiveNpcs.Add(runtime);
            return runtime;
        }
    }

    private int GetInitialHealth(short monsterNumber)
    {
        if (monsterNumber != CastleSiegeGate.MonsterNumber
            && monsterNumber != CastleSiegeStatue.MonsterNumber)
        {
            throw new ArgumentOutOfRangeException(nameof(monsterNumber), monsterNumber,
                "Not a persistent Castle Siege structure.");
        }

        return this._context.Configuration.GetUpgrades(monsterNumber, CastleSiegeUpgradeType.Life)?.GetValue(0)
               ?? throw new InvalidOperationException(
                    $"Initial health for Castle Siege NPC {monsterNumber} is not configured.");
    }

    private async ValueTask EnsureSpawnedAsync(CastleSiegeNpcRuntime runtime)
    {
        if (runtime.SpawnedInstance is { })
        {
            runtime.IsAlive = true;
            return;
        }

        var mapNumber = this._context.Configuration.CastleSiegeMapDefinition?.Number
                        ?? throw Error.NotInitializedProperty(this._context.Configuration,
                            nameof(this._context.Configuration.CastleSiegeMapDefinition));
        var map = await this._context.GameContext.GetMapAsync(checked((ushort)mapNumber)).ConfigureAwait(false)
                  ?? throw new InvalidOperationException(
                    $"Castle Siege map {mapNumber} is not hosted by this game context.");
        var definition = runtime.Definition;
        var monsterDefinition = definition.MonsterDefinition
            ?? throw Error.NotInitializedProperty(definition, nameof(definition.MonsterDefinition));
        var spawnArea = new MonsterSpawnArea
        {
            MonsterDefinition = monsterDefinition,
            GameMap = map.Definition,
            X1 = definition.SpawnX,
            X2 = definition.SpawnX,
            Y1 = definition.SpawnY,
            Y2 = definition.SpawnY,
            Direction = definition.Direction,
            Quantity = 1,
            SpawnTrigger = SpawnTrigger.ManuallyForEvent,
        };

        await RemoveConfiguredDuplicateAsync(map, runtime).ConfigureAwait(false);
        var npc = this.CreateNpc(spawnArea, map, runtime);
        var addedToMap = false;
        try
        {
            npc.Initialize();
            await map.AddAsync(npc).ConfigureAwait(false);
            addedToMap = true;
            npc.OnSpawn();
            runtime.SpawnedInstance = npc;
            runtime.IsAlive = true;
        }
        catch
        {
            if (addedToMap)
            {
                try
                {
                    await map.RemoveAsync(npc).ConfigureAwait(false);
                }
                catch
                {
                    // Best-effort map cleanup before disposing failed spawn.
                }
            }

            npc.Dispose();
            throw;
        }
    }

    private NonPlayerCharacter CreateNpc(
        MonsterSpawnArea spawnArea,
        GameMap map,
        CastleSiegeNpcRuntime runtime)
    {
        var definition = spawnArea.MonsterDefinition!;
        return definition.Number switch
        {
            var number when number == CastleSiegeGate.MonsterNumber => new CastleSiegeGate(
                spawnArea,
                definition,
                map,
                this._context,
                runtime,
                new CastleSiegeGateIntelligence(),
                this._context.GameContext.DropGenerator,
                this._context.GameContext.PlugInManager),
            var number when number == CastleSiegeStatue.MonsterNumber => new CastleSiegeStatue(
                spawnArea,
                definition,
                map,
                this._context,
                runtime,
                new CastleSiegeStatueIntelligence(this._context.Clock),
                this._context.GameContext.DropGenerator,
                this._context.GameContext.PlugInManager),
            var number when number == CastleSiegeCrown.MonsterNumber => new CastleSiegeCrown(
                spawnArea,
                definition,
                map,
                runtime,
                new CastleSiegeCrownIntelligence(this._context)),
            var number when number == CastleSiegeSwitch.FirstMonsterNumber => new CastleSiegeSwitch(
                spawnArea,
                definition,
                map,
                runtime,
                new CastleSiegeSwitchIntelligence(this._context),
                0),
            var number when number == CastleSiegeSwitch.SecondMonsterNumber => new CastleSiegeSwitch(
                spawnArea,
                definition,
                map,
                runtime,
                new CastleSiegeSwitchIntelligence(this._context),
                1),
            var number when number == CastleSiegeLever.MonsterNumber => new CastleSiegeLever(
                spawnArea,
                definition,
                map,
                this._context,
                runtime,
                new CastleSiegeLeverIntelligence()),
            var number when number == CastleSiegeMachine.AttackMonsterNumber
                            || number == CastleSiegeMachine.DefenseMonsterNumber => new CastleSiegeMachine(
                spawnArea,
                definition,
                map,
                runtime,
                new CastleSiegeMachineIntelligence()),
            _ => throw new NotSupportedException($"Castle Siege NPC {definition.Number} is not supported."),
        };
    }

    private void AssociateLevers()
    {
        var runtimes = this.GetRuntimeSnapshot();
        var gatesByInstance = runtimes
            .Where(runtime => runtime.Definition.MonsterDefinition?.Number == CastleSiegeGate.MonsterNumber)
            .Where(runtime => runtime.SpawnedInstance is CastleSiegeGate)
            .ToDictionary(runtime => runtime.Definition.InstanceId,
                runtime => (CastleSiegeGate)runtime.SpawnedInstance!);
        foreach (var runtime in runtimes
                     .Where(runtime => runtime.SpawnedInstance is CastleSiegeLever))
        {
            ((CastleSiegeLever)runtime.SpawnedInstance!).Gate =
                gatesByInstance.GetValueOrDefault(runtime.Definition.InstanceId);
        }
    }

    private void RemoveRuntime(CastleSiegeNpcRuntime runtime)
    {
        lock (this._runtimeLock)
        {
            this._context.ActiveNpcs.Remove(runtime);
        }
    }
}
