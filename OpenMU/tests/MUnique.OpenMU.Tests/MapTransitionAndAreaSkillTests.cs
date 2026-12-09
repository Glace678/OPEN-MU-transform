// <copyright file="MapTransitionAndAreaSkillTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections.Concurrent;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Deterministic tests for <see cref="PlayerMapTransitions"/> spatial bucket consistency,
/// epoch-guarded <c>F3 12</c> handshakes, bounded blocked-spawn recovery, and
/// zero-LINQ virtual-clock <see cref="AreaSkillAttackAction"/> execution.
/// </summary>
[TestFixture]
public class MapTransitionAndAreaSkillTests
{
    /// <summary>
    /// Verifies that aborting <see cref="Player.TeleportAsync"/> mid-flight never tears
    /// <see cref="Player.Position"/> away from the origin map's spatial bucket.
    /// </summary>
    [Test]
    public async Task TeleportAsync_AbortedMidDelay_KeepsPositionConsistentWithOriginSpatialBucketAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var game = CreateMultiMapContext(clock);
        var player = await CreateTestPlayerOnMapAsync(game, mapNumber: 0, new Point(20, 20)).ConfigureAwait(false);
        var originMap = player.CurrentMap!;
        var target = new Point(90, 90);
        var teleportSkill = new MUnique.OpenMU.Persistence.BasicModel.Skill { Number = 6 };

