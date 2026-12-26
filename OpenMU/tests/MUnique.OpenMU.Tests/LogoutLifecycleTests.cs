// <copyright file="LogoutLifecycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Runtime.CompilerServices;
using Moq;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.Views.Login;
using MUnique.OpenMU.GameServer.MessageHandler.Login;
using MUnique.OpenMU.Network.Packets.ClientToServer;

/// <summary>
/// Tests for logout packet validation, state guards, server-selection disconnect, and GC retention.
/// </summary>
[TestFixture]
public class LogoutLifecycleTests
{
    /// <summary>
    /// Verifies that <see cref="LogoutType.BackToServerSelection"/> advances the player out of
    /// <see cref="PlayerState.EnteredWorld"/>, disconnects the session, and releases the game context slot.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task BackToServerSelectionAdvancesOutOfEnteredWorldAndDisconnectsAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await player.GameContext.AddPlayerAsync(player).ConfigureAwait(false);
        var handler = new LogOutHandlerPlugIn();

        await handler.HandlePacketAsync(player, CreateLogoutPacket((byte)LogoutType.BackToServerSelection))
            .ConfigureAwait(false);

        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
        Assert.That(player.SelectedCharacter, Is.Null);
        Assert.That(player.CurrentMap, Is.Null);
        var players = await player.GameContext.GetPlayersAsync().ConfigureAwait(false);
        Assert.That(players.Count, Is.EqualTo(0));
        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Verify(p => p.LogoutAsync(LogoutType.BackToServerSelection), Times.Once);
    }

    /// <summary>
    /// Verifies that <see cref="LogoutType.CloseGame"/> sends the logout response before disconnecting.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task CloseGameSendsLogoutResponseBeforeDisconnectingAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await player.GameContext.AddPlayerAsync(player).ConfigureAwait(false);
        var events = new List<string>();
        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Setup(p => p.LogoutAsync(LogoutType.CloseGame))
            .Callback(() => events.Add("logout-view"))
            .Returns(ValueTask.CompletedTask);
        player.PlayerDisconnected += _ =>
        {
            events.Add("disconnected");
            return ValueTask.CompletedTask;
        };

        await new LogoutAction().LogoutAsync(player, LogoutType.CloseGame).ConfigureAwait(false);

        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
        Assert.That(events, Is.EqualTo(new[] { "logout-view", "disconnected" }));
    }

    /// <summary>
    /// Verifies that <see cref="LogoutType.BackToCharacterSelection"/> advances to
    /// <see cref="PlayerState.Authenticated"/> without disconnecting the session.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task BackToCharacterSelectionAdvancesToAuthenticatedWithoutDisconnectingAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await player.GameContext.AddPlayerAsync(player).ConfigureAwait(false);
        var handler = new LogOutHandlerPlugIn();

        await handler.HandlePacketAsync(player, CreateLogoutPacket((byte)LogoutType.BackToCharacterSelection))
            .ConfigureAwait(false);

        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Authenticated));
        Assert.That(player.SelectedCharacter, Is.Null);
        Assert.That(player.CurrentMap, Is.Null);
        var players = await player.GameContext.GetPlayersAsync().ConfigureAwait(false);
        Assert.That(players.Count, Is.EqualTo(1));
        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Verify(p => p.LogoutAsync(LogoutType.BackToCharacterSelection), Times.Once);
    }

    /// <summary>
    /// Verifies that a truncated 4-byte logout packet is ignored cleanly without throwing or tearing down the session.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task TruncatedPacketIsIgnoredWithoutThrowingOrTeardownAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var handler = new LogOutHandlerPlugIn();
        byte[] truncatedPacket = [LogOut.HeaderType, 0x04, LogOut.Code, LogOut.SubCode];

        await handler.HandlePacketAsync(player, truncatedPacket).ConfigureAwait(false);

        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(player.SelectedCharacter, Is.Not.Null);
        Assert.That(player.CurrentMap, Is.Not.Null);
        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Verify(p => p.LogoutAsync(It.IsAny<LogoutType>()), Times.Never);
    }

    /// <summary>
    /// Verifies that an out-of-range <see cref="LogoutType"/> byte in a logout packet preserves
    /// <see cref="Player.SelectedCharacter"/> and <see cref="Player.CurrentMap"/>.
    /// </summary>
    /// <param name="invalidType">The out-of-range logout type byte.</param>
    /// <returns>The test task.</returns>
    [TestCase((byte)3)]
    [TestCase((byte)0xFF)]
    public async Task OutOfRangeLogoutTypePacketPreservesCharacterAndMapAsync(byte invalidType)
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var handler = new LogOutHandlerPlugIn();

        await handler.HandlePacketAsync(player, CreateLogoutPacket(invalidType)).ConfigureAwait(false);

        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(player.SelectedCharacter, Is.Not.Null);
        Assert.That(player.CurrentMap, Is.Not.Null);
        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Verify(p => p.LogoutAsync(It.IsAny<LogoutType>()), Times.Never);
    }

    /// <summary>
    /// Verifies that calling <see cref="LogoutAction.LogoutAsync"/> directly with an undefined enum value
    /// does not clear character or map state.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task DirectActionCallWithUndefinedLogoutTypePreservesCharacterAndMapAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        await new LogoutAction().LogoutAsync(player, (LogoutType)99).ConfigureAwait(false);

        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(player.SelectedCharacter, Is.Not.Null);
        Assert.That(player.CurrentMap, Is.Not.Null);
        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Verify(p => p.LogoutAsync(It.IsAny<LogoutType>()), Times.Never);
    }

    /// <summary>
    /// Verifies that logout requests sent while already in <see cref="PlayerState.Authenticated"/> or
    /// <see cref="PlayerState.CharacterSelection"/> are ignored cleanly without throwing.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task LogoutIgnoredWhenAlreadyInAuthenticatedOrCharacterSelectionAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var action = new LogoutAction();
        await action.LogoutAsync(player, LogoutType.BackToCharacterSelection).ConfigureAwait(false);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Authenticated));

        await action.LogoutAsync(player, LogoutType.BackToServerSelection).ConfigureAwait(false);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Authenticated));

        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await action.LogoutAsync(player, LogoutType.CloseGame).ConfigureAwait(false);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.CharacterSelection));

        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Verify(p => p.LogoutAsync(LogoutType.BackToServerSelection), Times.Never);
        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Verify(p => p.LogoutAsync(LogoutType.CloseGame), Times.Never);
    }

    /// <summary>
    /// Verifies that sending <see cref="LogoutType.BackToServerSelection"/> twice or racing a disconnect
    /// does not throw or run disconnect teardown twice.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task DuplicateBackToServerSelectionDoesNotThrowOrRepeatTeardownAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await player.GameContext.AddPlayerAsync(player).ConfigureAwait(false);
        var disconnectCount = 0;
        player.PlayerDisconnected += _ =>
        {
            disconnectCount++;
            return ValueTask.CompletedTask;
        };

        var action = new LogoutAction();
        await action.LogoutAsync(player, LogoutType.BackToServerSelection).ConfigureAwait(false);
        await action.LogoutAsync(player, LogoutType.BackToServerSelection).ConfigureAwait(false);
        await player.DisconnectAsync().ConfigureAwait(false);

        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
        Assert.That(disconnectCount, Is.EqualTo(1));
        Mock.Get(player.ViewPlugIns.GetPlugIn<ILogoutPlugIn>()!)
            .Verify(p => p.LogoutAsync(LogoutType.BackToServerSelection), Times.Once);
    }

    /// <summary>
    /// Verifies that a <see cref="Player"/> logged out with <see cref="LogoutType.BackToServerSelection"/>
    /// and disposed is eligible for garbage collection even while its <see cref="IGameContext"/> stays alive.
    /// </summary>
    [Test]
    public void BackToServerSelectionAllowsPlayerGarbageCollectionAfterDisposal()
    {
        var (playerRef, gameContext) = RunLogoutAndDisposePlayer();

        for (var attempt = 0; attempt < 10 && IsAlive(playerRef); attempt++)
        {
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
        }

        GC.KeepAlive(gameContext);
        Assert.That(IsAlive(playerRef), Is.False);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static bool IsAlive(WeakReference<Player> weakRef) => weakRef.TryGetTarget(out _);

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static (WeakReference<Player> PlayerRef, IGameContext GameContext) RunLogoutAndDisposePlayer()
    {
        return CreateLogoutAndDisposePlayerAsync().GetAwaiter().GetResult();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<(WeakReference<Player> PlayerRef, IGameContext GameContext)>
        CreateLogoutAndDisposePlayerAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var gameContext = player.GameContext;
        await gameContext.AddPlayerAsync(player).ConfigureAwait(false);

        await new LogoutAction().LogoutAsync(player, LogoutType.BackToServerSelection).ConfigureAwait(false);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
        var players = await gameContext.GetPlayersAsync().ConfigureAwait(false);
        Assert.That(players.Count, Is.EqualTo(0));

        await player.DisposeAsync().ConfigureAwait(false);
        var weakRef = new WeakReference<Player>(player);
        player = null!;
        return (weakRef, gameContext);
    }

    private static Memory<byte> CreateLogoutPacket(byte logoutType)
    {
        return new byte[] { LogOut.HeaderType, (byte)LogOut.Length, LogOut.Code, LogOut.SubCode, logoutType };
    }
}
