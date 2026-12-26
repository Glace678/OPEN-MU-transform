// <copyright file="PlayerSummonLifecycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Runtime.CompilerServices;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.Views.Login;
using MUnique.OpenMU.Pathfinding;
using MonsterAttribute = MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute;
using MonsterDefinition = MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition;

/// <summary>
/// Regression tests verifying that active player summons are removed and disposed across
/// disconnect, character switch, direct disposal, and concurrent map removal, without pinning
/// disposed <see cref="Player"/> instances in memory.
/// </summary>
[TestFixture]
public class PlayerSummonLifecycleTests
{
    /// <summary>
    /// Verifies that disconnecting a player with an active summon removes it from the map,
    /// disposes it, and clears <see cref="Player.Summon"/>.
    /// </summary>
    [Test]
    public async ValueTask DisconnectWithActiveSummonRemovesAndDisposesSummonAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var map = player.CurrentMap!;
        await player.CreateSummonedMonsterAsync(CreateMonsterDefinition()).ConfigureAwait(false);

        Assert.That(player.Summon, Is.Not.Null);
        var summon = player.Summon!.Value.Item1;
        Assert.That(summon.IsAlive, Is.True);
        Assert.That(map.GetObject(summon.Id), Is.SameAs(summon));

        await player.DisconnectAsync().ConfigureAwait(false);

        Assert.That(player.Summon, Is.Null);
        Assert.That(summon.IsAlive, Is.False);
        Assert.That(summon.IsDisposed, Is.True);
        Assert.That(map.GetObject(summon.Id), Is.Null);
        Assert.That(map.GetNpcsInRange(new Point(128, 128), 255), Is.Empty);

        await player.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that returning to character selection removes the active summon and entering
    /// the world with a second character does not re-add the prior character's summon.
    /// </summary>
    [Test]
    public async ValueTask BackToCharacterSelectionAndCharacterSwitchClearsPriorSummonAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var map = player.CurrentMap!;
        var secondCharacter = CreateSecondCharacter(player.SelectedCharacter!);

        await player.CreateSummonedMonsterAsync(CreateMonsterDefinition()).ConfigureAwait(false);
        Assert.That(player.Summon, Is.Not.Null);
        var summon = player.Summon!.Value.Item1;
        Assert.That(map.GetObject(summon.Id), Is.SameAs(summon));

        var logoutAction = new LogoutAction();
        await logoutAction.LogoutAsync(player, LogoutType.BackToCharacterSelection).ConfigureAwait(false);

        Assert.That(player.Summon, Is.Null);
        Assert.That(summon.IsAlive, Is.False);
        Assert.That(summon.IsDisposed, Is.True);
        Assert.That(map.GetObject(summon.Id), Is.Null);

        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(secondCharacter).ConfigureAwait(false);

        Assert.That(player.CurrentMap, Is.SameAs(map));
        Assert.That(player.Summon, Is.Null);
        Assert.That(map.GetObject(summon.Id), Is.Null);
        Assert.That(map.GetNpcsInRange(new Point(128, 128), 255), Is.Empty);

        await player.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that disposing a player directly without disconnecting still removes and disposes
    /// any active summon as an idempotent fallback.
    /// </summary>
    [Test]
    public async ValueTask DirectDisposeWithoutDisconnectRemovesAndDisposesSummonAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var map = player.CurrentMap!;
        await player.CreateSummonedMonsterAsync(CreateMonsterDefinition()).ConfigureAwait(false);

        Assert.That(player.Summon, Is.Not.Null);
        var summon = player.Summon!.Value.Item1;
        Assert.That(map.GetObject(summon.Id), Is.SameAs(summon));

        await player.DisposeAsync().ConfigureAwait(false);

