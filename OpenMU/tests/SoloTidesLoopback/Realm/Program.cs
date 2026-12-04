// <copyright file="Program.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

using System;
using System.Diagnostics;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;
using MUnique.OpenMU.PlugIns;

internal static class Program
{
    private static async Task Main(string[] args)
    {
        int count = args.Length > 0 ? int.Parse(args[0]) : 10;
        ArgumentOutOfRangeException.ThrowIfLessThan(count, 1);
        ArgumentOutOfRangeException.ThrowIfGreaterThan(count, 500);
        var password = Environment.GetEnvironmentVariable("MU_ISOLATED_FIXTURE_PASSWORD");
        if (password is null || password.Length != 10 || !password.All(char.IsAsciiHexDigit))
        {
            throw new InvalidOperationException("A newly generated, 10-hex-character fixture-only password is required.");
        }

        if (Environment.GetEnvironmentVariable(ListenerAddressResolver.EnvironmentVariableName) != "127.0.0.1")
        {
            throw new InvalidOperationException("Isolated IPv4 loopback required.");
        }

        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false);
        using var read = provider.CreateNewConfigurationContext();
        var config = (await read.GetAsync<GameConfiguration>()).Single();
        using (var write = provider.CreateNewContext(config))
        {
            new SoloBalanceInitializer(write, config).Initialize();
            await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(write, config);
            if (!SoloTidesInitializer.TryInstall(write, config))
                throw new InvalidOperationException("The fixture expected a fresh solo campaign.");
            await write.SaveChangesAsync();
        }

        using (var seed = provider.CreateNewPlayerContext(config))
        {
            var hash = BCrypt.Net.BCrypt.HashPassword(password, 4);
            for (int i = 0; i < count; i++)
            {
                var account = seed.CreateNew<Account>();
                account.LoginName = $"TidA{i:D4}";
                account.PasswordHash = hash;
                account.RegistrationDate = DateTime.UtcNow;
                account.LanguageIsoCode = "en";
                account.State = AccountState.Normal;
            }

            if (!await seed.SaveChangesAsync())
                throw new InvalidOperationException("Disposable fixture accounts were not saved.");
        }

        var clients = (await read.GetAsync<GameClientDefinition>()).ToArray();
        var definitions = (await read.GetAsync<GameServerDefinition>()).ToArray();
        foreach (var configured in clients)
        {
            ClientVersionResolver.Register(configured.Version, new ClientVersion(configured.Season, configured.Episode, configured.Language));
        }

        var serverDefinition = definitions.Single();
        var endpoint = serverDefinition.Endpoints.Single(e => e.NetworkPort == 55902);
        ClientVersionResolver.DefaultVersion = new ClientVersion(endpoint.Client!.Season, endpoint.Client.Episode, endpoint.Client.Language);
        var data = new GameConfigurationDataSource(NullLogger<GameConfigurationDataSource>.Instance, provider);
        var configId = (await read.GetDefaultGameConfigurationIdAsync(default)).GetValueOrDefault();
        await data.GetOwnerAsync(configId);
        var plugins = new PlugInManager(config.PlugInConfigurations, NullLoggerFactory.Instance, null, new ByDataSourceReferenceHandler(data));
        var gameServer = new GameServer(serverDefinition, new Mock<IGuildServer>().Object,
            new Mock<IEventPublisher>().Object, new MUnique.OpenMU.LoginServer.LoginServer(), provider,
            new Mock<IFriendServer>().Object, NullLoggerFactory.Instance, plugins, new ConfigurationChangeMediator());
        gameServer.AddListener(new DefaultTcpGameServerListener(endpoint, gameServer.CreateServerInfo(), gameServer.Context,
            new Mock<IGameServerStateObserver>().Object, new LoopbackIpResolver(), NullLoggerFactory.Instance));
        using var stop = new CancellationTokenSource(TimeSpan.FromMinutes(10));
        Console.CancelKeyPress += (_, eventArgs) =>
        {
            eventArgs.Cancel = true;
            stop.Cancel();
        };

        await gameServer.StartAsync();
        try
        {
            Console.WriteLine($"SOLO_TIDES_LOCAL_REALM_READY port=55902 fixtureAccounts={count}");
            var context = (GameContext)gameServer.Context;
            int last = -1;
            Stopwatch? fullMap = null;
            long bestFullMapDuration = 0;
            Stopwatch? draining = null;
            while (!stop.IsCancellationRequested)
            {
                var connected = context.PlayersByCharacterName.Values
                    .Select(p => (p.IsConnected, Map: p.CurrentMap))
                    .Where(p => p.IsConnected && p.Map is not null).ToArray();
                var biggest = connected.GroupBy(p => p.Map!.Id).Select(g => g.Count()).DefaultIfEmpty().Max();
                if (connected.Length != last)
                {
                    Console.WriteLine($"SOLO_TIDES_ACTUAL_MAP_ROSTER entered={connected.Length} largestMap={biggest} admitted={gameServer.CurrentConnections}");
                    last = connected.Length;
                }

                if (draining is not null)
                {
                    // Wait for normal client disconnects to finish persisting and removing their sessions.
                    // Invoking ShutdownAsync during the initial burst is a separate stress scenario.
                    if (connected.Length == 0 && gameServer.CurrentConnections == 0)
                    {
                        Console.WriteLine($"SOLO_TIDES_REALM_DRAINED drainMs={draining.ElapsedMilliseconds}");
                        break;
                    }

                    if (draining.Elapsed > TimeSpan.FromSeconds(30))
                    {
                        throw new TimeoutException("The ordinary client disconnects did not drain in 30 seconds.");
                    }
                }
                else if (biggest == count)
                {
                    fullMap ??= Stopwatch.StartNew();
                    // Record only time through the most recent full-roster sample, not through the later removal sample.
                    bestFullMapDuration = Math.Max(bestFullMapDuration, fullMap.ElapsedMilliseconds);
                }
                else if (fullMap is not null)
                {
                    Console.WriteLine($"SOLO_TIDES_MAP_ROSTER_HELD fullMap={count} sampledHoldMs={bestFullMapDuration}");
                    draining = Stopwatch.StartNew();
                }

                await Task.Delay(100, stop.Token);
            }
        }
        catch (OperationCanceledException) when (stop.IsCancellationRequested)
        {
        }
        finally
        {
            await gameServer.ShutdownAsync();
        }
    }
}
