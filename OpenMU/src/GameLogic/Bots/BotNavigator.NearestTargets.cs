// <copyright file="BotNavigator.NearestTargets.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Keep up to three nearest eligible attackables without buffering or sorting the full range.
// Entry: Consider from the navigation scan, Pick after all eligible candidates have been seen.
// Collaborators: BotNavigator hunt and event routes.
// Invariant: Distance ties retain enumeration order; a nonempty pick always consumes one draw.
namespace MUnique.OpenMU.GameLogic.Bots;

/// <summary>Keep up to three nearest eligible attackables without buffering or sorting the full range.</summary>
internal sealed partial class BotNavigator
{
    private struct NearestTargets
    {
        private Candidate _first;
        private Candidate _second;
        private Candidate _third;

        internal void Consider(IAttackable target, double distance)
        {
            var candidate = new Candidate(target, distance);
            if (IsCloser(candidate, this._first))
            {
                this._third = this._second;
                this._second = this._first;
                this._first = candidate;
            }
            else if (IsCloser(candidate, this._second))
            {
                this._third = this._second;
                this._second = candidate;
            }
            else if (IsCloser(candidate, this._third))
            {
                this._third = candidate;
            }
        }

        internal readonly IAttackable? Pick(int take)
        {
            if (this._first.Target is null)
            {
                return null;
            }

            var count = 1;
            if (this._second.Target is not null)
            {
                count++;
            }

            if (count < take && this._third.Target is not null)
            {
                count++;
            }

            return Rand.NextInt(0, count) switch
            {
                0 => this._first.Target,
                1 => this._second.Target,
                _ => this._third.Target,
            };
        }

        private static bool IsCloser(Candidate candidate, Candidate incumbent)
            => incumbent.Target is null || candidate.Distance.CompareTo(incumbent.Distance) < 0;

        private readonly record struct Candidate(IAttackable? Target, double Distance);
    }
}
