// <copyright file="Player.WorldView.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 玩家对地图对象和区域桶的观察接口。
// 入口：AddObserverAsync、NewLocateablesInScopeAsync。
// 协作：共享 Player.cs 持有的状态和依赖。
// 观察者集合的访问依赖 Player 上的读写锁。

namespace MUnique.OpenMU.GameLogic;

using System;
using System.Globalization;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.GameLogic.Views.Duel;
using MUnique.OpenMU.GameLogic.Views.Guild;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.MuHelper;
using MUnique.OpenMU.GameLogic.Views.Quest;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

public partial class Player
{
    /// <summary>
    /// Gets a value indicating whether this instance is invisible to other players.
    /// </summary>
    public bool IsInvisible => this.Attributes?[Stats.IsInvisible] > 0;

    /// <inheritdoc cref="IWorldObserver"/>
    public ICustomPlugInContainer<IViewPlugIn> ViewPlugIns => this._viewPlugIns ??= this.CreateViewPlugInContainer();

    /// <inheritdoc/>
    public IList<Bucket<ILocateable>> ObservingBuckets => this._observerToWorldViewAdapter.ObservingBuckets;

    /// <inheritdoc/>
    public int InfoRange => this.GameContext.Configuration.InfoRange;

    /// <inheritdoc/>
    public Bucket<ILocateable>? NewBucket { get; set; }

    /// <inheritdoc/>
    public Bucket<ILocateable>? OldBucket { get; set; }

    /// <inheritdoc/>
    public async ValueTask AddObserverAsync(IWorldObserver observer)
    {
        if (this.IsInvisible && observer != this)
        {
            return;
        }

        using var l = await this.ObserverLock.WriterLockAsync();
        if (!this.Observers.Add(observer))
        {
            return;
        }

        Volatile.Write(ref this._observerSnapshot, null);
        if (this.Party is not null
            && observer is Player observingPlayer
            && observingPlayer.Party == this.Party
            && observingPlayer.Attributes is { } attributes)
        {
            attributes[Stats.NearbyPartyMemberCount]++;
        }
    }

    /// <inheritdoc/>
    public async ValueTask RemoveObserverAsync(IWorldObserver observer)
    {
        using var l = await this.ObserverLock.WriterLockAsync();
        if (!this.Observers.Remove(observer))
        {
            return;
        }

        Volatile.Write(ref this._observerSnapshot, this.Observers.Count == 0 ? Array.Empty<IWorldObserver>() : null);
        if (this.Party is not null
            && observer is Player observingPlayer
            && observingPlayer.Party == this.Party
            && observingPlayer.Attributes is { } attributes)
        {
            attributes[Stats.NearbyPartyMemberCount]--;
        }
    }

    /// <summary>
    /// Gets a cached immutable snapshot of the current observers.
    /// </summary>
    /// <returns>The cached observer snapshot.</returns>
    internal ValueTask<IWorldObserver[]> GetObserversAsync()
    {
        if (Volatile.Read(ref this._observerSnapshot) is { } cached)
        {
            return new ValueTask<IWorldObserver[]>(cached);
        }

        return this.RefreshObserverSnapshotAsync();
    }

    /// <inheritdoc/>
    public ValueTask LocateableAddedAsync(ILocateable item)
    {
        return this._observerToWorldViewAdapter.LocateableAddedAsync(item);
    }

    /// <inheritdoc/>
    public ValueTask LocateableRemovedAsync(ILocateable item)
    {
        return this._observerToWorldViewAdapter.LocateableRemovedAsync(item);
    }

    /// <inheritdoc/>
    public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> oldObjects)
    {
        return this._observerToWorldViewAdapter.LocateablesOutOfScopeAsync(oldObjects);
    }

    /// <inheritdoc/>
    public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> newObjects)
    {
        return this._observerToWorldViewAdapter.NewLocateablesInScopeAsync(newObjects);
    }

    /// <summary>
    /// Clears the list of the objects which are observed by this player.
    /// </summary>
    internal ValueTask ClearObservingObjectsListAsync()
    {
        return this._observerToWorldViewAdapter.ClearObservingObjectsListAsync();
    }

    /// <summary>
    /// Creates the view plugin container.
    /// </summary>
    /// <returns>The created view plugin container.</returns>
    protected virtual ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer()
    {
        throw new NotImplementedException("CreateViewPlugInContainer must be overwritten in derived classes.");
    }

    private async ValueTask<IWorldObserver[]> RefreshObserverSnapshotAsync()
    {
        using var read = await this.ObserverLock.ReaderLockAsync().ConfigureAwait(false);
        var snapshot = Volatile.Read(ref this._observerSnapshot)
            ?? (this.Observers.Count == 0 ? Array.Empty<IWorldObserver>() : [.. this.Observers]);
        Volatile.Write(ref this._observerSnapshot, snapshot);
        return snapshot;
    }
}
