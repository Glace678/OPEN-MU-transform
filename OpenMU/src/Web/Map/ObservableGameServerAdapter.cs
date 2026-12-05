// <copyright file="ObservableGameServerAdapter.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Web.Map;

using System.ComponentModel;
using System.Runtime.CompilerServices;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.GameLogic;

/// <summary>
/// Adapter which takes an <see cref="IGameServerContext"/> and adapts it to a <see cref="IObservableGameServer"/>.
/// </summary>
public class ObservableGameServerAdapter : Disposable, IObservableGameServer
{
    private readonly IGameServerContext _gameContext;
    private readonly ILogger<ObservableGameServerAdapter> _logger;
    private readonly object _mapsLock = new();
    private readonly List<IGameMapInfo> _gameMapInfos = new();

    /// <summary>
    /// Initializes a new instance of the <see cref="ObservableGameServerAdapter"/> class.
    /// </summary>
    /// <param name="gameContext">The game server context.</param>
    public ObservableGameServerAdapter(IGameServerContext gameContext)
    {
        this._gameContext = gameContext;
        this._logger = gameContext.LoggerFactory?.CreateLogger<ObservableGameServerAdapter>()
            ?? NullLogger<ObservableGameServerAdapter>.Instance;
    }

    /// <inheritdoc />
    public event PropertyChangedEventHandler? PropertyChanged;

    /// <inheritdoc/>
    public int Id => this._gameContext.Id;

    /// <inheritdoc/>
    public IList<IGameMapInfo> Maps
    {
        get
        {
            lock (this._mapsLock)
            {
                // Return a snapshot: the list is mutated from background map lifecycle events
                // while callers (UI) enumerate it, so a live reference risks a modified-collection crash.
                return this._gameMapInfos.ToList();
            }
        }
    }

    /// <summary>
    /// Initializes this instance.
    /// </summary>
    public async ValueTask InitializeAsync()
    {
        foreach (var map in await this._gameContext.GetMapsAsync().ConfigureAwait(false))
        {
            var mapAdapter = await this.CreateMapAdapterAsync(map).ConfigureAwait(false);
            lock (this._mapsLock)
            {
                this._gameMapInfos.Add(mapAdapter);
            }
        }

        this._gameContext.GameMapCreated += this.OnGameMapCreated;
        this._gameContext.GameMapRemoved += this.OnGameMapRemoved;
    }

    /// <inheritdoc/>
    public async ValueTask RegisterMapObserverAsync(Guid mapId, ILocateable worldObserver)
    {
        var maps = await this._gameContext.GetMapsAsync().ConfigureAwait(false);
        var map = maps.FirstOrDefault(m => m.Id == mapId);
        if (map != null)
        {
            await map.AddAsync(worldObserver).ConfigureAwait(false);
        }
        else
        {
            var message = $"map with id {mapId} not found.";
            throw new ArgumentException(message);
        }
    }

    /// <inheritdoc/>
    public async ValueTask UnregisterMapObserverAsync(Guid mapId, ushort worldObserverId)
    {
        var maps = await this._gameContext.GetMapsAsync().ConfigureAwait(false);
        if (maps.FirstOrDefault(m => m.Id == mapId) is { } map
            && map.GetObject(worldObserverId) is { } observer)
        {
            await map.RemoveAsync(observer).ConfigureAwait(false);
        }
    }

    /// <inheritdoc/>
    public override string ToString()
    {
        return this._gameContext.ToString() ?? string.Empty;
    }

    /// <inheritdoc />
    protected override void Dispose(bool disposing)
    {
        base.Dispose(disposing);
        this._gameContext.GameMapCreated -= this.OnGameMapCreated;
        this._gameContext.GameMapRemoved -= this.OnGameMapRemoved;

        // Tear down every per-map adapter symmetrically with the subscriptions created in
        // InitializeAsync / OnGameMapCreated. Each GameMapInfoAdapter subscribes to its
        // long-lived GameMap's ObjectAdded/ObjectRemoved events; disposing only the outer
        // adapter (as TerrainController does via using) left those handlers attached to the
        // GameMap objects, leaking an event callback and a player dictionary per request.
        List<IGameMapInfo> adapters;
        lock (this._mapsLock)
        {
            adapters = new List<IGameMapInfo>(this._gameMapInfos);
            this._gameMapInfos.Clear();
        }

        foreach (var map in adapters)
        {
            map.PropertyChanged -= this.OnMapPropertyChanged;
            (map as IDisposable)?.Dispose();
        }
    }

    /// <summary>
    /// Called when a property has been changed.
    /// </summary>
    /// <param name="propertyName">Name of the property.</param>
    protected virtual void RaisePropertyChanged([CallerMemberName] string? propertyName = null)
    {
        this.PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }

    private void OnGameMapRemoved(object? sender, GameMap gameMap)
    {
        IGameMapInfo? map;
        lock (this._mapsLock)
        {
            map = this._gameMapInfos.FirstOrDefault(i => i.Id == gameMap.Id);
            if (map is null)
            {
                return;
            }

            this._gameMapInfos.Remove(map);
        }

        map.PropertyChanged -= this.OnMapPropertyChanged;
        (map as IDisposable)?.Dispose();
        this.RaisePropertyChanged(nameof(this.Maps));
    }

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "VSTHRD100:Avoid async void methods",
        Justification = "Catching all Exceptions.")]
    private async void OnGameMapCreated(object? sender, GameMap gameMap)
    {
        GameMapInfoAdapter? map = null;
        var added = false;
        try
        {
            lock (this._mapsLock)
            {
                if (this.IsDisposed || this._gameMapInfos.Any(i => i.Id == gameMap.Id))
                {
                    return;
                }
            }

            map = await this.CreateMapAdapterAsync(gameMap).ConfigureAwait(false);
            lock (this._mapsLock)
            {
                if (!this.IsDisposed && this._gameMapInfos.All(i => i.Id != gameMap.Id))
                {
                    this._gameMapInfos.Add(map);
                    added = true;
                }
            }

            if (!added)
            {
                map.PropertyChanged -= this.OnMapPropertyChanged;
                map.Dispose();
                return;
            }

            this.RaisePropertyChanged(nameof(this.Maps));
        }
        catch (Exception ex)
        {
            if (map is not null && !added)
            {
                map.PropertyChanged -= this.OnMapPropertyChanged;
                map.Dispose();
            }

            this._logger.LogWarning(ex, "Failed to process newly created map {MapId}.", gameMap.Id);
        }
    }

    private void OnMapPropertyChanged(object? sender, PropertyChangedEventArgs e)
    {
        this.RaisePropertyChanged(nameof(this.Maps));
    }

    private async ValueTask<GameMapInfoAdapter> CreateMapAdapterAsync(GameMap gameMap)
    {
        var mapAdapter = new GameMapInfoAdapter(gameMap, this._gameContext);
        await mapAdapter.InitializeAsync().ConfigureAwait(false);
        mapAdapter.PropertyChanged += this.OnMapPropertyChanged;
        return mapAdapter;
    }
}
