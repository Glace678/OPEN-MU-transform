// <copyright file="AttributeCommitRaceTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 在两条支路失效之间强制插入一次读，并覆盖窗口中途新增且预热的关系。
namespace MUnique.OpenMU.AttributeSystem.Tests;

using System.Threading;

/// <summary>Deterministic regressions for interleavings that random value comparisons cannot force.</summary>
[TestFixture]
public class AttributeCommitRaceTests
{
    /// <summary>A reader between predecessor invalidations cannot leave its partial result cached.</summary>
    /// <returns>The completing batch.</returns>
    [Test]
    public async Task MidFlushReadCannotLatchMixedDiamond()
    {
        var system = new AttributeSystem([], [], []);
        var root = new SimpleElement(1, AggregateType.AddRaw);
        var left = new ComposableAttribute(Key());
        using var entered = new ManualResetEventSlim();
        using var resume = new ManualResetEventSlim();
        var right = new PausingAttribute(Key(), entered, resume);
        var final = new ComposableAttribute(Key());
        left.AddElement(root);
        right.AddElement(root);
        final.AddElement(left).AddElement(right);
        Assert.That(final.Value, Is.EqualTo(2));
        right.Pause = true;

        var writer = Task.Run(() =>
        {
            using var batch = system.BeginUpdate();
            root.Value = 5;
        });
        try
        {
            Assert.That(entered.Wait(TimeSpan.FromSeconds(15)), Is.True);
            _ = final.Value;
        }
        finally
        {
            resume.Set();
        }

        await writer.WaitAsync(TimeSpan.FromSeconds(15)).ConfigureAwait(false);
        Assert.That(final.Value, Is.EqualTo(10));
    }

    /// <summary>A new edge may already hold the old upstream value when the outer batch finishes.</summary>
    [Test]
    public void LateAttachedAndWarmedRelationshipIsIncluded()
    {
        var system = new AttributeSystem([], [], []);
        var root = new SimpleElement(1, AggregateType.AddRaw);
        var upstream = new ComposableAttribute(Key());
        upstream.AddElement(root);
        var end = new ComposableAttribute(Key());
        Assert.That(upstream.Value, Is.EqualTo(1));

        using (system.BeginUpdate())
        {
            root.Value = 7;
            var edge = AttributeRelationshipElement.FromSingleInput(upstream, new ConstantElement(3),
                InputOperator.Multiply);
            _ = edge.Value;
            end.AddElement(edge);
        }

        Assert.That(end.Value, Is.EqualTo(21));
    }

    private static AttributeDefinition Key() => new(Guid.NewGuid(), "commit gate", "");

    private sealed class PausingAttribute(
        AttributeDefinition definition,
        ManualResetEventSlim entered,
        ManualResetEventSlim resume) : ComposableAttribute(definition)
    {
        internal bool Pause { get; set; }

        internal override void InvalidateCache()
        {
            if (this.Pause)
            {
                entered.Set();
                if (!resume.Wait(TimeSpan.FromSeconds(20)))
                {
                    throw new TimeoutException("Reader did not release the branch.");
                }
            }

            base.InvalidateCache();
        }
    }
}
