// <copyright file="PlayerSummon.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// The summoned monster of a <see cref="Player"/>, which fights for it until it dies.
/// </summary>
internal sealed class PlayerSummon
{
    private readonly Player _player;

    /// <summary>
    /// Initializes a new instance of the <see cref="PlayerSummon"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public PlayerSummon(Player player)
    {
        this._player = player;
    }

    /// <summary>
    /// Gets the summoned monster and its intelligence, if a summon exists.
    /// </summary>
    public (Monster Monster, INpcIntelligence Intelligence)? Current { get; private set; }

    /// <summary>
    /// Gets the summoned monster, if it exists and is alive.
    /// </summary>
    public Monster? AliveMonster => this.Current?.Monster is { IsAlive: true } monster ? monster : null;

    /// <summary>
    /// Creates a summoned monster for the player.
    /// </summary>
    /// <param name="definition">The definition.</param>
    public ValueTask CreateAsync(MonsterDefinition definition)
        => this._player.RunSerializedMapTransitionAsync(() => this.CreateCoreAsync(definition));

    /// <summary>
    /// Notifies this instance that the summoned monster died.
    /// </summary>
    public void OnDied()
    {
        this.Current = null;
    }

    /// <summary>
    /// Removes the summon from its map and disposes it.
    /// </summary>
    public ValueTask RemoveAsync()
        => this._player.RunSerializedMapTransitionAsync(() => this.RemoveCoreAsync());

    /// <summary>
    /// Removes the summon from the specified map, but keeps it, so that it can be added again
    /// after the player entered its new map.
    /// </summary>
    /// <param name="map">The map from which the summon is removed.</param>
    public async ValueTask RemoveFromMapAsync(GameMap map)
    {
        if (this.Current is { Monster: { IsAlive: true } summon, Intelligence: var intelligence })
        {
            await map.RemoveAsync(summon).ConfigureAwait(false);
            await PauseIntelligenceAsync(intelligence).ConfigureAwait(false);
        }
    }

    private static Task PauseIntelligenceAsync(INpcIntelligence intelligence)
    {
        if (intelligence is BasicMonsterIntelligence basicIntelligence)
        {
            return basicIntelligence.PauseAsync();
        }

        intelligence.Pause();
        return Task.CompletedTask;
    }

    /// <summary>
    /// Adds the summon to the specified map, after the player entered it.
    /// </summary>
    /// <param name="map">The map to which the summon is added.</param>
    public async ValueTask AddToMapAsync(GameMap map)
    {
        if (this.AliveMonster is { } summon)
        {
            summon.CurrentMap = map;
            await map.AddAsync(summon).ConfigureAwait(false);
            summon.OnSpawn();
        }
    }

    /// <summary>
    /// Moves the summon to the specified gate, when the player is placed there.
    /// </summary>
    /// <param name="gate">The gate.</param>
    public void PlaceAtGate(ExitGate gate)
    {
        if (this.AliveMonster is { } summon)
        {
            summon.Position = gate.GetRandomPoint();
            summon.Rotation = gate.Direction;
        }
    }

    /// <summary>
    /// Registers a hit of the specified attacker at the summon's intelligence, so that it
    /// can defend its owner.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    public void RegisterHit(IAttacker attacker)
    {
        this.Current?.Intelligence.RegisterHit(attacker);
    }

    private async ValueTask CreateCoreAsync(MonsterDefinition definition)
    {
        if (this._player.CurrentMap is not { } gameMap
            || this._player.SelectedCharacter is null
            || this._player.PlayerState.CurrentState.IsDisconnectedOrFinished()
            || this._player.IsDisposing
            || this._player.IsDisposed)
        {
            return;
        }

        if (this.Current is not null)
        {
            await this.RemoveCoreAsync().ConfigureAwait(false);
        }

        var area = new MonsterSpawnArea
        {
            GameMap = gameMap.Definition,
            MonsterDefinition = definition,
            SpawnTrigger = SpawnTrigger.OnceAtEventStart,
            Quantity = 1,
            X1 = (byte)Math.Max(this._player.Position.X - 3, byte.MinValue),
            X2 = (byte)Math.Min(this._player.Position.X + 3, byte.MaxValue),
            Y1 = (byte)Math.Max(this._player.Position.Y - 3, byte.MinValue),
            Y2 = (byte)Math.Min(this._player.Position.Y + 3, byte.MaxValue),
        };
        var intelligence = new SummonedMonsterIntelligence(this._player);
        var monster = new Monster(
            area,
            definition,
            gameMap,
            NullDropGenerator.Instance,
            intelligence,
            this._player.GameContext.PlugInManager,
            this._player.GameContext.PathFinderPool);
        area.MaximumHealthOverride = (int)monster.Attributes[Stats.MaximumHealth];
        area.MaximumHealthOverride += (int)(monster.Attributes[Stats.MaximumHealth]
            * this._player.Attributes?[Stats.SummonedMonsterHealthIncrease] ?? 0);
        if (SoloTides.IsEnabled(this._player.GameContext.Configuration))
        {
            var ownerLevel = Math.Clamp(this._player.Attributes?[Stats.Level] ?? 1, 1, 400);
            var maximumHealth = (int)Math.Round(55 + (3.0 * ownerLevel));
            area.MaximumHealthOverride = Math.Clamp(area.MaximumHealthOverride.GetValueOrDefault(), 1, maximumHealth);
        }

        try
        {
            this.Current = (monster, intelligence);
            monster.Initialize();
            await gameMap.AddAsync(monster).ConfigureAwait(false);
            monster.OnSpawn();
        }
        catch
        {
            if (this.Current is { } current && ReferenceEquals(current.Monster, monster))
            {
                this.Current = null;
            }

            await gameMap.RemoveAsync(monster).ConfigureAwait(false);
            monster.Dispose();
            throw;
        }
    }

    private async ValueTask RemoveCoreAsync()
    {
        if (this.Current is not { } summon)
        {
            return;
        }

        this.Current = null;
        try
        {
            await summon.Monster.CurrentMap.RemoveAsync(summon.Monster).ConfigureAwait(false);
        }
        finally
        {
            summon.Monster.Dispose();
        }
    }
}