        Assert.That(player.Summon, Is.Null);
        Assert.That(summon.IsAlive, Is.False);
        Assert.That(summon.IsDisposed, Is.True);
        Assert.That(map.GetObject(summon.Id), Is.Null);
        Assert.That(map.GetNpcsInRange(new Point(128, 128), 255), Is.Empty);
    }

    /// <summary>
    /// Verifies that concurrent summon creation during disconnect/map removal is serialized by the
    /// transition gate and never leaves an orphaned summon on the map.
    /// </summary>
    [Test]
    public async ValueTask ConcurrentSummonCreationDuringMapRemovalLeavesNoOrphanedSummonAsync()
    {
        var definition = CreateMonsterDefinition();
        for (var iteration = 0; iteration < 25; iteration++)
        {
            var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
            var map = player.CurrentMap!;
            var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

            var createTask = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                await player.CreateSummonedMonsterAsync(definition).ConfigureAwait(false);
            });
            var disconnectTask = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                await player.DisconnectAsync().ConfigureAwait(false);
            });

            startGate.SetResult();
            await Task.WhenAll(createTask, disconnectTask).ConfigureAwait(false);

            Assert.That(player.Summon, Is.Null);
            Assert.That(map.GetNpcsInRange(new Point(128, 128), 255), Is.Empty);

            await player.DisposeAsync().ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Verifies that normal same-character warps keep transferring a living summon and that
    /// re-summoning cleanly replaces the previous summon.
    /// </summary>
    [Test]
    public async ValueTask SameCharacterWarpTransfersSummonAndReSummonReplacesPreviousAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var map = player.CurrentMap!;
        var definition = CreateMonsterDefinition();

        await player.CreateSummonedMonsterAsync(definition).ConfigureAwait(false);
        var firstSummon = player.Summon!.Value.Item1;
        Assert.That(map.GetObject(firstSummon.Id), Is.SameAs(firstSummon));

        var gate = new ExitGate
        {
            Map = map.Definition,
            X1 = 20,
            X2 = 20,
            Y1 = 20,
            Y2 = 20,
            Direction = Direction.South,
        };
        await player.WarpToAsync(gate).ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);

        Assert.That(player.Summon, Is.Not.Null);
        Assert.That(player.Summon!.Value.Item1, Is.SameAs(firstSummon));
        Assert.That(map.GetObject(firstSummon.Id), Is.SameAs(firstSummon));

        await player.CreateSummonedMonsterAsync(definition).ConfigureAwait(false);
        var secondSummon = player.Summon!.Value.Item1;
        Assert.That(secondSummon, Is.Not.SameAs(firstSummon));
        Assert.That(firstSummon.IsDisposed, Is.True);
        Assert.That(map.GetObject(firstSummon.Id), Is.Not.SameAs(firstSummon));
        Assert.That(map.GetObject(secondSummon.Id), Is.SameAs(secondSummon));
        Assert.That(map.GetNpcsInRange(new Point(128, 128), 255), Has.Count.EqualTo(1));

        await player.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that after disconnecting and disposing a player that had an active summon,
    /// the <see cref="Player"/> instance is eligible for garbage collection while the map stays alive.
    /// </summary>
    [Test]
    public async ValueTask DisposedPlayerWithSummonIsGarbageCollectedAsync()
    {
        var template = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var gameContext = template.GameContext;
        var map = template.CurrentMap!;
        await template.DisconnectAsync().ConfigureAwait(false);
        await template.DisposeAsync().ConfigureAwait(false);

        var playerRef = CreateSummonDisconnectAndDisposeOnIsolatedThread(gameContext);

        for (var attempt = 0; attempt < 10 && playerRef.TryGetTarget(out _); attempt++)
        {
            await Task.WhenAll(Enumerable.Range(0, 16).Select(_ => Task.Run(() => { }))).ConfigureAwait(false);
            await Task.Delay(25).ConfigureAwait(false);
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
        }

        Assert.That(playerRef.TryGetTarget(out _), Is.False);
        Assert.That(map.GetNpcsInRange(new Point(128, 128), 255), Is.Empty);
        GC.KeepAlive(gameContext);
        GC.KeepAlive(map);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference<Player> CreateSummonDisconnectAndDisposeOnIsolatedThread(
        IGameContext gameContext)
    {
        WeakReference<Player>? result = null;
        Exception? error = null;
        var thread = new System.Threading.Thread(() =>
        {
            try
            {
                result = CreateSummonDisconnectAndDisposeAsync(gameContext).AsTask().GetAwaiter().GetResult();
            }
            catch (Exception ex)
            {
                error = ex;
            }
        });
        thread.Start();
        thread.Join();
        if (error is not null)
        {
            throw error;
        }

        return result!;
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async ValueTask<WeakReference<Player>> CreateSummonDisconnectAndDisposeAsync(
        IGameContext gameContext)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        await gameContext.AddPlayerAsync(player).ConfigureAwait(false);
        await player.CreateSummonedMonsterAsync(CreateMonsterDefinition()).ConfigureAwait(false);
        if (player.Summon is null)
        {
            throw new InvalidOperationException("Expected active summon before disconnect.");
        }

        await player.DisconnectAsync().ConfigureAwait(false);
        await player.DisposeAsync().ConfigureAwait(false);
        return new WeakReference<Player>(player);
    }

    private static MonsterDefinition CreateMonsterDefinition()
    {
        var definition = new MonsterDefinition
        {
            ObjectKind = NpcObjectKind.Monster,
            AttackDelay = TimeSpan.FromSeconds(10),
        };
        definition.Attributes.Add(new MonsterAttribute
        {
            AttributeDefinition = Stats.MaximumHealth,
            Value = 1000,
        });
        return definition;
    }

    private static Character CreateSecondCharacter(Character template)
    {
        var characterMock = new Mock<Character>();
        characterMock.SetupAllProperties();
        characterMock.Setup(c => c.LearnedSkills).Returns(new List<SkillEntry>());
        characterMock.Setup(c => c.Attributes).Returns(new List<StatAttribute>());
        characterMock.Setup(c => c.DropItemGroups).Returns(new List<DropItemGroup>());

        var inventoryMock = new Mock<ItemStorage>();
        inventoryMock.SetupAllProperties();
        inventoryMock.Setup(i => i.Items).Returns(new List<Item>());

        var character = characterMock.Object;
        character.Name = "SecondChar";
        character.Inventory = inventoryMock.Object;
        character.CurrentMap = template.CurrentMap;
        character.CharacterClass = template.CharacterClass;
        foreach (var attributeDef in character.CharacterClass!.StatAttributes)
        {
            character.Attributes.Add(new StatAttribute(attributeDef.Attribute!, attributeDef.BaseValue));
        }

        return character;
    }
}
