// <copyright file="Program.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

using System.Diagnostics;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.PlayerActions.Character;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;
using MUnique.OpenMU.PlugIns;

internal static class Program
{
    private static async Task<int> Main(string[] args)
    {
        if (args.Length != 1 || args[0] is not ("creation" or "maintenance" or "admission"))
        {
            Console.Error.WriteLine("Expected creation (8 accounts), maintenance (500) or admission. No network sockets are opened.");
            return 2;
        }

        var regularMaintenance = args[0] == "maintenance";
        var count = regularMaintenance ? 500 : 8;
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false);
        using var read = provider.CreateNewConfigurationContext();
        var config = (await read.GetAsync<GameConfiguration>()).Single();
        var def = (await read.GetAsync<GameServerDefinition>()).Single();
        var hooks = typeof(DataInitialization).Assembly.GetTypes().Where(t => typeof(ICharacterCreatedPlugIn).IsAssignableFrom(t) && !t.IsAbstract).Select(t => t.GUID).ToHashSet();
        var plugins = new PlugInManager(config.PlugInConfigurations.Where(p => hooks.Contains(p.TypeId)).ToList(), NullLoggerFactory.Instance, null, null);
        var server = new GameServer(def, Mock.Of<IGuildServer>(), Mock.Of<IEventPublisher>(), Mock.Of<ILoginServer>(), provider, Mock.Of<IFriendServer>(), NullLoggerFactory.Instance, plugins, new ConfigurationChangeMediator());
        var game = (GameContext)server.Context;
        if (args[0] == "admission")
        {
            return await CheckAdmissionDrainAsync(server, game);
        }

