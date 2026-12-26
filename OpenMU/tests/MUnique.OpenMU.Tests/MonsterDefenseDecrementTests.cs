// <copyright file="MonsterDefenseDecrementTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 验证怪物防御削减在任意施法与失效顺序下保持一致，且无锁读取不观测到半初始化状态。
namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Threading;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MonsterAttribute = MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute;
using MonsterDefinition = MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition;

/// <summary>
/// Regression tests for dynamic <see cref="Stats.DefenseDecrement"/> composition and lock-free reads on
/// <see cref="MonsterAttributeHolder"/>.
/// </summary>
[TestFixture]
public class MonsterDefenseDecrementTests
{
    private const float Tolerance = 0.0001f;
    private IGameContext _gameContext = null!;

    /// <summary>
    /// Sets up a fresh game context before each test.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        this._gameContext = GameContextTestHelper.CreateGameContext();
    }

    /// <summary>
    /// Innovation followed by Fire Slash yields 0.54, recovers immediately to 0.90 when Innovation expires,
    /// and cleans up completely when Fire Slash ends.
    /// </summary>
    [Test]
    public async ValueTask InnovationThenFireSlashRecoversImmediatelyOnExpiryAsync()
    {
        var monster = await this.CreateMonsterAsync().ConfigureAwait(false);
        var innovation = new SimpleElement(0.40f, AggregateType.AddRaw);
        var fireSlash = new SimpleElement(0.90f, AggregateType.Multiplicate);

        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(1.0f).Within(Tolerance));
        Assert.That(GetOverrideDictionary(monster.Attributes), Is.Null);

        monster.Attributes.AddElement(innovation, Stats.InnovationDefDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.60f).Within(Tolerance));

        monster.Attributes.AddElement(fireSlash, Stats.DefenseDecrement);
        var combined = monster.Attributes[Stats.DefenseDecrement];
        Assert.That(combined, Is.EqualTo(0.54f).Within(Tolerance));

        monster.Attributes.RemoveElement(innovation, Stats.InnovationDefDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.90f).Within(Tolerance));

        monster.Attributes.RemoveElement(fireSlash, Stats.DefenseDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(1.0f).Within(Tolerance));
        Assert.That(GetOverrideDictionary(monster.Attributes), Is.Null);
    }

    /// <summary>
    /// Fire Slash followed by Innovation yields the exact same DefenseDecrement as the reverse order,
    /// recovers immediately when Innovation expires, and cleans up completely when Fire Slash ends.
    /// </summary>
    [Test]
    public async ValueTask FireSlashThenInnovationMatchesReverseOrderAsync()
    {
        var monsterOrderA = await this.CreateMonsterAsync().ConfigureAwait(false);
        var monsterOrderB = await this.CreateMonsterAsync().ConfigureAwait(false);

        var innovationA = new SimpleElement(0.40f, AggregateType.AddRaw);
        var fireSlashA = new SimpleElement(0.90f, AggregateType.Multiplicate);
        monsterOrderA.Attributes.AddElement(innovationA, Stats.InnovationDefDecrement);
        monsterOrderA.Attributes.AddElement(fireSlashA, Stats.DefenseDecrement);

        var innovationB = new SimpleElement(0.40f, AggregateType.AddRaw);
        var fireSlashB = new SimpleElement(0.90f, AggregateType.Multiplicate);
        monsterOrderB.Attributes.AddElement(fireSlashB, Stats.DefenseDecrement);
        Assert.That(monsterOrderB.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.90f).Within(Tolerance));

        monsterOrderB.Attributes.AddElement(innovationB, Stats.InnovationDefDecrement);

        var defenseDecA = monsterOrderA.Attributes[Stats.DefenseDecrement];
        var defenseDecB = monsterOrderB.Attributes[Stats.DefenseDecrement];
        Assert.That(defenseDecB, Is.EqualTo(0.54f).Within(Tolerance));
        Assert.That(defenseDecB, Is.EqualTo(defenseDecA));

        monsterOrderB.Attributes.RemoveElement(innovationB, Stats.InnovationDefDecrement);
        Assert.That(monsterOrderB.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.90f).Within(Tolerance));

        monsterOrderB.Attributes.RemoveElement(fireSlashB, Stats.DefenseDecrement);
        Assert.That(monsterOrderB.Attributes[Stats.DefenseDecrement], Is.EqualTo(1.0f).Within(Tolerance));
        Assert.That(GetOverrideDictionary(monsterOrderB.Attributes), Is.Null);
    }

    /// <summary>
    /// Ending Fire Slash while Innovation remains active preserves Innovation's reduction until it also expires.
    /// </summary>
    [Test]
    public async ValueTask FireSlashExpiringBeforeInnovationKeepsInnovationActiveAsync()
    {
        var monster = await this.CreateMonsterAsync().ConfigureAwait(false);
        var fireSlash = new SimpleElement(0.90f, AggregateType.Multiplicate);
        var innovation = new SimpleElement(0.40f, AggregateType.AddRaw);

        monster.Attributes.AddElement(fireSlash, Stats.DefenseDecrement);
        monster.Attributes.AddElement(innovation, Stats.InnovationDefDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.54f).Within(Tolerance));

        monster.Attributes.RemoveElement(fireSlash, Stats.DefenseDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.60f).Within(Tolerance));

        monster.Attributes.RemoveElement(innovation, Stats.InnovationDefDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(1.0f).Within(Tolerance));
        Assert.That(GetOverrideDictionary(monster.Attributes), Is.Null);
    }

    /// <summary>
    /// Stacking multiple multiplicative defense debuffs and updating Innovation live updates DefenseDecrement.
    /// </summary>
    [Test]
    public async ValueTask StackedMultipliersAndLiveInnovationValueUpdateImmediatelyAsync()
    {
        var monster = await this.CreateMonsterAsync().ConfigureAwait(false);
        var fireSlash = new SimpleElement(0.90f, AggregateType.Multiplicate);
        var beastUppercut = new SimpleElement(0.90f, AggregateType.Multiplicate);
        var innovation = new SimpleElement(0.40f, AggregateType.AddRaw);

        monster.Attributes.AddElement(fireSlash, Stats.DefenseDecrement);
        monster.Attributes.AddElement(beastUppercut, Stats.DefenseDecrement);
        monster.Attributes.AddElement(innovation, Stats.InnovationDefDecrement);

        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.486f).Within(Tolerance));

        innovation.Value = 0.20f;
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.648f).Within(Tolerance));

        monster.Attributes.RemoveElement(fireSlash, Stats.DefenseDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.72f).Within(Tolerance));

        monster.Attributes.RemoveElement(innovation, Stats.InnovationDefDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(0.90f).Within(Tolerance));

        monster.Attributes.RemoveElement(beastUppercut, Stats.DefenseDecrement);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(1.0f).Within(Tolerance));
        Assert.That(GetOverrideDictionary(monster.Attributes), Is.Null);
    }

    /// <summary>
    /// Deterministic fixed-seed sequence of cast and expiry transitions produces identical defense values
    /// regardless of whether Innovation or Fire Slash lands first.
    /// </summary>
    [Test]
    public async ValueTask FixedSeedCastOrderSequencesProduceIdenticalDefenseAsync()
    {
        var rng = new Random(20260404);
        for (var step = 0; step < 16; step++)
        {
            var innovationPct = 0.20f + ((float)rng.NextDouble() * 0.44f);
            var slashFactor = 0.85f + ((float)rng.NextDouble() * 0.10f);
            var monsterA = await this.CreateMonsterAsync().ConfigureAwait(false);
            var monsterB = await this.CreateMonsterAsync().ConfigureAwait(false);

            var innovA = new SimpleElement(innovationPct, AggregateType.AddRaw);
            var slashA = new SimpleElement(slashFactor, AggregateType.Multiplicate);
            monsterA.Attributes.AddElement(innovA, Stats.InnovationDefDecrement);
            monsterA.Attributes.AddElement(slashA, Stats.DefenseDecrement);

            var innovB = new SimpleElement(innovationPct, AggregateType.AddRaw);
            var slashB = new SimpleElement(slashFactor, AggregateType.Multiplicate);
            monsterB.Attributes.AddElement(slashB, Stats.DefenseDecrement);
            monsterB.Attributes.AddElement(innovB, Stats.InnovationDefDecrement);

            Assert.That(monsterB.Attributes[Stats.DefenseDecrement], Is.EqualTo(monsterA.Attributes[Stats.DefenseDecrement]));

            monsterA.Attributes.RemoveElement(innovA, Stats.InnovationDefDecrement);
            monsterB.Attributes.RemoveElement(innovB, Stats.InnovationDefDecrement);
            Assert.That(monsterA.Attributes[Stats.DefenseDecrement], Is.EqualTo(slashFactor).Within(Tolerance));
            Assert.That(monsterB.Attributes[Stats.DefenseDecrement], Is.EqualTo(slashFactor).Within(Tolerance));

            monsterA.Attributes.RemoveElement(slashA, Stats.DefenseDecrement);
            monsterB.Attributes.RemoveElement(slashB, Stats.DefenseDecrement);
            Assert.That(monsterA.Attributes[Stats.DefenseDecrement], Is.EqualTo(1.0f).Within(Tolerance));
            Assert.That(monsterB.Attributes[Stats.DefenseDecrement], Is.EqualTo(1.0f).Within(Tolerance));
        }
    }

    /// <summary>
    /// Concurrent readers never observe torn or half-initialized DefenseDecrement states while debuffs cycle.
    /// </summary>
    [Test]
    public async Task ConcurrentDebuffCyclesNeverExposeInvalidDefenseDecrementAsync()
    {
        var monster = await this.CreateMonsterAsync().ConfigureAwait(false);
        var fireSlash = new SimpleElement(0.90f, AggregateType.Multiplicate);
        var innovation = new SimpleElement(0.40f, AggregateType.AddRaw);
        var invalidReads = 0;

        using var start = new ManualResetEventSlim();
        var writer = Task.Run(() =>
        {
            start.Wait();
            for (var i = 0; i < 1000; i++)
            {
                monster.Attributes.AddElement(fireSlash, Stats.DefenseDecrement);
                monster.Attributes.AddElement(innovation, Stats.InnovationDefDecrement);
                monster.Attributes.RemoveElement(innovation, Stats.InnovationDefDecrement);
                monster.Attributes.RemoveElement(fireSlash, Stats.DefenseDecrement);
            }
        });

        var reader = Task.Run(() =>
        {
            start.Wait();
            for (var i = 0; i < 30000; i++)
            {
                var value = monster.Attributes[Stats.DefenseDecrement];
                var valid = Math.Abs(value - 1.0f) < Tolerance
                    || Math.Abs(value - 0.90f) < Tolerance
                    || Math.Abs(value - 0.60f) < Tolerance
                    || Math.Abs(value - 0.54f) < Tolerance;
                if (!valid)
                {
                    Interlocked.Increment(ref invalidReads);
                }
            }
        });

        start.Set();
        await Task.WhenAll(writer, reader).ConfigureAwait(false);

        Assert.That(invalidReads, Is.Zero);
        Assert.That(monster.Attributes[Stats.DefenseDecrement], Is.EqualTo(1.0f).Within(Tolerance));
        Assert.That(GetOverrideDictionary(monster.Attributes), Is.Null);
    }

    private static object? GetOverrideDictionary(IAttributeSystem attributes)
    {
        var field = typeof(MonsterAttributeHolder).GetField(
            "_attributes",
            BindingFlags.Instance | BindingFlags.NonPublic)!;
        return field.GetValue(attributes);
    }

    private static MonsterDefinition CreateMonsterDefinition()
    {
        var monsterDefinition = new MonsterDefinition
        {
            ObjectKind = NpcObjectKind.Monster,
        };
        monsterDefinition.Attributes.Add(new MonsterAttribute { AttributeDefinition = Stats.MaximumHealth, Value = 1000 });
        monsterDefinition.Attributes.Add(new MonsterAttribute { AttributeDefinition = Stats.DefenseBase, Value = 200 });
        return monsterDefinition;
    }

    private async ValueTask<Monster> CreateMonsterAsync()
    {
        var monsterDefinition = CreateMonsterDefinition();
        var map = await this._gameContext.GetMapAsync(0).ConfigureAwait(false);
        var spawnArea = new MonsterSpawnArea
        {
            MonsterDefinition = monsterDefinition,
            GameMap = map!.Definition,
            X1 = 100,
            Y1 = 100,
            X2 = 100,
            Y2 = 100,
            Quantity = 1,
        };

        var monster = new Monster(
            spawnArea,
            monsterDefinition,
            map,
            NullDropGenerator.Instance,
            new Mock<INpcIntelligence>().Object,
            this._gameContext.PlugInManager,
            this._gameContext.PathFinderPool);

        monster.Initialize();
        return monster;
    }
}
