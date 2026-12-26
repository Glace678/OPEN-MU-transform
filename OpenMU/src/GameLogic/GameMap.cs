// <copyright file="GameMap.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Collections.Concurrent;
using System.Threading;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// The game map which contains instances of players, npcs, drops, and more.
/// </summary>
public class GameMap : IAsyncDisposable
{
    private readonly IDictionary<ushort, ILocateable> _objectsInMap = new ConcurrentDictionary<ushort, ILocateable>();

    private readonly object _registrationsLock = new();

    private readonly List<IDisposable> _registrations = new();

    private readonly BucketAreaOfInterestManager _areaOfInterestManager;

    private readonly IdGenerator _objectIdGenerator;

    private readonly IdGenerator _dropIdGenerator;

    private readonly ExitGate? _safezoneSpawnGate;

    private bool _registrationsDisposed;

    private int _playerCount;

    /// <summary>
    /// Initializes a new instance of the <see cref="GameMap" /> class.
    /// </summary>
    /// <param name="mapDefinition">The map definition.</param>
    /// <param name="itemDropDuration">Duration of the item drop.</param>
    /// <param name="chunkSize">Size of the chunk.</param>
    public GameMap(GameMapDefinition mapDefinition, TimeSpan itemDropDuration, byte chunkSize)
    {
        this.Id = Guid.NewGuid();
        this.Definition = mapDefinition;
        this.ItemDropDuration = itemDropDuration;
        this.Terrain = new GameMapTerrain(this.Definition);

        this._areaOfInterestManager = new BucketAreaOfInterestManager(chunkSize);
        this._objectIdGenerator = new IdGenerator(ViewExtensions.ConstantPlayerId + 1, 0x7FFF);
        this._dropIdGenerator = new IdGenerator(0, ViewExtensions.ConstantPlayerId - 1);

        this._safezoneSpawnGate = this.Definition.GetSafezoneGate(this.Terrain);
    }

    /// <summary>
    /// Occurs when an object was added to the map.
    /// </summary>
    public event AsyncEventHandler<(GameMap Map, ILocateable Object)>? ObjectAdded;

    /// <summary>
    /// Occurs when an object was removed from the map.
    /// </summary>
    public event AsyncEventHandler<(GameMap Map, ILocateable Object)>? ObjectRemoved;

    /// <summary>
    /// Gets the map identifier.
    /// </summary>
    public ushort MapId => this.Definition.Number.ToUnsigned();

    /// <summary>
    /// Gets the terrain of the map.
    /// </summary>
    public GameMapTerrain Terrain { get; }

    /// <summary>
    /// Gets the safe zone spawn gate.
    /// </summary>
    public ExitGate? SafeZoneSpawnGate => this._safezoneSpawnGate;

    /// <summary>
    /// Gets the duration about how long drops are laying on the ground until they are disappearing.
    /// </summary>
    public TimeSpan ItemDropDuration { get; }

    /// <summary>
    /// Gets the definition of the map.
    /// </summary>
    public GameMapDefinition Definition { get; }

    /// <summary>
    /// Gets the unique identifier of this map instance.
    /// </summary>
    public Guid Id { get; }

    /// <summary>Gets the time-sliced AI scheduler for this map instance.</summary>
    internal MapAiScheduler AiScheduler { get; } = new();

    /// <summary>
    /// Gets the object with the specified identifier.
    /// </summary>
    /// <param name="id">The identifier.</param>
    /// <returns>The object with the specified identifier.</returns>
    public ILocateable? GetObject(ushort id)
    {
        this._objectsInMap.TryGetValue(id, out var result);
        return result;
    }

    /// <summary>
    /// Gets the attackables in range of the specified coordinates.
    /// </summary>
    /// <param name="point">The coordinates.</param>
    /// <param name="range">The range.</param>
    /// <returns>The attackables in range of the specified coordinate.</returns>
    public IList<IAttackable> GetAttackablesInRange(Point point, int range)
    {
        return this._areaOfInterestManager.GetInRange(point, range).OfType<IAttackable>().ToList();
    }

    /// <summary>
    /// Gets all non-player characters (e.g. merchants) within the specified range of a point.
    /// </summary>
    /// <param name="point">The coordinates.</param>
    /// <param name="range">The range.</param>
    /// <returns>The non-player characters in range of the specified coordinate.</returns>
    public IList<NonPlayerCharacter> GetNpcsInRange(Point point, int range)
    {
        return this._areaOfInterestManager.GetInRange(point, range).OfType<NonPlayerCharacter>().ToList();
    }

    /// <summary>
    /// Gets all dropped items and money within the specified range of a point.
    /// </summary>
    /// <param name="point">The coordinates.</param>
    /// <param name="range">The range.</param>
    /// <returns>Dropped items and money in range.</returns>
    public IList<ILocateable> GetDropsInRange(Point point, int range)
    {
        return this._areaOfInterestManager.GetInRange(point, range)
            .Where(l => l is DroppedItem or DroppedMoney)
            .ToList();
    }

