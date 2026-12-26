// <copyright file="ExperiencePlugInTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Runtime.InteropServices;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Tests for the plugin points around the experience gain of a player.
/// </summary>
[TestFixture]
public class ExperiencePlugInTests
{
    /// <summary>
    /// Tests that a plugin can modify the experience which is gained for a kill.
    /// </summary>
    [Test]
    public async ValueTask CalculationPlugInModifiesGainedExperienceAsync()
    {
        var player = await this.CreatePlayerAsync().ConfigureAwait(false);
        var killedObject = CreateKilledObject(level: 100);

        var withoutPlugIn = await player.CalculateExpAfterKillAsync(killedObject).ConfigureAwait(false);
        Assert.That(withoutPlugIn, Is.GreaterThan(0));

        player.GameContext.PlugInManager.RegisterPlugInAtPlugInPoint<IExperienceCalculationPlugIn>(new DoubleExperiencePlugIn());
        var withPlugIn = await player.CalculateExpAfterKillAsync(killedObject).ConfigureAwait(false);

        Assert.That(withPlugIn, Is.EqualTo(withoutPlugIn * 2));
    }

    /// <summary>
    /// Tests that the calculation plugin also affects the experience which is actually granted.
    /// </summary>
    [Test]
    public async ValueTask CalculationPlugInAffectsGrantedExperienceAsync()
    {
        var player = await this.CreatePlayerAsync().ConfigureAwait(false);
        var killedObject = CreateKilledObject(level: 100);
        player.GameContext.PlugInManager.RegisterPlugInAtPlugInPoint<IExperienceCalculationPlugIn>(new DoubleExperiencePlugIn());

        var gained = await player.AddExpAfterKillAsync(killedObject).ConfigureAwait(false);

        Assert.That(gained, Is.GreaterThan(0));
        Assert.That(player.SelectedCharacter!.Experience, Is.EqualTo(gained));
    }

    /// <summary>
    /// Tests that a plugin is informed about the gained experience, which is how the pets get
    /// their share of it.
    /// </summary>
    [Test]
    public async ValueTask GainedExperienceIsReportedToPlugInAsync()
    {
        var player = await this.CreatePlayerAsync().ConfigureAwait(false);
        var plugIn = new ExperienceRecordingPlugIn();
        player.GameContext.PlugInManager.RegisterPlugInAtPlugInPoint<IPlayerGainedExperiencePlugIn>(plugIn);
        var killedObject = CreateKilledObject(level: 100);

        var gained = await player.AddExpAfterKillAsync(killedObject).ConfigureAwait(false);

        Assert.That(plugIn.Gains, Has.Count.EqualTo(1));
        Assert.That(plugIn.Gains[0].Experience, Is.EqualTo(gained));
        Assert.That(plugIn.Gains[0].IsMasterExperience, Is.False);
        Assert.That(plugIn.Gains[0].KilledObject, Is.SameAs(killedObject));
    }

    /// <summary>
    /// Tests that no plugin is called when the player can't gain any experience.
    /// </summary>
    [Test]
    public async ValueTask GainedExperienceIsNotReportedWithoutExperienceAsync()
    {
        var player = await this.CreatePlayerAsync(maximumLevel: 1).ConfigureAwait(false);
        var plugIn = new ExperienceRecordingPlugIn();
        player.GameContext.PlugInManager.RegisterPlugInAtPlugInPoint<IPlayerGainedExperiencePlugIn>(plugIn);

        await player.AddExpAfterKillAsync(CreateKilledObject(level: 0)).ConfigureAwait(false);

        Assert.That(plugIn.Gains, Is.Empty);
    }

    /// <summary>
    /// Tests that a master level up is reported to the corresponding plugin point.
    /// </summary>
    /// <param name="preventOverflow">Whether excess experience should be discarded.</param>
    /// <param name="overflow">The amount granted beyond the first master level threshold.</param>
    [TestCase(false, 0)]
    [TestCase(false, 1)]
    [TestCase(true, 1)]
    public async ValueTask MasterLevelUpIsReportedToPlugInAsync(bool preventOverflow, int overflow)
    {
        var player = await this.CreatePlayerAsync(maximumLevel: 10, isMasterClass: true, level: 10).ConfigureAwait(false);
        var plugIn = new MasterLevelUpRecordingPlugIn();
        player.GameContext.PlugInManager.RegisterPlugInAtPlugInPoint<ICharacterMasterLevelUpPlugIn>(plugIn);
        player.GameContext.Configuration.PreventExperienceOverflow = preventOverflow;
        var requiredExperience = player.GameContext.MasterExperienceTable[1] + overflow;

        await player.AddMasterExperienceAsync((int)requiredExperience, null).ConfigureAwait(false);

        Assert.That((int)player.Attributes![Stats.MasterLevel], Is.EqualTo(1));
        var expectedExperience = player.GameContext.MasterExperienceTable[1] + (preventOverflow ? 0 : overflow);
        Assert.That(player.SelectedCharacter!.MasterExperience, Is.EqualTo(expectedExperience));
        Assert.That(plugIn.LevelUpCount, Is.EqualTo(1));
    }

