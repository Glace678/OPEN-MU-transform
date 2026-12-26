// <copyright file="PersistenceAdapterRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Collections.Specialized;
using System.IO;
using System.Text;
using System.Text.Json.Serialization;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.Json;

/// <summary>
/// Regression tests for persistence JSON reference resolution and collection/dictionary adapters (OMU-07).
/// </summary>
[TestFixture]
public class PersistenceAdapterRegressionTests
{
    /// <summary>
    /// Verifies duplicate references in <c>Raw*</c> and <c>Joined*</c> arrays are deduplicated.
    /// </summary>
    [Test]
    public void ReferenceResolvingConverterDeduplicatesRawAndJoinedReferences()
    {
        var containerId = Guid.NewGuid();
        var item1Id = Guid.NewGuid();
        var item2Id = Guid.NewGuid();
        var json = $$"""
            {
              "$id": "{{containerId}}",
              "RawItems": [
                { "$id": "{{item1Id}}", "Name": "First" },
                { "$ref": "{{item1Id}}" },
                { "$id": "{{item2Id}}", "Name": "Second" },
                { "$ref": "{{item2Id}}" }
              ],
              "LinkedItems": [
                { "$ref": "{{item1Id}}" },
                { "$ref": "{{item1Id}}" },
                { "$ref": "{{item2Id}}" }
              ]
            }
            """;

        var deserializer = new JsonObjectDeserializer();
        using var stream = new MemoryStream(Encoding.UTF8.GetBytes(json));
        var container = deserializer.Deserialize<TestContainer>(stream, new IdReferenceHandler());

        Assert.That(container, Is.Not.Null);
        Assert.That(container!.RawItems, Has.Count.EqualTo(2));
        Assert.That(container.RawItems.Select(i => i.Id), Is.EqualTo(new[] { item1Id, item2Id }));
        Assert.That(container.LinkedItems, Has.Count.EqualTo(2));
        Assert.That(container.LinkedItems.Select(i => ((TestChild)i).Id), Is.EqualTo(new[] { item1Id, item2Id }));
        Assert.That(container.RawItems[0], Is.SameAs(container.LinkedItems.First()));
    }

    /// <summary>
    /// Verifies circular <c>$ref</c> placeholders and pre-populated collections preserve deduplication.
    /// </summary>
    [Test]
    public void ReferenceResolvingConverterDeduplicatesCircularAndPrePopulatedCollections()
    {
        var parentId = Guid.NewGuid();
        var childId = Guid.NewGuid();
        var json = $$"""
            {
              "$id": "{{childId}}",
              "Name": "Child",
              "Parent": {
                "$id": "{{parentId}}",
                "RawItems": [
                  { "$ref": "{{childId}}" },
                  { "$ref": "{{childId}}" }
                ]
              }
            }
            """;

        var referenceHandler = new IdReferenceHandler();
        var prePopulatedParent = new TestContainer { Id = parentId };
        var prePopulatedChild = new TestChild { Id = childId, Name = "Initial" };
        prePopulatedParent.RawItems.Add(prePopulatedChild);
        using var scope = referenceHandler.BeginScope();
        var resolver = referenceHandler.CreateResolver();
        resolver.AddReference(parentId.ToString(), prePopulatedParent);
        resolver.AddReference(childId.ToString(), prePopulatedChild);

        var deserializer = new JsonObjectDeserializer();
        using var stream = new MemoryStream(Encoding.UTF8.GetBytes(json));
        var resolvedChild = deserializer.Deserialize<TestChild>(stream, referenceHandler);

        Assert.That(resolvedChild, Is.SameAs(prePopulatedChild));
        Assert.That(resolvedChild!.Parent, Is.SameAs(prePopulatedParent));
        Assert.That(prePopulatedParent.RawItems, Has.Count.EqualTo(1));
        Assert.That(prePopulatedParent.RawItems[0], Is.SameAs(prePopulatedChild));
    }

