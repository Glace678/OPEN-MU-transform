// <copyright file="SoloTidesFinaleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Tests the real finale data and persistence contract separately from simulated pace.</summary>
[TestFixture]
public class SoloTidesFinaleTests
{
    /// <summary>The existing chamber has the intended numbers and the starter profile does not add a new entry gate.</summary>
    [Test]
    public async Task StockFinaleHasRealRouteAndBoundedSidePacksAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false).ConfigureAwait(false);
        using var read = provider.CreateNewConfigurationContext();
        var configuration = (await read.GetAsync<GameConfiguration>().ConfigureAwait(false)).Single();
        using var write = provider.CreateNewContext(configuration);
        new SoloBalanceInitializer(write, configuration).Initialize();
        Assert.That(SoloTidesInitializer.TryInstall(write, configuration), Is.True);
        Assert.That(SoloTidesInitializer.TryInstall(write, configuration), Is.False);

        var map = configuration.Maps.Single(m => m.Number == SoloTidesFinale.ChamberMapNumber && m.Discriminator == 0);
        var boss = map.MonsterSpawns.Single(s => s.MonsterDefinition?.Number == SoloTidesFinale.BossNumber);
        var definition = boss.MonsterDefinition!;
        var budget = SoloTidesFinaleBudget.Find(map, boss, definition);
        Assert.That(budget?.Health, Is.EqualTo(245000));
        Assert.That(budget?.IsFinalBoss, Is.True);
        Assert.That(budget.GetValueOrDefault().TryGetAttribute(Stats.IceResistance, out var resistance), Is.True);
        Assert.That(resistance, Is.LessThan(0.40f));
        Assert.That(map.MonsterSpawns.Where(s => s.MonsterDefinition?.Number is 460 or 461 or 462).Sum(s => s.Quantity), Is.EqualTo(6));
        Assert.That(map.MonsterSpawns.Where(s => s.MonsterDefinition?.Number == 457).Sum(s => s.Quantity), Is.EqualTo(4));
        Assert.That(configuration.WarpList.Single(w => w.Index == 34).LevelRequirement, Is.EqualTo(240));
        Assert.That(configuration.WarpList.Single(w => w.Index == 48).LevelRequirement, Is.EqualTo(240));
        var gate = configuration.Maps.Single(m => m.Number == 57 && m.Discriminator == 0)
            .EnterGates.Single(g => g.Number == 290);
        Assert.That(gate.LevelRequirement, Is.EqualTo(240));
        Assert.That(gate.TargetGate?.Map?.Number, Is.EqualTo(SoloTidesFinale.ChamberMapNumber));

        var unrelated = new Basic.MonsterSpawnArea
        {
            MonsterDefinition = definition,
            Quantity = 1,
            X1 = 145,
            X2 = 145,
            Y1 = 31,
            Y2 = 31,
        };
        Assert.That(SoloTidesFinaleBudget.Find(map, unrelated, definition), Is.Null);
    }
}