    /// <summary>
    /// Tests that pre-overflow normal experience levels up without subtracting XP or sending negative packets.
    /// </summary>
    /// <param name="preventOverflow">Whether excess experience should stop further leveling.</param>
    [TestCase(true)]
    [TestCase(false)]
    public async ValueTask PreOverflowExperienceDoesNotSubtractOrSendNegativePacketAsync(bool preventOverflow)
    {
        var player = await this.CreatePlayerAsync(maximumLevel: 100, level: 1).ConfigureAwait(false);
        player.GameContext.Configuration.PreventExperienceOverflow = preventOverflow;
        var initialExperience = player.GameContext.ExperienceTable[2] + 500;
        player.SelectedCharacter!.Experience = initialExperience;
        var reportedGains = RecordExperienceNotifications(player);

        await player.AddExperienceAsync(100, null).ConfigureAwait(false);

        Assert.That(reportedGains, Is.Not.Empty);
        Assert.That(reportedGains.All(g => g.Exp >= 0), Is.True);
        if (preventOverflow)
        {
            Assert.That((int)player.Attributes![Stats.Level], Is.EqualTo(2));
            Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(initialExperience));
        }
        else
        {
            Assert.That((int)player.Attributes![Stats.Level], Is.GreaterThanOrEqualTo(2));
            Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(initialExperience + 100));
        }
    }

    /// <summary>
    /// Tests that pre-overflow master experience levels up without subtracting XP or sending negative packets.
    /// </summary>
    /// <param name="preventOverflow">Whether excess experience should stop further leveling.</param>
    [TestCase(true)]
    [TestCase(false)]
    public async ValueTask PreOverflowMasterExperienceDoesNotSubtractOrSendNegativePacketAsync(bool preventOverflow)
    {
        var player = await this.CreatePlayerAsync(maximumLevel: 10, isMasterClass: true, level: 10).ConfigureAwait(false);
        player.GameContext.Configuration.PreventExperienceOverflow = preventOverflow;
        var initialExperience = player.GameContext.MasterExperienceTable[1] + 500;
        player.SelectedCharacter!.MasterExperience = initialExperience;
        var reportedGains = RecordExperienceNotifications(player);

        await player.AddMasterExperienceAsync(100, null).ConfigureAwait(false);

        Assert.That(reportedGains, Is.Not.Empty);
        Assert.That(reportedGains.All(g => g.Exp >= 0), Is.True);
        if (preventOverflow)
        {
            Assert.That((int)player.Attributes![Stats.MasterLevel], Is.EqualTo(1));
            Assert.That(player.SelectedCharacter.MasterExperience, Is.EqualTo(initialExperience));
        }
        else
        {
            Assert.That((int)player.Attributes![Stats.MasterLevel], Is.GreaterThanOrEqualTo(1));
            Assert.That(player.SelectedCharacter.MasterExperience, Is.EqualTo(initialExperience + 100));
        }
    }

    /// <summary>
    /// Tests that normal experience stops cleanly when MaximumLevel exceeds the experience table length.
    /// </summary>
    [Test]
    public async ValueTask AddExperienceAtExperienceTableUpperBoundReturnsMaxLevelReachedAsync()
    {
        var player = await this.CreatePlayerAsync(maximumLevel: 100, level: 1).ConfigureAwait(false);
        var maxTableLevel = (short)(player.GameContext.ExperienceTable.Length - 1);
        player.GameContext.Configuration.MaximumLevel = (short)(maxTableLevel + 5);
        player.Attributes![Stats.Level] = maxTableLevel;
        var initialExperience = player.GameContext.ExperienceTable[maxTableLevel];
        player.SelectedCharacter!.Experience = initialExperience;
        var reportedGains = RecordExperienceNotifications(player);

        await player.AddExperienceAsync(100, null).ConfigureAwait(false);

        Assert.That((int)player.Attributes[Stats.Level], Is.EqualTo(maxTableLevel));
        Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(initialExperience));
        Assert.That(reportedGains, Is.EqualTo(new[] { (0, ExperienceType.MaxLevelReached) }));
    }

    /// <summary>
    /// Tests that master experience stops cleanly when MaximumMasterLevel exceeds the master table length.
    /// </summary>
    [Test]
    public async ValueTask AddMasterExperienceAtExperienceTableUpperBoundReturnsMaxMasterLevelReachedAsync()
    {
        var player = await this.CreatePlayerAsync(maximumLevel: 10, isMasterClass: true, level: 10).ConfigureAwait(false);
        var maxTableMasterLevel = (short)(player.GameContext.MasterExperienceTable.Length - 1);
        player.GameContext.Configuration.MaximumMasterLevel = (short)(maxTableMasterLevel + 5);
        player.Attributes![Stats.MasterLevel] = maxTableMasterLevel;
        var initialExperience = player.GameContext.MasterExperienceTable[maxTableMasterLevel];
        player.SelectedCharacter!.MasterExperience = initialExperience;
        var reportedGains = RecordExperienceNotifications(player);

        await player.AddMasterExperienceAsync(100, null).ConfigureAwait(false);

        Assert.That((int)player.Attributes[Stats.MasterLevel], Is.EqualTo(maxTableMasterLevel));
        Assert.That(player.SelectedCharacter.MasterExperience, Is.EqualTo(initialExperience));
        Assert.That(reportedGains, Is.EqualTo(new[] { (0, ExperienceType.MaxMasterLevelReached) }));
    }

    /// <summary>
    /// Tests that non-finite or out-of-range plugin experience values are clamped to a finite non-negative integer.
    /// </summary>
    /// <param name="pluginExperience">The experience value returned by the plugin.</param>
    /// <param name="useRandomRange">Whether random experience multipliers are configured.</param>
    /// <param name="expected">The expected clamped experience result.</param>
    [TestCase(double.NaN, false, 0)]
    [TestCase(double.PositiveInfinity, false, 0)]
    [TestCase(double.NegativeInfinity, false, 0)]
    [TestCase(-500.0, false, 0)]
    [TestCase(double.MaxValue, false, int.MaxValue)]
    [TestCase(double.NaN, true, 0)]
    [TestCase(double.PositiveInfinity, true, 0)]
    [TestCase(double.NegativeInfinity, true, 0)]
    [TestCase(-500.0, true, 0)]
    [TestCase(double.MaxValue, true, int.MaxValue)]
    public async ValueTask CalculateAfterKillGuardsNonFiniteAndOutOfRangePluginExperienceAsync(
        double pluginExperience,
        bool useRandomRange,
        int expected)
    {
        var player = await this.CreatePlayerAsync().ConfigureAwait(false);
        if (useRandomRange)
        {
            player.Attributes!.AddElement(new SimpleElement(0.8f, AggregateType.AddRaw), Stats.RandomExperienceMinMultiplier);
            player.Attributes.AddElement(new SimpleElement(1.2f, AggregateType.AddRaw), Stats.RandomExperienceMaxMultiplier);
        }

        player.GameContext.PlugInManager.RegisterPlugInAtPlugInPoint<IExperienceCalculationPlugIn>(
            new FixedExperiencePlugIn(pluginExperience));

        var calculated = await player.CalculateExpAfterKillAsync(CreateKilledObject(level: 100)).ConfigureAwait(false);

        Assert.That(calculated, Is.EqualTo(expected));
    }

    private static List<(int Exp, ExperienceType Type)> RecordExperienceNotifications(Player player)
    {
        var recorded = new List<(int Exp, ExperienceType Type)>();
        var plugIn = player.ViewPlugIns.GetPlugIn<IAddExperiencePlugIn>()!;
        Mock.Get(plugIn)
            .Setup(p => p.AddExperienceAsync(It.IsAny<int>(), It.IsAny<IAttackable?>(), It.IsAny<ExperienceType>()))
            .Callback<int, IAttackable?, ExperienceType>((exp, _, type) => recorded.Add((exp, type)))
            .Returns(ValueTask.CompletedTask);
        return recorded;
    }

    private static Mock<IAttackable> CreateKilledObjectMock(float level)
    {
        var attributes = new Mock<IAttributeSystem>();
        attributes.Setup(a => a[Stats.Level]).Returns(level);

        var result = new Mock<IAttackable>();
        result.SetupGet(a => a.Attributes).Returns(attributes.Object);
        result.SetupGet(a => a.CurrentMap).Returns((GameMap?)null);
        return result;
    }

    private static IAttackable CreateKilledObject(float level) => CreateKilledObjectMock(level).Object;

    private async ValueTask<Player> CreatePlayerAsync(short maximumLevel = 100, bool isMasterClass = false, short level = 1)
    {
        var contextProvider = new InMemoryPersistenceContextProvider();
        var gameConfiguration = contextProvider.CreateNewContext().CreateNew<GameConfiguration>();
        gameConfiguration.RecoveryInterval = int.MaxValue;
        gameConfiguration.MaximumLevel = maximumLevel;
        gameConfiguration.MaximumMasterLevel = 200;
        gameConfiguration.MinimumMonsterLevelForMasterExperience = 0;
        gameConfiguration.ExperienceRate = 1.0f;
        gameConfiguration.MasterExperienceRate = 1.0f;
        var map = contextProvider.CreateNewContext().CreateNew<GameMapDefinition>();
        map.ExpMultiplier = 1.0f;
        gameConfiguration.Maps.Add(map);

        var mapInitializer = new MapInitializer(gameConfiguration, new NullLogger<MapInitializer>(), NullDropGenerator.Instance, null);
        var gameContext = new GameContext(
            gameConfiguration,
            contextProvider,
            mapInitializer,
            new NullLoggerFactory(),
            new PlugInManager(new List<PlugInConfiguration>(), new NullLoggerFactory(), null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = gameContext.PlugInManager;
        mapInitializer.PathFinderPool = gameContext.PathFinderPool;

        var player = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        player.SelectedCharacter!.CharacterClass!.IsMasterClass = isMasterClass;
        player.Attributes![Stats.Level] = level;
        player.Attributes[Stats.MasterLevel] = 0;
        player.Attributes[Stats.PointsPerLevelUp] = 1;
        player.Attributes[Stats.MasterPointsPerLevelUp] = 1;
        player.Attributes.AddElement(new SimpleElement(1.0f, AggregateType.AddRaw), Stats.ExperienceRate);
        player.Attributes.AddElement(new SimpleElement(1.0f, AggregateType.AddRaw), Stats.MasterExperienceRate);
        player.Attributes.AddElement(new SimpleElement(level, AggregateType.AddRaw), Stats.TotalLevel);
        player.SelectedCharacter.Experience = 0;
        player.SelectedCharacter.MasterExperience = 0;
        return player;
    }

    [Guid("A0C4C8E1-2D2E-4F1A-9C51-0B8E1E2A5D71")]
    private sealed class DoubleExperiencePlugIn : IExperienceCalculationPlugIn
    {
        public ValueTask CalculateExperienceAsync(Player player, ExperienceCalculationArgs args)
        {
            args.Experience *= 2;
            return ValueTask.CompletedTask;
        }
    }

    [Guid("D7E8A4C1-3F5B-4D2E-9A1C-6B8F2E4D9A35")]
    private sealed class FixedExperiencePlugIn : IExperienceCalculationPlugIn
    {
        private readonly double _experience;

        public FixedExperiencePlugIn(double experience)
        {
            this._experience = experience;
        }

        public ValueTask CalculateExperienceAsync(Player player, ExperienceCalculationArgs args)
        {
            args.Experience = this._experience;
            return ValueTask.CompletedTask;
        }
    }

    [Guid("B31E7E52-6F3B-4E0C-9C8A-8F0A2C4D6E13")]
    private sealed class ExperienceRecordingPlugIn : IPlayerGainedExperiencePlugIn
    {
        public List<(int Experience, IAttackable KilledObject, bool IsMasterExperience)> Gains { get; } = new();

        public ValueTask PlayerGainedExperienceAsync(Player player, int experience, IAttackable killedObject, bool isMasterExperience)
        {
            this.Gains.Add((experience, killedObject, isMasterExperience));
            return ValueTask.CompletedTask;
        }
    }

    [Guid("C2F5A9D3-8B1E-4A7C-B0D2-5E6F1A3C8B24")]
    private sealed class MasterLevelUpRecordingPlugIn : ICharacterMasterLevelUpPlugIn
    {
        public int LevelUpCount { get; private set; }

        public ValueTask CharacterMasterLeveledUpAsync(Player player)
        {
            this.LevelUpCount++;
            return ValueTask.CompletedTask;
        }
    }
}
