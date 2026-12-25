// <copyright file="ProfileFlagCache.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Collections.Specialized;
using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;

/// <summary>
/// Caches gameplay profile enablement flags per <see cref="GameConfiguration"/> instance
/// with automatic invalidation when observable global base attribute collections change.
/// </summary>
/// <remarks>
/// Collaborators: <see cref="BalanceV1"/>, <see cref="SoloBalance"/>, <see cref="SoloTides"/>,
/// and <see cref="GameContext"/> configuration reload.
/// Invariants: Never retains a strong reference to <see cref="GameConfiguration"/>; preserves exact
/// marker predicates and invalidates immediately on CollectionChanged, collection replacement, or explicit Invalidate.
/// </remarks>
internal static class ProfileFlagCache
{
    private static readonly ConditionalWeakTable<GameConfiguration, CacheEntry> Cache = new();

    /// <summary>
    /// Bit flags representing enabled gameplay profiles for a configuration.
    /// </summary>
    [Flags]
    internal enum ProfileFlags : byte
    {
        /// <summary>No gameplay profile is enabled.</summary>
        None = 0,

        /// <summary>The balance-v1 profile is enabled.</summary>
        BalanceV1 = 1 << 0,

        /// <summary>The solo balance profile is enabled.</summary>
        SoloBalance = 1 << 1,

        /// <summary>The solo tides campaign profile is enabled (requires SoloBalance).</summary>
        SoloTides = 1 << 2,
    }

    /// <summary>Gets whether the balance-v1 profile is enabled for the configuration.</summary>
    /// <param name="configuration">The game configuration.</param>
    /// <returns><c>true</c> if balance-v1 is enabled.</returns>
    public static bool IsBalanceV1Enabled(GameConfiguration? configuration) =>
        (GetFlags(configuration) & ProfileFlags.BalanceV1) != 0;

    /// <summary>Gets whether the solo balance profile is enabled for the configuration.</summary>
    /// <param name="configuration">The game configuration.</param>
    /// <returns><c>true</c> if solo balance is enabled.</returns>
    public static bool IsSoloBalanceEnabled(GameConfiguration? configuration) =>
        (GetFlags(configuration) & ProfileFlags.SoloBalance) != 0;

    /// <summary>Gets whether the solo tides campaign profile is enabled for the configuration.</summary>
    /// <param name="configuration">The game configuration.</param>
    /// <returns><c>true</c> if solo tides is enabled.</returns>
    public static bool IsSoloTidesEnabled(GameConfiguration? configuration) =>
        (GetFlags(configuration) & ProfileFlags.SoloTides) != 0;

    /// <summary>Invalidates any cached profile flags for the specified configuration.</summary>
    /// <param name="configuration">The game configuration to invalidate.</param>
    public static void Invalidate(GameConfiguration? configuration)
    {
        if (configuration is not null && Cache.TryGetValue(configuration, out var entry))
        {
            entry.Invalidate();
        }
    }

    /// <summary>Resolves all gameplay profile flags for the configuration.</summary>
    /// <param name="configuration">The game configuration.</param>
    /// <returns>The resolved profile flags.</returns>
    internal static ProfileFlags GetFlags(GameConfiguration? configuration)
    {
        if (configuration?.GlobalBaseAttributeValues is not { } values)
        {
            return ProfileFlags.None;
        }

        // Non-observable collections (such as plain List<T> in mocks) cannot notify on mutation,
        // so evaluate directly without caching to avoid stale reads.
        if (values is not INotifyCollectionChanged observable)
        {
            return Evaluate(values);
        }

        var entry = Cache.GetOrCreateValue(configuration);
        return entry.GetOrCompute(values, observable);
    }

