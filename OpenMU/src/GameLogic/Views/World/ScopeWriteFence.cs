// <copyright file="ScopeWriteFence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// A queued write can outlive the recipient's map. Recheck the immutable map/generation stamp under the writer lock.
// Only scope-generated packets inherit a stamp; nested sends to other connections remain independent.
namespace MUnique.OpenMU.GameLogic.Views.World;

using System.Threading;

internal sealed class ScopeWriteFence(
    IWorldObserver recipient,
    ScopeMailbox mailbox,
    GameMap? map,
    BucketAreaOfInterestManager? origin,
    long binding,
    long generation)
{
    private static readonly AsyncLocal<ScopeWriteFence?> Active = new();

    internal static IWorldObserver? StaleRecipient
    {
        get
        {
            var current = Active.Value;
            return current is not null && !current.Valid ? current.Recipient : null;
        }
    }

    private IWorldObserver Recipient => recipient;

    private bool Valid => mailbox.Generation == generation
        && (origin is null || (mailbox.Owns(origin) && mailbox.Binding == binding))
        && (map is null || recipient is not Player player || ReferenceEquals(player.CurrentMap, map));

    internal bool Matches(ScopeNotice notice, long revision)
        => generation == revision
            && binding == notice.Binding
            && ReferenceEquals(notice.Map, map)
            && ReferenceEquals(notice.Origin, origin);

    internal Restore Enter()
    {
        var prior = Active.Value;
        Active.Value = this;
        return new(prior);
    }

    internal readonly struct Restore(ScopeWriteFence? prior) : IDisposable
    {
        public void Dispose() => Active.Value = prior;
    }
}
