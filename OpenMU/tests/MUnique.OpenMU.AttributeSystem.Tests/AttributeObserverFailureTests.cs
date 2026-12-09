// <copyright file="AttributeObserverFailureTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// A user callback may fail, but it cannot leave another cached branch at the producer's previous value.
namespace MUnique.OpenMU.AttributeSystem.Tests;

using System.Runtime.CompilerServices;

/// <summary>Exercises ordinary observer failures through the public mutable element.</summary>
[TestFixture]
public class AttributeObserverFailureTests
{
    /// <summary>A failed observer must not skip invalidation of an already cached sibling.</summary>
    [Test]
    public void ObserverFailureDoesNotLeaveSiblingCacheStale()
    {
        var input = new SimpleElement(5, AggregateType.AddRaw);
        var first = Compose(input);
        var sibling = Compose(input);
        Assert.That(sibling.Value, Is.EqualTo(5));
        var expected = new InvalidOperationException("controlled observer failure");
        first.ValueChanged += (_, _) => ThrowObserver(expected);
        var siblingNotifications = 0;
        sibling.ValueChanged += (_, _) => siblingNotifications++;

        var failure = Assert.Throws<InvalidOperationException>(() => input.Value = 9);

        Assert.That(failure, Is.SameAs(expected));
        Assert.That(failure!.StackTrace, Does.Contain(nameof(ThrowObserver)));
        Assert.That(input.Value, Is.EqualTo(9));
        Assert.That(first.Value, Is.EqualTo(9));
        Assert.That(sibling.Value, Is.EqualTo(9));
        Assert.That(siblingNotifications, Is.EqualTo(1));
    }

    /// <summary>The same requirement holds across several lazy cached descendants.</summary>
    [Test]
    public void ObserverFailureDoesNotSkipAnotherDescendantTree()
    {
        var input = new SimpleElement(3, AggregateType.AddRaw);
        var first = Compose(Compose(input));
        var other = Compose(Compose(input));
        Assert.That(other.Value, Is.EqualTo(3));
        first.ValueChanged += (_, _) => throw new InvalidOperationException("first branch");

        Assert.Throws<InvalidOperationException>(() => input.Value = 17);

        Assert.That(other.Value, Is.EqualTo(17));
        Assert.That(first.Value, Is.EqualTo(17));
    }

    /// <summary>All branches finish, while the original first exception remains the API result.</summary>
    [Test]
    public void MultipleObserverFailuresPreserveFirstExceptionAndNotificationOrder()
    {
        var input = new SimpleElement(2, AggregateType.AddRaw);
        var first = Compose(input);
        var second = Compose(input);
        var firstFailure = new InvalidOperationException("first");
        var notifications = new List<string>();
        first.ValueChanged += (_, _) =>
        {
            notifications.Add("first");
            ThrowObserver(firstFailure);
        };
        second.ValueChanged += (_, _) =>
        {
            notifications.Add("second");
            throw new InvalidOperationException("second");
        };
        input.ValueChanged += (_, _) => notifications.Add("producer");

        var failure = Assert.Throws<InvalidOperationException>(() => input.Value = 7);

        Assert.That(failure, Is.SameAs(firstFailure));
        Assert.That(notifications, Is.EqualTo(new[] { "first", "second", "producer" }));
        Assert.That(first.Value, Is.EqualTo(7));
        Assert.That(second.Value, Is.EqualTo(7));
    }

    /// <summary>The normal mutation path still creates no per-update failure records.</summary>
    [Test]
    public void SuccessfulPropagationRemainsAllocationFree()
    {
        var input = new SimpleElement(0, AggregateType.AddRaw);
        var leaf = Compose(Compose(input));
        _ = Compose(input);
        for (var index = 1; index <= 1000; index++)
        {
            input.Value = index;
        }

        var allocatedBefore = GC.GetAllocatedBytesForCurrentThread();
        for (var index = 1001; index <= 11000; index++)
        {
            input.Value = index;
        }

        var allocated = GC.GetAllocatedBytesForCurrentThread() - allocatedBefore;
        Assert.That(allocated, Is.Zero);
        Assert.That(leaf.Value, Is.EqualTo(11000));
    }

    private static ComposableAttribute Compose(IElement input)
    {
        var definition = new AttributeDefinition(Guid.NewGuid(), "Observer test", string.Empty);
        var attribute = new ComposableAttribute(definition);
        attribute.AddElement(input);
        return attribute;
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void ThrowObserver(Exception exception) => throw exception;
}
