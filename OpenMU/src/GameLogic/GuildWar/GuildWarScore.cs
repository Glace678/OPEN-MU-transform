// <copyright file="GuildWarScore.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.GuildWar;

using System.ComponentModel;

/// <summary>
/// The score of a guild war.
/// </summary>
/// <seealso cref="System.ComponentModel.INotifyPropertyChanged" />
public class GuildWarScore : INotifyPropertyChanged
{
    private readonly object _scoreLock = new();

    private uint _firstGuildScore;

    private uint _secondGuildScore;

    /// <summary>
    /// Occurs when a property value changes.
    /// </summary>
    public event PropertyChangedEventHandler? PropertyChanged;

    /// <summary>
    /// Gets the name of the first guild.
    /// </summary>
    public string FirstGuildName { get; init; } = string.Empty;

    /// <summary>
    /// Gets the name of the second guild.
    /// </summary>
    public string SecondGuildName { get; init; } = string.Empty;

    /// <summary>
    /// Gets the score of the first guild.
    /// </summary>
    public byte FirstGuildScore => (byte)Math.Min(byte.MaxValue, this._firstGuildScore);

    /// <summary>
    /// Gets the score of the second guild.
    /// </summary>
    public byte SecondGuildScore => (byte)Math.Min(byte.MaxValue, this._secondGuildScore);

    /// <summary>
    /// Gets a value indicating whether the guild war has ended.
    /// </summary>
    public bool HasEnded => this._firstGuildScore >= this.MaximumScore || this._secondGuildScore >= this.MaximumScore;

    /// <summary>
    /// Gets the maximum score.
    /// </summary>
    public byte MaximumScore { get; init; }

    /// <summary>
    /// Gets the winners of the guild war.
    /// </summary>
    public GuildWarTeam? Winners { get; private set; }

    /// <summary>
    /// Increases the score of the first guild.
    /// </summary>
    /// <param name="value">The value.</param>
    public void IncreaseFirstGuildScore(byte value = 1)
        => this.IncreaseScore(ref this._firstGuildScore, GuildWarTeam.First, nameof(this.FirstGuildScore), value);

    /// <summary>
    /// Increases the score of the second guild.
    /// </summary>
    /// <param name="value">The value.</param>
    public void IncreaseSecondGuildScore(byte value = 1)
        => this.IncreaseScore(ref this._secondGuildScore, GuildWarTeam.Second, nameof(this.SecondGuildScore), value);

    private void IncreaseScore(ref uint targetScore, GuildWarTeam team, string scorePropertyName, byte value)
    {
        PropertyChangedEventHandler? handler;
        bool endedNow;
        lock (this._scoreLock)
        {
            if (this.HasEnded)
            {
                return;
            }

            targetScore += value;
            handler = this.PropertyChanged;
            endedNow = this.HasEnded;
            if (endedNow)
            {
                this.Winners = team;
                this.PropertyChanged = null;
            }
        }

        handler?.Invoke(this, new PropertyChangedEventArgs(scorePropertyName));
        if (endedNow)
        {
            handler?.Invoke(this, new PropertyChangedEventArgs(nameof(this.HasEnded)));
        }
    }
}
