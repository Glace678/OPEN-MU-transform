// <copyright file="AttributeGraphBatchTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 三重菱形、跨角色、相消及嵌套测试观察真实求值次数；后备查找要保留同 GUID 别名语义。
namespace MUnique.OpenMU.AttributeSystem.Tests;

/// <summary>Contracts for the registration, calculation and observer boundaries.</summary>
[TestFixture]
public class AttributeGraphBatchTests
{
    /// <summary>Counts real terminal aggregates instead of inferring them from invalidations.</summary>
    [Test]
    public void SixSourcesThreeDiamondsEvaluateAndNotifyFinalOnce()
    {
        var sequential = new Diamond();
        var batch = new Diamond();
        for (var i = 0; i < 6; i++)
        {
            sequential.Set(i, 3 + i);
        }

        using (batch.System.BeginUpdate())
        using (batch.System.BeginUpdate())
        {
            for (var i = 0; i < 6; i++)
            {
                batch.Set(i, 3 + i);
            }

            Assert.That(batch.Events, Is.Zero);
        }

        Assert.That(batch.Aggregations, Is.EqualTo(1));
        Assert.That(batch.Events, Is.EqualTo(1));
        Assert.That(sequential.Events, Is.GreaterThan(1));
        for (var i = 0; i < batch.Keys.Length; i++)
        {
            Assert.That(BitConverter.SingleToInt32Bits(batch.At(i)), Is.EqualTo(BitConverter.SingleToInt32Bits(
                sequential.At(i))));
        }

        TestContext.Out.WriteLine($"Sequential {sequential.Aggregations}/{sequential.Events}; batch 1/1.");
    }

    /// <summary>Carries one batch across system boundaries and omits a net-zero update.</summary>
    [Test]
    public void CrossCharacterObserverSeesOnlyTheStableValue()
    {
        var source = new Diamond();
        var key = MakeKey(14);
        var other = new AttributeSystem([], [], []);
        other.AddAttributeRelationship(new AttributeRelationship(key, 2, source.Keys[^1]), source.System,
            AggregateType.AddRaw);
        var reports = new List<float>();
        var node = other.GetOrCreateAttribute(key);
        node.ValueChanged += (_, _) => reports.Add(other[key]);
        using (source.System.BeginUpdate())
        {
            source.Set(0, 5);
            source.Set(0, 0);
        }

        Assert.That(reports, Is.Empty);
        using (other.BeginUpdate())
        {
            source.Set(0, 7);
            source.Set(3, 9);
        }

        Assert.That(reports, Is.EqualTo(new[] { 2 * source.At(12) }));
    }

    /// <summary>Exercises equality aliases and the growth of a live role's slot table.</summary>
    [Test]
    public void OldSnapshotAndGuidAliasRemainIndependentOfTableGrowth()
    {
        var canonical = MakeKey(173);
        var alias = MakeKey(173);
        var system = new AttributeSystem([], [], []);
        Assert.That(system[alias], Is.Zero);
        var node = system.GetComposableAttribute(canonical)!;
        var first = new ConstantElement(9);
        node.AddElement(first);
        var snapshot = node.Elements;
        for (var i = 0; i < 96; i++)
        {
            var dynamic = new AttributeDefinition(Guid.NewGuid(), "", "");
            system.AddElement(first, dynamic);
            Assert.That(system[dynamic], Is.EqualTo(9));
        }

        node.RemoveElement(first);
        node.AddElement(new ConstantElement(7));
        Assert.That(snapshot.Single(), Is.SameAs(first));
        Assert.That(system[alias], Is.EqualTo(7));
        alias.Id = Guid.NewGuid();
        Assert.That(system[alias], Is.Zero);
    }

    /// <summary>Retains an observer preimage even for third-party after-change-only elements.</summary>
    [Test]
    public void LegacyExternalInputCanChangeThenRevertInsideScope()
    {
        var system = new AttributeSystem([], [], []);
        var target = MakeKey(21);
        var external = new ExternalInput();
        system.AddElement(external, target);
        var reports = new List<float>();
        system.GetOrCreateAttribute(target).ValueChanged += (_, _) => reports.Add(system[target]);
        external.Set(11);
        using (system.BeginUpdate())
        {
            external.Set(29);
            external.Set(11);
        }

        Assert.That(reports, Is.EqualTo(new[] { 11f }));
    }

