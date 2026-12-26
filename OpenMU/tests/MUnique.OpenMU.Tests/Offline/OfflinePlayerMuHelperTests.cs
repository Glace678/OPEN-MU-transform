// <copyright file="OfflinePlayerMuHelperTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Offline;

using System.Collections.Concurrent;
using Moq;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;

/// <summary>
/// Tests for <see cref="OfflinePlayerMuHelper"/>.
/// </summary>
[TestFixture]
public class OfflinePlayerMuHelperTests
{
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
    /// Tests that the intelligence can be created and started.
    /// </summary>
    [Test]
    public async ValueTask StartsWithoutExceptionAsync()
    {
        // Arrange
        var player = await this.CreateOfflinePlayerAsync().ConfigureAwait(false);

        // Act
        var intelligence = new OfflinePlayerMuHelper(player);
        intelligence.Start();

        intelligence?.Dispose();
    }

    /// <summary>
    /// Tests that disposing the intelligence twice does not throw.
    /// </summary>
    [Test]
    public async ValueTask DisposeTwiceDoesNotThrowAsync()
    {
        // Arrange
        var player = await this.CreateOfflinePlayerAsync().ConfigureAwait(false);
        var intelligence = new OfflinePlayerMuHelper(player);
        intelligence.Start();

        // Act & Assert
        intelligence.Dispose();
        intelligence.Dispose();
    }

    /// <summary>
    /// Verifies that <see cref="OfflinePlayerMuHelper.DisposeAsync"/> awaits an in-flight
    /// <see cref="PetHandler.InitializeAsync"/> call before stopping the pet.
    /// </summary>
    [Test]
    public async Task DisposeAsync_WithSlowPetInitialization_AwaitsInitBeforeStoppingPetAsync()
    {
        var player = await this.CreateOfflinePlayerAsync().ConfigureAwait(false);
        var settingsMock = new Mock<IMuHelperSettings>();
        settingsMock.Setup(s => s.UseDarkRaven).Returns(true);
        settingsMock.Setup(s => s.DarkRavenMode).Returns(1);
        player.MuHelperSettings = settingsMock.Object;

        var events = new ConcurrentQueue<string>();
        var initEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseInit = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        var petManagerMock = new Mock<IPetCommandManager>();
        petManagerMock
            .Setup(m => m.SetBehaviourAsync(PetBehaviour.AttackRandom, null))
            .Returns(async () =>
            {
                events.Enqueue("init-start");
                initEntered.TrySetResult();
                await releaseInit.Task.ConfigureAwait(false);
                events.Enqueue("init-end");
            });
        petManagerMock
            .Setup(m => m.SetBehaviourAsync(PetBehaviour.Idle, null))
            .Returns(() =>
            {
                events.Enqueue("stop");
                return ValueTask.CompletedTask;
            });

        var intelligence = new OfflinePlayerMuHelper(player, null, petManagerMock.Object);
        intelligence.Start();

        await initEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var disposeTask = intelligence.DisposeAsync().AsTask();
        await Task.Delay(25).ConfigureAwait(false);
        Assert.That(disposeTask.IsCompleted, Is.False);
        Assert.That(events.ToArray(), Is.EqualTo(new[] { "init-start" }));

        releaseInit.TrySetResult();
        await disposeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(events.ToArray(), Is.EqualTo(new[] { "init-start", "init-end", "stop" }));
        Assert.That(intelligence.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that repeated and concurrent <see cref="OfflinePlayerMuHelper.DisposeAsync"/> calls are idempotent.
    /// </summary>
    [Test]
    public async Task DisposeAsync_ConcurrentAndRepeatedCalls_AreIdempotentAsync()
    {
        var player = await this.CreateOfflinePlayerAsync().ConfigureAwait(false);
        var intelligence = new OfflinePlayerMuHelper(player);
        intelligence.Start();

        await Task.WhenAll(intelligence.DisposeAsync().AsTask(), intelligence.DisposeAsync().AsTask())
            .ConfigureAwait(false);
        await intelligence.DisposeAsync().ConfigureAwait(false);

        Assert.That(intelligence.IsDisposed, Is.True);
    }

    private async ValueTask<OfflinePlayer> CreateOfflinePlayerAsync()
    {
        return await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(this._gameContext).ConfigureAwait(false);
    }
}