        var teleportTask = player.TeleportAsync(target, teleportSkill);
        Assert.That(player.IsTeleporting, Is.True);
        Assert.That(player.Position, Is.EqualTo(new Point(20, 20)));

        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(400), TimeSpan.FromMilliseconds(100))
            .ConfigureAwait(false);
        Assert.That(player.Position, Is.EqualTo(new Point(20, 20)));

        var walkStep = new WalkingStep(new Point(20, 20), new Point(21, 20), Direction.East);
        await player.WalkToAsync(new Point(21, 20), new[] { walkStep }).ConfigureAwait(false);
        Assert.That(player.Position, Is.EqualTo(new Point(20, 20)));

        player.IsAlive = false;
        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(1800), TimeSpan.FromMilliseconds(150))
            .ConfigureAwait(false);
        await teleportTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(player.IsTeleporting, Is.False);
        Assert.That(player.Position, Is.EqualTo(new Point(20, 20)));
        Assert.That(originMap.GetAttackablesInRange(target, 2), Does.Not.Contain(player));
    }

    /// <summary>
    /// Verifies that a completed <see cref="Player.TeleportAsync"/> clears <see cref="Player.IsTeleporting"/>
    /// before committing the spatial bucket move so observers at the destination receive arrival notifications.
    /// </summary>
    [Test]
    public async Task TeleportAsync_Completed_UpdatesBucketAndNotifiesDestinationObserverAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var game = CreateMultiMapContext(clock);
        var teleporter = await CreateTestPlayerOnMapAsync(game, mapNumber: 0, new Point(15, 15)).ConfigureAwait(false);
        var observer = await CreateTestPlayerOnMapAsync(game, mapNumber: 0, new Point(100, 100)).ConfigureAwait(false);
        var teleportSkill = new MUnique.OpenMU.Persistence.BasicModel.Skill { Number = 6 };

        var teleportTask = teleporter.TeleportAsync(new Point(101, 100), teleportSkill);
        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(2200), TimeSpan.FromMilliseconds(100))
            .ConfigureAwait(false);
        await teleportTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(teleporter.IsTeleporting, Is.False);
        Assert.That(teleporter.Position, Is.EqualTo(new Point(101, 100)));
        Assert.That(teleporter.CurrentMap!.GetAttackablesInRange(new Point(101, 100), 2), Does.Contain(teleporter));
        Assert.That(teleporter.Observers, Does.Contain(observer));
    }

    /// <summary>
    /// Verifies that uninvited or duplicate <c>F3 12</c> ready packets are rejected and never double-register
    /// the player in the map spatial index.
    /// </summary>
    [Test]
    public async Task ClientReadyAfterMapChangeAsync_RejectsUninvitedAndDuplicateReadyPacketsAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var game = CreateMultiMapContext(clock);
        var player = await CreateTestPlayerOnMapAsync(game, mapNumber: 0, new Point(25, 25)).ConfigureAwait(false);

        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        var matches = player.CurrentMap!
            .GetAttackablesInRange(new Point(25, 25), 1)
            .Count(a => ReferenceEquals(a, player));
        Assert.That(matches, Is.EqualTo(1));

        var gateMap1 = game.Configuration.Maps.First(m => m.Number == 1).ExitGates.First();
        Assert.That(await player.TryWarpToAsync(gateMap1).ConfigureAwait(false), Is.True);
        Assert.That(player.CurrentMap, Is.Null);

        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        Assert.That(player.CurrentMap?.MapId, Is.EqualTo(1));

        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        var landedMatches = player.CurrentMap!.GetAttackablesInRange(player.Position, 1)
            .Count(a => ReferenceEquals(a, player));
        Assert.That(landedMatches, Is.EqualTo(1));
    }

    /// <summary>
    /// Verifies that mutually blocked cross-map safezone gates terminate deterministically across fresh async
    /// <c>F3 12</c> stacks within <see cref="PlayerMapTransitions.MaxBlockedSpawnRecoveryHops"/> and degrade
    /// safely to a walkable tile instead of entering an infinite warp loop.
    /// </summary>
    [Test]
    public async Task BlockedSpawnGates_AcrossFreshAsyncF312Stacks_TerminateViaBoundedHopBudgetAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var game = CreateMutuallyBlockedCrossMapContext(clock);
        var mapChangeCount = 0;
        var player = await CreateAsyncNetworkClientPlayerAsync(game, () => Interlocked.Increment(ref mapChangeCount))
            .ConfigureAwait(false);

        var blockedGateOnMap0 = game.Configuration.Maps.First(m => m.Number == 0).ExitGates.First();
        Assert.That(await player.TryWarpToAsync(blockedGateOnMap0).ConfigureAwait(false), Is.True);

        for (var guard = 0; guard < 8 && player.CurrentMap is null; guard++)
        {
            await Task.Yield();
            await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        }

        Assert.That(mapChangeCount, Is.LessThanOrEqualTo(PlayerMapTransitions.MaxBlockedSpawnRecoveryHops + 1));
        Assert.That(player.CurrentMap, Is.Not.Null);
        Assert.That(player.CurrentMap!.Terrain.WalkMap[player.Position.X, player.Position.Y], Is.True);
    }

    /// <summary>A missing target must not detach the actor or require a fictitious ready packet.</summary>
    [Test]
    public async Task MissingTargetPreservesOriginAndObserverAsync()
    {
        var game = CreateMultiMapContext(new ManualVirtualTimeProvider());
        var start = new Point(25, 25);
        var player = await CreateTestPlayerOnMapAsync(game, 0, start).ConfigureAwait(false);
        var observer = await CreateTestPlayerOnMapAsync(game, 0, new Point(25, 26)).ConfigureAwait(false);
        var origin = player.CurrentMap!;
        var invalid = new MUnique.OpenMU.Persistence.BasicModel.ExitGate
        {
            Map = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition { Number = 1024 },
        };
        Assert.That(await player.TryWarpToAsync(invalid).ConfigureAwait(false), Is.False);
        Assert.That(player.CurrentMap, Is.SameAs(origin));
        Assert.That(player.Position, Is.EqualTo(start));
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(origin.GetAttackablesInRange(start, 1), Does.Contain(player));
        Assert.That(player.Observers, Does.Contain(observer));
    }

    /// <summary>A view that loses the map-change response cannot strand the character between maps.</summary>
    [Test]
    public async Task UndeliveredWarpRestoresOriginalMembershipAndObserversAsync()
    {
        var game = CreateMultiMapContext(new ManualVirtualTimeProvider());
        var fail = false;
        var player = await CreateAsyncNetworkClientPlayerAsync(game, () =>
        {
            if (fail)
            {
                throw new System.IO.IOException("Disconnected during map change.");
            }
        }).ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        var origin = player.CurrentMap!;
        var position = player.Position;
        var observer = await CreateTestPlayerOnMapAsync(game, 0, position).ConfigureAwait(false);
        Assert.That(player.Observers, Does.Contain(observer));
        var destination = game.Configuration.Maps.Single(map => map.Number == 1).ExitGates.First();
        fail = true;
        Assert.That(await player.TryWarpToAsync(destination).ConfigureAwait(false), Is.False);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        Assert.That(player.CurrentMap, Is.SameAs(origin));
        Assert.That(player.Position, Is.EqualTo(position));
        Assert.That(player.SelectedCharacter!.CurrentMap, Is.SameAs(origin.Definition));
        Assert.That(origin.GetAttackablesInRange(position, 1).Count(x => x == player), Is.EqualTo(1));
        Assert.That(player.Observers, Does.Contain(observer));
    }

    /// <summary>
    /// A stalled map-change send must not block a superseding safezone warp or disconnect cleanup,
    /// and a late failure on the superseded view must not clobber the newer warp.
    /// </summary>
    [Test]
    public async Task PausedMapChangeView_DoesNotBlockSupersedingWarpOrDisconnectAsync()
    {
        var game = CreateMultiMapContext(new ManualVirtualTimeProvider());
        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseFirst = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var calls = 0;
        var player = await CreateAsyncNetworkClientPlayerAsync(game, () =>
        {
            if (Interlocked.Increment(ref calls) != 1)
            {
                return ValueTask.CompletedTask;
            }

            entered.TrySetResult();
            return new ValueTask(releaseFirst.Task);
        }).ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);

        var gateMap0 = game.Configuration.Maps.Single(map => map.Number == 0).ExitGates.First();
        var gateMap1 = game.Configuration.Maps.Single(map => map.Number == 1).ExitGates.First();
        var firstWarp = player.TryWarpToAsync(gateMap1).AsTask();
        try
        {
            await entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            var superseded = await player.TryWarpToAsync(gateMap0).AsTask()
                .WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(superseded, Is.True);
            Assert.That(player.SelectedCharacter!.CurrentMap!.Number, Is.EqualTo(0));
            releaseFirst.TrySetException(new System.IO.IOException("Stale send failed after superseding warp."));
            Assert.That(await firstWarp.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false), Is.False);
            Assert.That(player.SelectedCharacter.CurrentMap.Number, Is.EqualTo(0));
            await player.DisconnectAndWaitAsync().AsTask().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(player.CurrentMap, Is.Null);
        }
        finally
        {
            releaseFirst.TrySetResult();
        }
    }

    /// <summary>
    /// While a player is in a mini-game, warping to a missing external map must fail rather than
    /// resolving the mini-game map as the destination.
    /// </summary>
    [Test]
    public async Task TryWarpToAsync_WhileInMiniGame_DoesNotResolveMiniGameMapForOtherDestinationAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var game = CreateMultiMapContext(clock);
        var player = await CreateTestPlayerOnMapAsync(game, mapNumber: 0, new Point(25, 25)).ConfigureAwait(false);
        var map0 = game.Configuration.Maps.Single(map => map.Number == 0);
        var definition = new MUnique.OpenMU.Persistence.BasicModel.MiniGameDefinition
        {
            Type = MiniGameType.DevilSquare,
            GameLevel = 1,
            Entrance = map0.ExitGates.First(),
            MaximumPlayerCount = 4,
            EnterDuration = TimeSpan.FromMinutes(1),
            GameDuration = TimeSpan.FromMinutes(1),
        };
        var mapInitializer = new MapInitializer(
            game.Configuration,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            null);
        var key = GameLogic.MiniGames.MiniGameMapKey.Create(definition, player);
        await using var miniGame = new GameLogic.MiniGames.MiniGameContext(key, definition, game, mapInitializer, clock);
        player.CurrentMiniGame = miniGame;
        var invalidExternalGate = new MUnique.OpenMU.Persistence.BasicModel.ExitGate
        {
            Map = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition { Number = 1024 },
        };

        Assert.That(await player.TryWarpToAsync(invalidExternalGate).ConfigureAwait(false), Is.False);
        Assert.That(player.CurrentMap?.MapId, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies deferred hit cap (64), stable <c>(Due, Order)</c> tie-breaking on virtual clock, and
    /// <c>ElectricSpike</c> (skill 65) party HP/MP floor &amp; boundary guards.
    /// </summary>
    [Test]
    public async Task AreaSkillAttackAction_EnforcesDeferredCapStableOrderAndElectricSpikeBoundariesAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var game = CreateMultiMapContext(clock);
        game.Configuration.AreaSkillHitsPlayer = false;

        var caster = await CreateTestPlayerOnMapAsync(game, mapNumber: 0, new Point(40, 40)).ConfigureAwait(false);
        caster.Attributes![Stats.MaximumMana] = 5000;
        caster.Attributes[Stats.CurrentMana] = 5000;
        caster.Attributes[Stats.CurrentHealth] = 200;
        caster.Attributes[Stats.MaximumHealth] = 500;

        var validMate = await CreateTestPlayerOnMapAsync(game, mapNumber: 0, new Point(41, 40)).ConfigureAwait(false);
        validMate.Attributes![Stats.CurrentHealth] = 1.2f;
        validMate.Attributes[Stats.CurrentMana] = 100f;

        var deadMate = await CreateTestPlayerOnMapAsync(game, mapNumber: 0, new Point(41, 41)).ConfigureAwait(false);
        deadMate.Attributes![Stats.CurrentHealth] = 50f;
        deadMate.IsAlive = false;

        var otherMapMate = await CreateTestPlayerOnMapAsync(game, mapNumber: 1, new Point(41, 40))
            .ConfigureAwait(false);
        otherMapMate.Attributes![Stats.CurrentHealth] = 100f;

        var party = await CreatePartyWithMembersAsync(game, caster, validMate, deadMate, otherMapMate)
            .ConfigureAwait(false);
        try
        {
            await LearnElectricSpikeSkillAsync(caster).ConfigureAwait(false);

            var hitOrder = new ConcurrentQueue<int>();
            await PopulateTargetsOnMapAsync(caster, hitOrder, count: 70).ConfigureAwait(false);

            Assert.That(caster.SkillList!.GetSkill(65), Is.Not.Null);
            Assert.That(caster.IsAtSafezone(), Is.False);
            Assert.That(caster.IsAlive, Is.True);
            Assert.That(validMate.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
            Assert.That(validMate.Observers, Does.Contain(caster));
            Assert.That(caster.Party!.PartyList, Does.Contain(validMate));
            var candidates = caster.CurrentMap!.GetAttackablesInRange(new Point(42, 40), 8)
                .OfType<RecordingAttackableTarget>().Select(target => target.SequenceIndex).ToArray();
            Assert.That(candidates, Has.Length.EqualTo(70));

            var action = new AreaSkillAttackAction();
            await action.AttackAsync(caster, 0xFFFF, 65, new Point(42, 40), rotation: 0).ConfigureAwait(false);

            Assert.That(hitOrder, Is.Empty);
            Assert.That(caster.Attributes[Stats.CurrentHealth], Is.EqualTo(200f));
            Assert.That(validMate.Attributes[Stats.CurrentHealth], Is.EqualTo(1.0f));
            Assert.That(validMate.Attributes[Stats.CurrentMana], Is.EqualTo(95.0f).Within(0.01f));
            Assert.That(deadMate.Attributes[Stats.CurrentHealth], Is.EqualTo(50f));
            Assert.That(otherMapMate.Attributes[Stats.CurrentHealth], Is.EqualTo(100f));

            await DrainDeferredHitsAsync(clock, hitOrder, expectedCount: 64).ConfigureAwait(false);

            var delivered = hitOrder.ToArray();
            Assert.That(delivered, Has.Length.EqualTo(64));
            Assert.That(delivered, Is.EqualTo(candidates.Take(64)));
        }
        finally
        {
            (party as IDisposable)?.Dispose();
        }
    }

    private static async ValueTask<Party> CreatePartyWithMembersAsync(
        GameContext game,
        params Player[] members)
    {
        var party = game.PartyManager.CreateParty();
        foreach (var member in members)
        {
            await party.AddAsync(member).ConfigureAwait(false);
        }

        return party;
    }

    private static ValueTask LearnElectricSpikeSkillAsync(Player caster)
    {
        var skill = new MUnique.OpenMU.Persistence.BasicModel.Skill
        {
            Number = 65,
            Name = "Electric Spike",
            Range = 8,
            SkillType = SkillType.AreaSkillAutomaticHits,
            NumberOfHitsPerAttack = 1,
            AreaSkillSettings = new MUnique.OpenMU.Persistence.BasicModel.AreaSkillSettings
            {
                UseDeferredHits = true,
                DelayPerOneDistance = TimeSpan.FromMilliseconds(100),
                MinimumNumberOfHitsPerTarget = 1,
                MaximumNumberOfHitsPerTarget = 1,
                HitChancePerDistanceMultiplier = 1.0f,
            },
        };

        return caster.SkillList!.AddLearnedSkillAsync(skill);
    }

    private static async ValueTask DrainDeferredHitsAsync(
        ManualVirtualTimeProvider clock,
        ConcurrentQueue<int> hitOrder,
        int expectedCount)
    {
        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(350), TimeSpan.FromMilliseconds(50))
            .ConfigureAwait(false);
        for (var spin = 0; spin < 60 && hitOrder.Count < expectedCount; spin++)
        {
            clock.Advance(TimeSpan.FromMilliseconds(25));
            await Task.Delay(5).ConfigureAwait(false);
        }
    }

    private static async ValueTask PopulateTargetsOnMapAsync(
        Player caster,
        ConcurrentQueue<int> hitOrder,
        int count)
    {
        var map = caster.CurrentMap!;
        for (var i = 0; i < count; i++)
        {
            var target = new RecordingAttackableTarget(
                i,
                map,
                new Point(42, 40),
                caster.Attributes!,
                caster.MagicEffectList,
                hitOrder);
            await map.AddAsync(target).ConfigureAwait(false);
        }
    }

    private static GameContext CreateMultiMapContext(TimeProvider clock)
    {
        var provider = new InMemoryPersistenceContextProvider();
        var ctx = provider.CreateNewContext();
        var config = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        config.MaximumPartySize = 5;
        config.RecoveryInterval = int.MaxValue;
        config.MaximumInventoryMoney = int.MaxValue;
        config.MaximumVaultMoney = int.MaxValue;
        config.ItemDropDuration = TimeSpan.FromMinutes(1);
        config.GlobalBaseAttributeValues.Add(
            ctx.CreateNew<ConstValueAttribute>(1, Stats.MoneyAmountRate, AggregateType.AddRaw));

        for (short mapNum = 0; mapNum <= 1; mapNum++)
        {
            var mapDef = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
            mapDef.Number = mapNum;
            mapDef.Name = $"Map_{mapNum}";
            mapDef.TerrainData = new byte[ushort.MaxValue + 3];
            var gate = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.ExitGate>();
            gate.Map = mapDef;
            gate.X1 = 10;
            gate.X2 = 10;
            gate.Y1 = 10;
            gate.Y2 = 10;
            gate.IsSpawnGate = true;
            mapDef.ExitGates.Add(gate);
            config.Maps.Add(mapDef);
        }

        var charClass = TransitionTestData.CreateClass(ctx, config.Maps.First(), false);
        config.CharacterClasses.Add(charClass);

        var mapInitializer = new MapInitializer(
            config,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            null);
        var game = new GameContext(
            config,
            provider,
            mapInitializer,
            NullLoggerFactory.Instance,
            new PlugInManager(null, NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator())
        {
            TimeProvider = clock,
        };
        mapInitializer.PlugInManager = game.PlugInManager;
        mapInitializer.PathFinderPool = game.PathFinderPool;
        return game;
    }

    private static GameContext CreateMutuallyBlockedCrossMapContext(TimeProvider clock)
    {
        var game = CreateMultiMapContext(clock);
        var map0 = game.Configuration.Maps.First(m => m.Number == 0);
        var map1 = game.Configuration.Maps.First(m => m.Number == 1);
        map0.SafezoneMap = map1;
        map1.SafezoneMap = map0;

        // Terrain format: byte 3.. holds 256x256 terrain flags; 0x04 (wall) marks non-walkable tile (10, 10).
        BlockSingleTerrainTile(map0.TerrainData!, 10, 10);
        BlockSingleTerrainTile(map1.TerrainData!, 10, 10);
        return game;
    }

    private static void BlockSingleTerrainTile(byte[] terrainData, byte x, byte y)
    {
        var index = 3 + (y * 256) + x;
        terrainData[index] = 0x04;
    }

    private static async ValueTask<Player> CreateTestPlayerOnMapAsync(
        GameContext game,
        short mapNumber,
        Point position)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        var targetMapDef = game.Configuration.Maps.First(m => m.Number == mapNumber);
        var warpGate = new MUnique.OpenMU.Persistence.BasicModel.ExitGate
        {
            Map = targetMapDef,
            X1 = position.X,
            X2 = position.X,
            Y1 = position.Y,
            Y2 = position.Y,
        };

        await player.WarpToAsync(warpGate).ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        return player;
    }

    private static ValueTask<Player> CreateAsyncNetworkClientPlayerAsync(
        GameContext game,
        Action onMapChangeSent)
        => CreateAsyncNetworkClientPlayerAsync(
            game,
            () =>
            {
                onMapChangeSent();
                return ValueTask.CompletedTask;
            });

    private static async ValueTask<Player> CreateAsyncNetworkClientPlayerAsync(
        GameContext game,
        Func<ValueTask> onMapChangeSent)
    {
        var player = new AsyncClientStubPlayer(game, onMapChangeSent);
        var account = player.PersistenceContext.CreateNew<Account>();
        account.LoginName = "netclient";
        var character = player.PersistenceContext.CreateNew<Character>();
        character.Name = "NetHero";
        character.CharacterClass = game.Configuration.CharacterClasses.First();
        character.CurrentMap = game.Configuration.Maps.First(m => m.Number == 0);
        character.PositionX = 20;
        character.PositionY = 20;
        character.Inventory = player.PersistenceContext.CreateNew<ItemStorage>();
        foreach (var attr in character.CharacterClass.StatAttributes)
        {
            character.Attributes.Add(
                player.PersistenceContext.CreateNew<StatAttribute>(attr.Attribute!, attr.BaseValue));
        }

        account.Characters.Add(character);
        player.Account = account;
        player.IsAlive = true;

        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await game.AddPlayerAsync(player).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);
        return player;
    }

    private sealed class RecordingAttackableTarget(
        int sequenceIndex,
        GameMap currentMap,
        Point initialPosition,
        IAttributeSystem attributes,
        MagicEffectsList magicEffects,
        ConcurrentQueue<int> hitOrder) : IAttackable, ISupportIdUpdate
    {
        public event EventHandler<DeathInformation>? Died
        {
            add { }
            remove { }
        }

        public int SequenceIndex => sequenceIndex;

        public ushort Id { get; set; }

        public GameMap? CurrentMap { get; } = currentMap;

        public Point Position { get; set; } = initialPosition;

        public IAttributeSystem Attributes { get; } = attributes;

        public MagicEffectsList MagicEffectList { get; } = magicEffects;

        public bool IsAlive => true;

        public bool IsTeleporting => false;

        public DeathInformation? LastDeath => null;

        public ValueTask<HitInfo?> AttackByAsync(
            IAttacker attacker,
            SkillEntry? skill,
            bool isCombo,
            double damageFactor = 1.0,
            bool? isFinalStreakHit = null)
        {
            hitOrder.Enqueue(this.SequenceIndex);
            return ValueTask.FromResult<HitInfo?>(new HitInfo(10, 0, DamageAttributes.Undefined));
        }

        public ValueTask ReflectDamageAsync(IAttacker reflector, uint damage) => ValueTask.CompletedTask;

        public ValueTask ApplyPoisonDamageAsync(IAttacker initialAttacker, uint damage) => ValueTask.CompletedTask;

        public ValueTask ApplyBleedingDamageAsync(IAttacker initialAttacker, uint damage) => ValueTask.CompletedTask;

        public ValueTask KillInstantlyAsync() => ValueTask.CompletedTask;
    }

    private sealed class AsyncClientStubPlayer : Player
    {
        private readonly CountingViewContainer _views;

        public AsyncClientStubPlayer(IGameContext gameContext, Func<ValueTask> onMapChangeSent)
            : base(gameContext)
        {
            this._views = new CountingViewContainer(new CountingMapChangeView(onMapChangeSent));
        }

        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => this._views;

        private sealed class CountingViewContainer(IMapChangePlugIn mapChange) : ICustomPlugInContainer<IViewPlugIn>
        {
            private readonly MockViewPlugInContainer _fallback = new();

            public T? GetPlugIn<T>()
                where T : class, IViewPlugIn
                => typeof(T) == typeof(IMapChangePlugIn) ? (T)mapChange : this._fallback.GetPlugIn<T>();
        }

        private sealed class CountingMapChangeView(Func<ValueTask> onSent) : IMapChangePlugIn
        {
            public ValueTask MapChangeAsync() => onSent();

            public ValueTask MapChangeFailedAsync() => ValueTask.CompletedTask;
        }
    }
}