    /// <summary>
    /// Verifies <see cref="DictionaryAdapter{TKey, TClass, TPersistent}.ContainsKey"/> and <c>CopyTo</c>.
    /// </summary>
    [Test]
    public void DictionaryAdapterContainsKeyAndCopyToWorkAndValidateBounds()
    {
        var item1 = new TestChild { Id = Guid.NewGuid(), Name = "One" };
        var item2 = new TestChild { Id = Guid.NewGuid(), Name = "Two" };
        var inner = new Dictionary<int, TestChild> { [1] = item1, [2] = item2 };
        var adapter = new DictionaryAdapter<int, TestChildBase, TestChild>(inner);

        Assert.That(adapter.ContainsKey(1), Is.True);
        Assert.That(adapter.ContainsKey(2), Is.True);
        Assert.That(adapter.ContainsKey(99), Is.False);

        var target = new KeyValuePair<int, TestChildBase>[4];
        adapter.CopyTo(target, 1);
        Assert.That(target[0], Is.EqualTo(default(KeyValuePair<int, TestChildBase>)));
        Assert.That(target[1], Is.EqualTo(new KeyValuePair<int, TestChildBase>(1, item1)));
        Assert.That(target[2], Is.EqualTo(new KeyValuePair<int, TestChildBase>(2, item2)));

        Assert.Throws<ArgumentNullException>(() => adapter.CopyTo(null!, 0));
        Assert.Throws<ArgumentOutOfRangeException>(() => adapter.CopyTo(target, -1));
        Assert.Throws<ArgumentException>(() => adapter.CopyTo(new KeyValuePair<int, TestChildBase>[1], 0));
        Assert.Throws<ArgumentException>(() => adapter.CopyTo(target, 3));
    }

    /// <summary>
    /// Verifies <see cref="CollectionAdapter{TClass, TEfCore}"/> skips unsubscribed event allocations
    /// and delivers exact payloads when subscribed.
    /// </summary>
    [Test]
    public void CollectionAdapterFiresExpectedEventsAndEnumeratesDirectly()
    {
        var raw = new List<TestChild>();
        var adapter = new TrackingCollectionAdapter(raw);
        var first = new TestChild { Id = Guid.NewGuid(), Name = "A" };
        var second = new TestChild { Id = Guid.NewGuid(), Name = "B" };

        adapter.Add(first);
        adapter.Remove(first);
        adapter.Add(first);
        adapter.Clear();
        Assert.That(adapter.OnCollectionChangedCalls, Is.EqualTo(0));

        var events = new List<NotifyCollectionChangedEventArgs>();
        adapter.CollectionChanged += (_, args) => events.Add(args);

        adapter.Add(first);
        adapter.Add(second);
        Assert.That(adapter.ToList(), Is.EqualTo(new TestChildBase[] { first, second }));
        Assert.That(adapter.Remove(first), Is.True);
        adapter.Clear();

        Assert.That(adapter.OnCollectionChangedCalls, Is.EqualTo(4));
        Assert.That(events[0].Action, Is.EqualTo(NotifyCollectionChangedAction.Add));
        Assert.That(events[0].NewItems, Is.EquivalentTo(new[] { first }));
        Assert.That(events[2].Action, Is.EqualTo(NotifyCollectionChangedAction.Remove));
        Assert.That(events[2].OldItems, Is.EquivalentTo(new[] { first }));
        Assert.That(events[3].Action, Is.EqualTo(NotifyCollectionChangedAction.Reset));
    }

    /// <summary>
    /// Verifies <see cref="ListAdapter{TClass, TEfCore}"/> skips unsubscribed event allocations
    /// and delivers exact Replace, Add, and Remove payloads when subscribed.
    /// </summary>
    [Test]
    public void ListAdapterFiresExpectedEventsAndSkipsWhenUnsubscribed()
    {
        var raw = new List<TestChild>();
        var adapter = new TrackingListAdapter(raw);
        var first = new TestChild { Id = Guid.NewGuid(), Name = "A" };
        var second = new TestChild { Id = Guid.NewGuid(), Name = "B" };

        adapter.Insert(0, first);
        adapter[0] = second;
        adapter.RemoveAt(0);
        Assert.That(adapter.OnCollectionChangedCalls, Is.EqualTo(0));

        var events = new List<NotifyCollectionChangedEventArgs>();
        adapter.CollectionChanged += (_, args) => events.Add(args);

        adapter.Insert(0, first);
        adapter[0] = second;
        adapter.RemoveAt(0);

        Assert.That(adapter.OnCollectionChangedCalls, Is.EqualTo(3));
        Assert.That(events[0].Action, Is.EqualTo(NotifyCollectionChangedAction.Add));
        Assert.That(events[0].NewStartingIndex, Is.EqualTo(0));
        Assert.That(events[0].NewItems, Is.EquivalentTo(new[] { first }));
        Assert.That(events[1].Action, Is.EqualTo(NotifyCollectionChangedAction.Replace));
        Assert.That(events[1].NewItems, Is.EquivalentTo(new[] { second }));
        Assert.That(events[1].OldItems, Is.EquivalentTo(new[] { first }));
        Assert.That(events[2].Action, Is.EqualTo(NotifyCollectionChangedAction.Remove));
        Assert.That(events[2].OldStartingIndex, Is.EqualTo(0));
        Assert.That(events[2].OldItems, Is.EquivalentTo(new[] { second }));
    }