    private static ProfileFlags Evaluate(ICollection<ConstValueAttribute> values)
    {
        var flags = ProfileFlags.None;
        var hasSoloTidesMarker = false;

        if (values is List<ConstValueAttribute> list)
        {
            for (var index = 0; index < list.Count; index++)
            {
                ApplyAttribute(list[index], ref flags, ref hasSoloTidesMarker);
            }
        }
        else if (values is IList<ConstValueAttribute> indexedList)
        {
            for (var index = 0; index < indexedList.Count; index++)
            {
                ApplyAttribute(indexedList[index], ref flags, ref hasSoloTidesMarker);
            }
        }
        else
        {
            foreach (var attribute in values)
            {
                ApplyAttribute(attribute, ref flags, ref hasSoloTidesMarker);
            }
        }

        if (hasSoloTidesMarker && (flags & ProfileFlags.SoloBalance) != 0)
        {
            flags |= ProfileFlags.SoloTides;
        }

        return flags;
    }

    private static void ApplyAttribute(
        ConstValueAttribute? attribute,
        ref ProfileFlags flags,
        ref bool hasSoloTidesMarker)
    {
        if (attribute?.Definition is not { } definition)
        {
            return;
        }

        var attributeId = definition.Id;
        if (attributeId == BalanceV1.ProfileAttributeId && attribute.Value >= 1)
        {
            flags |= ProfileFlags.BalanceV1;
        }
        else if (attributeId == SoloBalance.ProfileAttributeId && attribute.Value >= 1)
        {
            flags |= ProfileFlags.SoloBalance;
        }
        else if (attributeId == SoloTides.ProfileAttributeId && attribute.Value == 1)
        {
            hasSoloTidesMarker = true;
        }
    }

    private sealed class CacheEntry
    {
        private readonly object _syncRoot = new();
        private INotifyCollectionChanged? _subscribedCollection;
        private long _changeVersion;
        private long _cachedVersion = -1;
        private byte _cachedFlags;

        public void Invalidate()
        {
            Interlocked.Increment(ref this._changeVersion);
        }

        public ProfileFlags GetOrCompute(
            ICollection<ConstValueAttribute> values,
            INotifyCollectionChanged observable)
        {
            var version = Interlocked.Read(ref this._changeVersion);
            if (ReferenceEquals(Volatile.Read(ref this._subscribedCollection), observable)
                && Interlocked.Read(ref this._cachedVersion) == version)
            {
                var cached = (ProfileFlags)Volatile.Read(ref this._cachedFlags);
                if (Interlocked.Read(ref this._changeVersion) == version)
                {
                    return cached;
                }
            }

            return this.Recompute(values, observable);
        }

        private ProfileFlags Recompute(
            ICollection<ConstValueAttribute> values,
            INotifyCollectionChanged observable)
        {
            lock (this._syncRoot)
            {
                this.EnsureSubscribed(observable);

                var versionBefore = Interlocked.Read(ref this._changeVersion);
                if (Interlocked.Read(ref this._cachedVersion) == versionBefore)
                {
                    return (ProfileFlags)Volatile.Read(ref this._cachedFlags);
                }

                var computed = Evaluate(values);
                Volatile.Write(ref this._cachedFlags, (byte)computed);
                if (Interlocked.Read(ref this._changeVersion) == versionBefore)
                {
                    Interlocked.Exchange(ref this._cachedVersion, versionBefore);
                }

                return computed;
            }
        }

        private void EnsureSubscribed(INotifyCollectionChanged observable)
        {
            if (ReferenceEquals(this._subscribedCollection, observable))
            {
                return;
            }

            if (this._subscribedCollection is not null)
            {
                this._subscribedCollection.CollectionChanged -= this.OnCollectionChanged;
            }

            Interlocked.Exchange(ref this._cachedVersion, -1);
            Interlocked.Increment(ref this._changeVersion);
            observable.CollectionChanged += this.OnCollectionChanged;
            Volatile.Write(ref this._subscribedCollection, observable);
        }

        private void OnCollectionChanged(object? sender, NotifyCollectionChangedEventArgs e)
        {
            Interlocked.Increment(ref this._changeVersion);
        }
    }
}