    /// <summary>Power-up forwarding must retain the original publisher and payload outside a batch.</summary>
    [Test]
    public void ForwardingNodesPreserveTheOriginalEvent()
    {
        var external = new ExternalInput();
        var first = new ChangeNode(external, forwardedInput: external);
        first.Connect(external);
        object? sender = null;
        EventArgs? payload = null;
        first.Observe((s, e) => (sender, payload) = (s, e));
        var expectedSender = new object();
        var expectedPayload = new EventArgs();
        external.Set(9, expectedSender, expectedPayload);
        Assert.That(sender, Is.SameAs(expectedSender));
        Assert.That(payload, Is.SameAs(expectedPayload));
    }

    /// <summary>Pins the single-sample rule for a mutable input.</summary>
    [Test]
    public void CheckFiniteAndAggregateUseTheSameRead()
    {
        var key = MakeKey(30);
        var node = new ComposableAttribute(key);
        var changing = new AlternatingInput();
        node.AddElement(changing);
        Assert.That(node.Value, Is.EqualTo(13));
        Assert.That(changing.Reads, Is.EqualTo(1));
        Assert.That(node.Value, Is.EqualTo(13));
    }

    /// <summary>Publishes a consistent downstream graph before invoking the first observer.</summary>
    [Test]
    public void EarlierObserverCanReadTheFinalResultBeforeItsOwnNotification()
    {
        var graph = new Diamond();
        var reports = new List<float>();
        graph.System.GetOrCreateAttribute(graph.Keys[0]).ValueChanged += (_, _) => reports.Add(graph.At(12));
        using (graph.System.BeginUpdate())
        {
            graph.Set(0, 9);
            graph.Set(5, 7);
        }

        Assert.That(reports, Is.EqualTo(new[] { graph.At(12) }));
        Assert.That(graph.Aggregations, Is.EqualTo(1));
    }

    /// <summary>Rejects structural mutation through an externally retained snapshot.</summary>
    [Test]
    public void ViewCannotWriteIntoThePublishedElementArray()
    {
        var node = new ComposableAttribute(MakeKey(31));
        node.AddElement(new ConstantElement(13));
        var view = (IList<IElement>)node.Elements;
        Assert.Throws<NotSupportedException>(() => view[0] = new ConstantElement(19));
        Assert.That(node.Value, Is.EqualTo(13));
    }

    private sealed class AlternatingInput : IElement
    {
        public event EventHandler? ValueChanged { add { } remove { } }
        public int Reads { get; private set; }
        public float Value => ++this.Reads == 1 ? 13 : float.NaN;
        public AggregateType AggregateType => AggregateType.AddRaw;
    }

    private static AttributeDefinition MakeKey(int i) => new(new Guid(i + 400, 0, 0, new byte[8]), $"s{i}", "");

    private sealed class ExternalInput : IElement
    {
        public event EventHandler? ValueChanged;
        public float Value { get; private set; }
        public AggregateType AggregateType => AggregateType.AddRaw;

        public void Set(float value)
        {
            this.Set(value, this, EventArgs.Empty);
        }

        public void Set(float value, object sender, EventArgs payload)
        {
            this.Value = value;
            this.ValueChanged?.Invoke(sender, payload);
        }
    }

    private sealed class Probe : IElement
    {
        public event EventHandler? ValueChanged { add { } remove { } }
        public int Reads { get; set; }
        public float Value => 0;
        public AggregateType AggregateType
        {
            get
            {
                this.Reads++;
                return AggregateType.AddRaw;
            }
        }
    }

    private sealed class Diamond
    {
        private readonly Probe _probe = new();

        public Diamond()
        {
            var stats = this.Keys.Take(6).Select(key => new StatAttribute(key, 0));
            var edges = new List<AttributeRelationship>();
            int[][] parents = [[0, 1, 2], [2, 3, 4, 5], [6, 7], [7, 6], [8, 9], [9, 8], [10, 11]];
            for (var i = 0; i < parents.Length; i++)
            {
                foreach (var parent in parents[i])
                {
                    edges.Add(new AttributeRelationship(this.Keys[6 + i], 0.75f, this.Keys[parent]));
                }
            }

            this.System = new AttributeSystem(stats, [], edges);
            var final = this.System.GetComposableAttribute(this.Keys[^1])!;
            final.AddElement(this._probe);
            final.ValueChanged += (_, _) => { _ = final.Value; this.Events++; };
            _ = final.Value;
            this._probe.Reads = 0;
        }

        public AttributeDefinition[] Keys { get; } = Enumerable.Range(0, 13).Select(MakeKey).ToArray();
        public AttributeSystem System { get; }
        public int Events { get; private set; }
        public int Aggregations => this._probe.Reads;

        public float At(int i) => this.System[this.Keys[i]];
        public void Set(int i, float value) => this.System[this.Keys[i]] = value;
    }
}