    /// <summary>
    /// Verifies <see cref="ManyToManyCollectionAdapter{T, TJoin}.Contains"/> and <c>CopyTo</c>.
    /// </summary>
    [Test]
    public void ManyToManyCollectionAdapterContainsAndCopyToWorkAndValidateBounds()
    {
        var item1 = new TestChild { Id = Guid.NewGuid(), Name = "One" };
        var item2 = new TestChild { Id = Guid.NewGuid(), Name = "Two" };
        var missing = new TestChild { Id = Guid.NewGuid(), Name = "Missing" };
        var raw = new List<TestJoin> { new() { Target = item1 }, new() { Target = item2 } };
        var adapter = new ManyToManyCollectionAdapter<TestChildBase, TestJoin>(
            raw,
            join => join.Target!,
            entity => new TestJoin { Target = (TestChild)entity });

        Assert.That(adapter.Contains(item1), Is.True);
        Assert.That(adapter.Contains(item2), Is.True);
        Assert.That(adapter.Contains(missing), Is.False);

        var target = new TestChildBase[4];
        adapter.CopyTo(target, 1);
        Assert.That(target[0], Is.Null);
        Assert.That(target[1], Is.SameAs(item1));
        Assert.That(target[2], Is.SameAs(item2));
        Assert.That(target[3], Is.Null);

        Assert.Throws<ArgumentNullException>(() => adapter.CopyTo(null!, 0));
        Assert.Throws<ArgumentOutOfRangeException>(() => adapter.CopyTo(target, -1));
        Assert.Throws<ArgumentException>(() => adapter.CopyTo(new TestChildBase[1], 0));
        Assert.Throws<ArgumentException>(() => adapter.CopyTo(target, 3));
    }

    private class TestChildBase
    {
        public string Name { get; set; } = string.Empty;
    }

    private sealed class TestChild : TestChildBase, IIdentifiable
    {
        public Guid Id { get; set; }

        public TestContainer? Parent { get; set; }
    }

    private sealed class TestJoin
    {
        public TestChild? Target { get; set; }
    }

    private sealed class TestContainer : IIdentifiable
    {
        private ICollection<TestChildBase>? _linkedItems;

        public Guid Id { get; set; }

        public IList<TestChild> RawItems { get; } = new List<TestChild>();

        public ICollection<TestJoin> JoinedLinkedItems { get; } = new List<TestJoin>();

        public ICollection<TestChildBase> LinkedItems =>
            this._linkedItems ??= new ManyToManyCollectionAdapter<TestChildBase, TestJoin>(
                this.JoinedLinkedItems,
                join => join.Target!,
                item => new TestJoin { Target = (TestChild)item });
    }

    private sealed class TrackingCollectionAdapter(ICollection<TestChild> rawCollection)
        : CollectionAdapter<TestChildBase, TestChild>(rawCollection)
    {
        public int OnCollectionChangedCalls { get; private set; }

        protected override void OnCollectionChanged(NotifyCollectionChangedEventArgs args)
        {
            this.OnCollectionChangedCalls++;
            base.OnCollectionChanged(args);
        }
    }

    private sealed class TrackingListAdapter(IList<TestChild> rawList)
        : ListAdapter<TestChildBase, TestChild>(rawList)
    {
        public int OnCollectionChangedCalls { get; private set; }

        protected override void OnCollectionChanged(NotifyCollectionChangedEventArgs args)
        {
            this.OnCollectionChangedCalls++;
            base.OnCollectionChanged(args);
        }
    }
}
