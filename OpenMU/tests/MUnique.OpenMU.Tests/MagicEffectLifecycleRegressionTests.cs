// <copyright file="MagicEffectLifecycleRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;

/// <summary>Drives real effect/list lifetime transitions with the existing deterministic clock.</summary>
[TestFixture]
public class MagicEffectLifecycleRegressionTests
{
    /// <summary>Elapsed time before registration cannot create a permanently registered expired effect.</summary>
    [Test]
    public async Task ZeroDurationIsArmedOnlyAfterRegistrationAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var effect = new MagicEffect(clock, TimeSpan.Zero, new MagicEffectDefinition { Number = 101 });
        clock.Advance(TimeSpan.FromHours(1));
        Assert.That(effect.IsDisposed, Is.False);
        await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        clock.Advance(TimeSpan.Zero);
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(101), Is.Null);
        Assert.That(effect.IsDisposed, Is.True);
    }

    /// <summary>Refreshing before expiry moves the deadline rather than allowing an old tick to remove the buff.</summary>
    [Test]
    public async Task RefreshUsesNewDeadlineAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var definition = new MagicEffectDefinition { Number = 102 };
        var effect = new MagicEffect(clock, TimeSpan.FromSeconds(2), definition);
        await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        clock.Advance(TimeSpan.FromSeconds(1));
        await player.MagicEffectList.AddEffectAsync(new MagicEffect(clock, TimeSpan.FromSeconds(5), definition));
        clock.Advance(TimeSpan.FromSeconds(1));
        // A callback queued before Change may still run after the deadline was refreshed.
        typeof(MagicEffect).GetMethod("OnTimerTimeout", BindingFlags.Instance | BindingFlags.NonPublic)!
            .Invoke(effect, new object?[] { null });
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(102), Is.SameAs(effect));
        clock.Advance(TimeSpan.FromSeconds(4));
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(102), Is.Null);
    }

    /// <summary>An old effect already disposing cannot discard a newly applied replacement with the same id.</summary>
    [Test]
    public async Task RefreshReplacesEffectAlreadyDisposingAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var definition = new MagicEffectDefinition { Number = 103 };
        var retiring = new PausedEffect(definition);
        await player.MagicEffectList.AddEffectAsync(retiring).ConfigureAwait(false);
        var disposal = retiring.DisposeAsync().AsTask();
        await retiring.Entered.Task.ConfigureAwait(false);
        var replacement = new MagicEffect(Timeout.InfiniteTimeSpan, definition);
        var addReplacement = player.MagicEffectList.AddEffectAsync(replacement).AsTask();
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(103), Is.SameAs(replacement));
        retiring.Release.SetResult();
        await Task.WhenAll(disposal, addReplacement).ConfigureAwait(false);
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(103), Is.SameAs(replacement));
        Assert.DoesNotThrow(replacement.ResetTimer);
        await player.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
    }

    /// <summary>Snapshots remain stable and cannot be cast back to the mutable live dictionary.</summary>
    [Test]
    public async Task PublishedEffectsAreImmutableSnapshotsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var before = player.MagicEffectList.ActiveEffects;
        var effect = new MagicEffect(Timeout.InfiniteTimeSpan, new MagicEffectDefinition { Number = 104 });
        await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        var during = player.MagicEffectList.ActiveEffects;
        Assert.That(before, Is.Empty);
        Assert.That(during.Keys, Is.EqualTo(new short[] { 104 }));
        Assert.Throws<NotSupportedException>(() => ((IDictionary<short, MagicEffect>)during).Clear());
        await player.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
        Assert.That(during, Has.Count.EqualTo(1));
        Assert.That(player.MagicEffectList.ActiveEffects, Is.Empty);
    }

    private sealed class PausedEffect(MagicEffectDefinition definition)
        : MagicEffect(Timeout.InfiniteTimeSpan, definition)
    {
        internal TaskCompletionSource Entered { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        internal TaskCompletionSource Release { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        protected override async ValueTask DisposeAsyncCore()
        {
            this.Entered.SetResult();
            await this.Release.Task.ConfigureAwait(false);
            await base.DisposeAsyncCore().ConfigureAwait(false);
        }
    }
}