        await server.StartAsync();
        // This is deliberately a local in-process *world* check, not a TCP load tester.
        // The model, characters, save contexts, map transitions and admin shutdown are real.
        var accounts = new List<Player>();
        for (int i = 0; i < count; i++)
        {
            var p = new Plain(game);
            p.Account = p.PersistenceContext.CreateNew<Account>();
            p.Account.LoginName = $"WestA{i:D3}";
            await game.AddPlayerAsync(p);
            await p.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen);
            await p.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated);
            await p.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection);
            accounts.Add(p);
        }

        async Task<Character?> CreateOne(Player p, int i)
        {
            try
            {
                await new CreateCharacterAction().CreateCharacterAsync(p, $"WestH{i:D3}", 4);
                return p.Account!.Characters.SingleOrDefault(c => c.Name == $"WestH{i:D3}" && c.CharacterSlot == 0 && c.Inventory is not null);
            }
            catch (Exception e)
            {
                Console.WriteLine($"ordinaryCreateFailure={e.GetType().Name}:{e.Message}");
                return null;
            }
        }

        Character?[] created;
        if (regularMaintenance)
        {
            // Standard admin maintenance on a fully populated in-process world; enter ordinary accounts
            // sequentially. No listener, mass client-initiated disconnect, malformed requests or networking.
            created = new Character?[count];
            for (int i = 0; i < count; i++)
                created[i] = await CreateOne(accounts[i], i);
        }
        else
        {
            created = await Task.WhenAll(accounts.Select((p, i) => Task.Run(() => CreateOne(p, i))));
        }

        Console.WriteLine($"normalCharacterRecords={created.Count(c => c is not null)}/{count}");
        for (int i = 0; i < accounts.Count; i++)
            if (created[i] is { } c)
            {
                await accounts[i].SetSelectedCharacterAsync(c);
                // Legacy ordinary towns can ask a real client to acknowledge a second load after a blocked spawn.
                for (int ack = 0; ack < 3 && accounts[i].CurrentMap is null; ack++)
                    await accounts[i].ClientReadyAfterMapChangeAsync();
            }
        var entered = accounts.Count(p => p.CurrentMap is not null);
        Console.WriteLine($"enteredMap={entered}");
        var started = Stopwatch.StartNew();
        var maintenance = server.ShutdownAsync().AsTask();
        var hostStop = server.StopAsync(CancellationToken.None);
        await Task.WhenAll(maintenance, hostStop).WaitAsync(TimeSpan.FromSeconds(regularMaintenance ? 5 : 75));
        var remaining = (await game.GetPlayersAsync()).Count;
        Console.WriteLine($"normalMaintenanceMs={started.ElapsedMilliseconds} remainingPlayers={remaining}");
        foreach (var p in accounts) await p.DisposeAsync();
        return remaining == 0 && created.All(c => c is not null) && entered == count ? 0 : 1;
    }

    private static async Task<int> CheckAdmissionDrainAsync(GameServer server, IGameContext game)
    {
        var listener = new InProcessListener();
        server.AddListener(listener);
        await server.StartAsync();
        var first = new Plain(game);
        var late = new Plain(game);
        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        first.PlayerState.StateChanged += async args =>
        {
            if (args.CurrentState == PlayerState.LoginScreen)
            {
                entered.TrySetResult();
                await release.Task;
            }
        };
        var registration = listener.AcceptAsync(first).AsTask();
        try
        {
            await entered.Task.WaitAsync(TimeSpan.FromSeconds(5));
            var stop = server.ShutdownAsync().AsTask();
            if (stop.IsCompleted || server.Context.PlayerCount != 1) return 1;
            await listener.AcceptAsync(late);
            if (!late.IsDisposed || server.Context.PlayerCount != 1) return 1;
            release.TrySetResult();
            await Task.WhenAll(registration, stop).WaitAsync(TimeSpan.FromSeconds(5));
            var settled = first.PlayerState.CurrentState == PlayerState.Finished && first.IsDisposed && server.Context.PlayerCount == 0;
            var detached = await CheckDetachedNotificationAsync(server, listener, game);
            Console.WriteLine($"admissionSettled={settled} lateDisposed={late.IsDisposed} finalNotificationJoined={detached} registered={server.Context.PlayerCount}");
            return settled && detached ? 0 : 1;
        }
        finally
        {
            release.TrySetResult();
        }
    }

    private static async Task<bool> CheckDetachedNotificationAsync(GameServer server, InProcessListener listener, IGameContext game)
    {
        await server.StartAsync();
        var player = new Plain(game);
        await listener.AcceptAsync(player);
        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        player.PlayerState.StateChanged += async args =>
        {
            if (args.CurrentState == PlayerState.Finished)
            {
                entered.TrySetResult();
                await release.Task;
            }
        };
        var disconnect = player.DisconnectAsync().AsTask();
        try
        {
            await entered.Task.WaitAsync(TimeSpan.FromSeconds(5));
            var stop = server.ShutdownAsync().AsTask();
            if (server.Context.PlayerCount != 0 || stop.IsCompleted) return false;
            release.TrySetResult();
            await Task.WhenAll(disconnect, stop).WaitAsync(TimeSpan.FromSeconds(5));
            return player.IsDisposed && server.Context.PlayerCount == 0;
        }
        finally
        {
            release.TrySetResult();
        }
    }

    private sealed class InProcessListener : IGameServerListener
    {
        public event AsyncEventHandler<PlayerConnectedEventArgs>? PlayerConnected;
        public ValueTask AcceptAsync(Player player) => this.PlayerConnected.SafeInvokeAsync(new PlayerConnectedEventArgs(player));
        public ValueTask StartAsync() => ValueTask.CompletedTask;
        public void Stop() { }
    }

    private sealed class Plain(IGameContext game) : Player(game)
    {
        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => new EmptyView();
    }

    private sealed class EmptyView : ICustomPlugInContainer<IViewPlugIn>
    {
        private static readonly System.Collections.Concurrent.ConcurrentDictionary<Type, IViewPlugIn> Views = new();

        public T GetPlugIn<T>() where T : class, IViewPlugIn =>
            (T)Views.GetOrAdd(typeof(T), static _ => new Mock<T>().Object);
    }
}