    /// <summary>
    /// Gets the drop by id.
    /// </summary>
    /// <param name="dropId">The drop identifier.</param>
    /// <returns>The dropped item.</returns>
    public ILocateable? GetDrop(ushort dropId)
    {
        this._objectsInMap.TryGetValue(dropId, out var item);
        return item;
    }

    /// <summary>
    /// Removes the locateable from the map.
    /// </summary>
    /// <param name="locateable">The locateable.</param>
    public async ValueTask RemoveAsync(ILocateable locateable)
    {
        ushort id;
        BucketAreaOfInterestManager.Change change;
        lock (this._areaOfInterestManager.Gate)
        {
            id = locateable.Id;
            if (!this._objectsInMap.Remove(new KeyValuePair<ushort, ILocateable>(id, locateable)))
            {
                return;
            }

            if (locateable is AttackableNpcBase npc)
            {
                npc.CancelRespawn();
            }

            change = this._areaOfInterestManager.Commit(locateable, default, null, remove: true);
            if (locateable is Player)
            {
                Interlocked.Decrement(ref this._playerCount);
            }
        }

        try
        {
            await change.PublishAsync(locateable).ConfigureAwait(false);
        }
        finally
        {
            lock (this._areaOfInterestManager.Gate)
            {
                (locateable is DroppedItem or DroppedMoney ? this._dropIdGenerator : this._objectIdGenerator).GiveBack(id);
                if (locateable is Player player && player.Id == id && (player.CurrentMap is null || player.CurrentMap == this))
                {
                    player.Id = 0;
                }
            }
        }

        foreach (var handler in Delegate.EnumerateInvocationList(this.ObjectRemoved))
        {
            await handler((this, locateable)).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Adds the locateable to the map.
    /// </summary>
    /// <param name="locateable">The locateable object.</param>
    public async ValueTask AddAsync(ILocateable locateable)
    {
        BucketAreaOfInterestManager.Change change;
        lock (this._areaOfInterestManager.Gate)
        {
            if (locateable is NonPlayerCharacter { IsDisposed: true } or NonPlayerCharacter { IsDisposing: true })
            {
                return;
            }

            if (!this._objectsInMap.TryGetValue(locateable.Id, out var existing) || !ReferenceEquals(existing, locateable))
            {
                switch (locateable)
                {
                    case DroppedItem droppedItem:
                        droppedItem.Id = (ushort)this._dropIdGenerator.GenerateId();
                        break;
                    case DroppedMoney droppedMoney:
                        droppedMoney.Id = (ushort)this._dropIdGenerator.GenerateId();
                        break;
                    case Player player:
                        player.Id = (ushort)this._objectIdGenerator.GenerateId();
                        Interlocked.Increment(ref this._playerCount);
                        break;
                    case NonPlayerCharacter npc:
                        npc.Id = (ushort)this._objectIdGenerator.GenerateId();
                        break;
                    case ISupportIdUpdate idUpdate:
                        idUpdate.Id = (ushort)this._objectIdGenerator.GenerateId();
                        break;
                    default:
                        throw new ArgumentException($"Adding an object of type {locateable.GetType()} is not supported.");
                }

                this._objectsInMap.Add(locateable.Id, locateable);
            }

            change = this._areaOfInterestManager.Commit(locateable, locateable.Position, null, remove: false);
        }

        await change.PublishAsync(locateable).ConfigureAwait(false);
        if (change.Next is null)
        {
            return;
        }

        foreach (var handler in Delegate.EnumerateInvocationList(this.ObjectAdded))
        {
            await handler((this, locateable)).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Moves the locatable on the map.
    /// </summary>
    /// <param name="locatable">The monster.</param>
    /// <param name="target">The new coordinates.</param>
    /// <param name="moveLock">The move lock.</param>
    /// <param name="moveType">Type of the move.</param>
    public ValueTask MoveAsync(ILocateable locatable, Point target, AsyncLock moveLock, MoveType moveType)
    {
        return this._areaOfInterestManager.MoveObjectAsync(locatable, target, moveLock, moveType);
    }

    /// <summary>
    /// Initializes a respawn for the specified locateable.
    /// </summary>
    /// <param name="locateable">The locateable.</param>
    public async ValueTask InitRespawnAsync(ILocateable locateable)
    {
        await this._areaOfInterestManager.RemoveObjectAsync(locateable).ConfigureAwait(false);
    }

    /// <summary>
    /// Respawns the specified locateable.
    /// </summary>
    /// <param name="locateable">The locateable.</param>
    public ValueTask RespawnAsync(ILocateable locateable) => this.RespawnIfPresentAsync(locateable, null, default);

    /// <summary>
    /// Clears event NPCs.
    /// </summary>
    public async ValueTask ClearEventSpawnedNpcsAsync()
    {
        var eventMonsters = this._objectsInMap.Values
            .OfType<NonPlayerCharacter>()
            .Where(n => n.SpawnArea.SpawnTrigger is not SpawnTrigger.Automatic)
            .ToList();
        foreach (var monster in eventMonsters)
        {
            await monster.CurrentMap.RemoveAsync(monster).ConfigureAwait(false);
            monster.Dispose();
        }
    }

    /// <summary>
    /// Clears the drops on invalid terrain.
    /// </summary>
    public async ValueTask ClearDropsOnInvalidTerrainAsync()
    {
        var drops = this._objectsInMap.Values
            .OfType<DroppedItem>()
            .Where(d => !this.Terrain.WalkMap[d.Position.X, d.Position.Y])
            .ToList();

        foreach (var drop in drops)
        {
            await drop.DisposeAsync().ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Registers a disposable (e.g. a configuration change registration) to be disposed
    /// when this map is torn down.
    /// </summary>
    /// <param name="disposable">The disposable.</param>
    public void RegisterDisposable(IDisposable disposable)
    {
        var disposeImmediately = false;
        lock (this._registrationsLock)
        {
            if (this._registrationsDisposed)
            {
                disposeImmediately = true;
            }
            else
            {
                this._registrations.Add(disposable);
            }
        }

        if (disposeImmediately)
        {
            disposable.Dispose();
        }
    }

    /// <summary>
    /// Disposes all registrations bound to this map instance.
    /// </summary>
    public void DisposeRegistrations()
    {
        IDisposable[] toDispose;
        lock (this._registrationsLock)
        {
            this._registrationsDisposed = true;
            if (this._registrations.Count == 0)
            {
                return;
            }

            toDispose = this._registrations.ToArray();
            this._registrations.Clear();
        }

        foreach (var registration in toDispose)
        {
            registration.Dispose();
        }
    }

    /// <inheritdoc />
    public async ValueTask DisposeAsync()
    {
        this.DisposeRegistrations();
        await this.AiScheduler.StopAsync().ConfigureAwait(false);

        var npcs = this._objectsInMap.Values.OfType<NonPlayerCharacter>().ToList();
        foreach (var npc in npcs)
        {
            await npc.DisposeAsync().ConfigureAwait(false);
        }

        this.ObjectAdded = null;
        this.ObjectRemoved = null;
    }

    /// <summary>Finds the nearest eligible object in a current spatial snapshot.</summary>
    /// <typeparam name="T">The requested object type.</typeparam>
    /// <param name="p">Search center.</param>
    /// <param name="range">Search distance.</param>
    /// <param name="eligible">Eligibility predicate.</param>
    /// <returns>A matching object, if available.</returns>
    internal T? FindNearest<T>(Point p, int range, Predicate<T> eligible)
        where T : class, ILocateable => this._areaOfInterestManager.FindNearest(p, range, eligible);

    /// <summary>Moves a monster only if the movement generation is current.</summary>
    /// <param name="npc">The moving monster.</param>
    /// <param name="target">The target coordinate.</param>
    /// <param name="moveLock">The movement guard.</param>
    /// <param name="type">The movement type.</param>
    /// <param name="token">The movement lifetime.</param>
    /// <param name="epoch">The expected movement generation.</param>
    /// <returns>The ordered movement notifications.</returns>
    internal ValueTask MoveIfCurrentAsync(Monster npc, Point target, AsyncLock moveLock, MoveType type, CancellationToken token, int epoch) =>
        this._areaOfInterestManager.MoveIfCurrentAsync(npc, target, moveLock, type, token, epoch);

    /// <summary>Publishes an ordered leave/enter pair only for the registered object.</summary>
    /// <param name="locateable">The object to respawn.</param>
    /// <param name="initialize">Optional state initialization.</param>
    /// <param name="token">The respawn lifetime.</param>
    /// <returns>The completion of both committed changes.</returns>
    internal async ValueTask RespawnIfPresentAsync(ILocateable locateable, Action? initialize, CancellationToken token)
    {
        BucketAreaOfInterestManager.Change leave, enter;
        lock (this._areaOfInterestManager.Gate)
        {
            if (token.IsCancellationRequested || !this._objectsInMap.TryGetValue(locateable.Id, out var current)
                || !ReferenceEquals(current, locateable)
                || locateable is NonPlayerCharacter { IsDisposed: true } or NonPlayerCharacter { IsDisposing: true })
            {
                return;
            }

            initialize?.Invoke();
            var position = locateable.Position;
            leave = this._areaOfInterestManager.Commit(locateable, default, null, remove: true);
            enter = leave.Failure is null
                ? this._areaOfInterestManager.Commit(locateable, position, null, remove: false)
                : default;
        }

        await BucketAreaOfInterestManager.Change.PublishPairAsync(leave, enter, locateable).ConfigureAwait(false);
    }
}
