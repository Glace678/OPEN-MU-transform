// <copyright file="MatchDeadlines.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Derives deadlines from the authored phases, never the count of periodic callbacks.

namespace MUnique.OpenMU.GameLogic.MiniGames;

internal sealed class MatchDeadlines
{
    private static readonly TimeSpan Countdown = TimeSpan.FromSeconds(30);
    private readonly TimeSpan _exitWait;

    internal MatchDeadlines(DateTimeOffset opened, MiniGameDefinition definition)
    {
        this.NextEntranceNotice = opened;
        this.EntranceCloses = opened + definition.EnterDuration.AtLeast(Countdown);
        this.Starts = this.EntranceCloses + Countdown;
        this.Ends = this.Starts + definition.GameDuration.AtLeast(Countdown);
        this._exitWait = (definition.ExitDuration - Countdown).AtLeast(Countdown);
    }

    internal DateTimeOffset NextEntranceNotice { get; set; }

    internal DateTimeOffset EntranceCloses { get; }

    internal DateTimeOffset Starts { get; }

    internal DateTimeOffset Ends { get; }

    internal DateTimeOffset LastUpdate { get; set; }

    internal DateTimeOffset ExitNotice { get; private set; }

    internal DateTimeOffset ExitCloses { get; private set; }

    internal bool ExitNoticeSent { get; set; }

    internal void StartExit(DateTimeOffset stopped)
    {
        this.ExitNotice = stopped + this._exitWait;
        this.ExitCloses = this.ExitNotice + Countdown;
    }
}
