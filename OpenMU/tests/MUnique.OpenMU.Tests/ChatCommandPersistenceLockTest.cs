// <copyright file="ChatCommandPersistenceLockTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.MessageHandler;
using MUnique.OpenMU.Network.Packets.ClientToServer;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;
using MUnique.OpenMU.Tests.Economy;

/// <summary>
/// Regression tests for chat command persistence lock coordination when a game master moderates
/// an earlier player session (<c>target.PlayerState.InstanceId &lt; gm.PlayerState.InstanceId</c>).
/// </summary>
[TestFixture]
public class ChatCommandPersistenceLockTest
{
    /// <summary>
    /// Verifies that chat and whisper packet handlers implement <see cref="ICoordinatesParticipants"/>
    /// so <see cref="PacketHandlerPlugInContainer{THandler}"/> does not wrap them in the sender lock.
    /// </summary>
    [Test]
    public void ChatPacketHandlersCoordinateParticipants()
    {
        Assert.That(new ChatMessageHandlerPlugIn(), Is.InstanceOf<ICoordinatesParticipants>());
        Assert.That(new WhisperedChatMessageHandlerPlugIn(), Is.InstanceOf<ICoordinatesParticipants>());
    }

    /// <summary>
    /// Verifies that /disconnect targeting an earlier idle player saves target progress and disconnects
    /// without persistence lock-order inversion.
    /// </summary>
    [Test]
    public async Task DisconnectEarlierIdleTargetSavesProgressWithoutLockInversionAsync()
    {
        var (fixture, target, gm, container) = await CreateSessionAsync().ConfigureAwait(false);
        target.GameContext.PlugInManager.RegisterPlugIn<IChatCommandPlugIn, DisconnectChatCommandPlugIn>();

        var savesBefore = fixture.Players[0].Calls;
        await DispatchChatAsync(container, gm, $"/disconnect {target.Name}").ConfigureAwait(false);

        Assert.That(target.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
        Assert.That(fixture.Players[0].Calls, Is.GreaterThan(savesBefore));
    }

    /// <summary>
    /// Verifies that /disconnect targeting an earlier player in an active trade cancels the trade,
    /// saves target progress, and disconnects without persistence lock-order inversion.
    /// </summary>
    [Test]
    public async Task DisconnectEarlierTradingTargetCancelsTradeAndSavesProgressAsync()
    {
        var (fixture, target, gm, container) = await CreateSessionAsync().ConfigureAwait(false);
        target.GameContext.PlugInManager.RegisterPlugIn<IChatCommandPlugIn, DisconnectChatCommandPlugIn>();

        Assert.That(await new TradeRequestAction().RequestTradeAsync(target, gm).ConfigureAwait(false), Is.True);
        await new TradeAcceptAction().HandleTradeAcceptAsync(gm, true).ConfigureAwait(false);
        Assert.That(target.PlayerState.CurrentState, Is.EqualTo(PlayerState.TradeOpened));
        Assert.That(gm.PlayerState.CurrentState, Is.EqualTo(PlayerState.TradeOpened));

        var savesBefore = fixture.Players[0].Calls;
        await DispatchChatAsync(container, gm, $"/disconnect {target.Name}").ConfigureAwait(false);

        Assert.That(target.TradingPartner, Is.Null);
        Assert.That(gm.TradingPartner, Is.Null);
        Assert.That(gm.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(target.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
        Assert.That(fixture.Players[0].Calls, Is.GreaterThan(savesBefore));
    }

    /// <summary>
    /// Verifies that /chatban and /chatunban targeting an earlier player update and persist
    /// <see cref="Account.ChatBanUntil"/> without persistence lock-order inversion.
    /// </summary>
    [Test]
    public async Task ChatBanAndUnbanEarlierTargetPersistsAccountUpdateAsync()
    {
        var (fixture, target, gm, container) = await CreateSessionAsync().ConfigureAwait(false);
        target.GameContext.PlugInManager.RegisterPlugIn<IChatCommandPlugIn, ChatBanCharChatCommandPlugIn>();
        target.GameContext.PlugInManager.RegisterPlugIn<IChatCommandPlugIn, ChatUnbanCharChatCommandPlugIn>();

        var savesBeforeBan = fixture.Players[0].Calls;
        await DispatchChatAsync(container, gm, $"/chatban {target.Name} 15").ConfigureAwait(false);

        Assert.That(target.Account!.ChatBanUntil, Is.Not.Null);
        Assert.That(target.Account.ChatBanUntil!.Value, Is.GreaterThan(DateTime.UtcNow));
        Assert.That(fixture.Players[0].Calls, Is.GreaterThan(savesBeforeBan));

        var savesBeforeUnban = fixture.Players[0].Calls;
        await DispatchChatAsync(container, gm, $"/chatunban {target.Name}").ConfigureAwait(false);

        Assert.That(target.Account.ChatBanUntil, Is.Null);
        Assert.That(fixture.Players[0].Calls, Is.GreaterThan(savesBeforeUnban));
    }

    /// <summary>
    /// Verifies that non-coordinating chat commands still run inside the sender persistence lock.
    /// </summary>
    [Test]
    public async Task NonCoordinatingCommandAcquiresSenderPersistenceLockAsync()
    {
        var (_, _, gm, container) = await CreateSessionAsync().ConfigureAwait(false);
        gm.GameContext.PlugInManager.RegisterPlugIn<IChatCommandPlugIn, BlockingNonCoordinatingCommandPlugIn>();
        var command = (BlockingNonCoordinatingCommandPlugIn)gm.GameContext.PlugInManager
            .GetStrategy<IChatCommandPlugIn>("/testblock")!;

        var commandTask = DispatchChatAsync(container, gm, "/testblock").AsTask();
        await command.Entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var competingEntered = false;
        Task competingTask;
        using (ExecutionContext.SuppressFlow())
        {
            competingTask = Task.Run(() => gm.RunPersistenceExclusiveAsync(() =>
            {
                competingEntered = true;
                return ValueTask.CompletedTask;
            }).AsTask());
        }

        await Task.Delay(50).ConfigureAwait(false);
        Assert.That(competingEntered, Is.False, "Independent flow entered while non-coordinating command held lock.");

        command.Release.SetResult();
        await Task.WhenAll(commandTask, competingTask).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(competingEntered, Is.True);
    }

    private static async Task<(EconomyFixture Fixture, Player Target, Player Gm, TestPacketContainer Container)>
        CreateSessionAsync()
    {
        var fixture = new EconomyFixture();
        var players = await fixture.CreateAsync(2).ConfigureAwait(false);
        var (target, gm) = (players[0], players[1]);
        Assert.That(target.PlayerState.InstanceId, Is.LessThan(gm.PlayerState.InstanceId));

        target.SelectedCharacter!.Name = "TargetChar";
        target.SelectedCharacter.CharacterStatus = CharacterStatus.Normal;
        gm.SelectedCharacter!.Name = "GmChar";
        gm.SelectedCharacter.CharacterStatus = CharacterStatus.GameMaster;

        var gameContext = (GameContext)target.GameContext;
        await gameContext.AddPlayerAsync(target).ConfigureAwait(false);
        await gameContext.AddPlayerAsync(gm).ConfigureAwait(false);
        gameContext.PlayersByCharacterName[target.Name] = target;
        gameContext.PlayersByCharacterName[gm.Name] = gm;

        var versionProvider = new Mock<IClientVersionProvider>();
        versionProvider.SetupGet(v => v.ClientVersion).Returns(new ClientVersion(6, 3, ClientLanguage.English));
        var container = new TestPacketContainer(versionProvider.Object, gameContext.PlugInManager);
        return (fixture, target, gm, container);
    }

    private static ValueTask DispatchChatAsync(TestPacketContainer container, Player sender, string message)
    {
        var buffer = new byte[PublicChatMessageRef.GetRequiredSize(message)];
        _ = new PublicChatMessageRef(buffer)
        {
            Character = sender.Name,
            Message = message,
        };
        return container.DispatchAsync(sender, buffer, new ChatMessageHandlerPlugIn());
    }

    private sealed class TestPacketContainer : PacketHandlerPlugInContainer<IPacketHandlerPlugIn>
    {
        public TestPacketContainer(IClientVersionProvider clientVersionProvider, PlugInManager manager)
            : base(clientVersionProvider, manager, new NullLoggerFactory())
        {
        }

        public ValueTask DispatchAsync(Player player, Memory<byte> packet, IPacketHandlerPlugIn handler)
            => this.HandlePacketAsync(player, packet, handler);
    }

    [Guid("C4A9B4C2-38E4-4F0D-B3B6-481362831802")]
    private sealed class BlockingNonCoordinatingCommandPlugIn : IChatCommandPlugIn
    {
        public TaskCompletionSource Entered { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public TaskCompletionSource Release { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public string Key => "/testblock";

        public CharacterStatus MinCharacterStatusRequirement => CharacterStatus.Normal;

        public async ValueTask HandleCommandAsync(Player player, string command)
        {
            this.Entered.SetResult();
            await this.Release.Task.ConfigureAwait(false);
        }
    }
}
