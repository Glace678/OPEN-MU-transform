// <copyright file="GuildWarScoreTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.GameLogic.GuildWar;

/// <summary>
/// Unit tests for <see cref="GuildWarScore"/>.
/// </summary>
[TestFixture]
public class GuildWarScoreTests
{
    /// <summary>
    /// Verifies normal score increases update the respective guild score and raise only the score property notification.
    /// </summary>
    [Test]
    public void NormalScoreIncreaseUpdatesScoreAndRaisesPropertyChanged()
    {
        var score = new GuildWarScore { MaximumScore = 20 };
        var notifications = new List<string?>();
        score.PropertyChanged += (_, args) => notifications.Add(args.PropertyName);

        score.IncreaseFirstGuildScore();
        score.IncreaseSecondGuildScore(3);

        Assert.That(score.FirstGuildScore, Is.EqualTo(1));
        Assert.That(score.SecondGuildScore, Is.EqualTo(3));
        Assert.That(score.HasEnded, Is.False);
        Assert.That(score.Winners, Is.Null);
        Assert.That(
            notifications,
            Is.EqualTo(new[] { nameof(GuildWarScore.FirstGuildScore), nameof(GuildWarScore.SecondGuildScore) }));
    }

    /// <summary>
    /// Verifies reaching <see cref="GuildWarScore.MaximumScore"/> by the first guild sets <see cref="GuildWarScore.Winners"/>
    /// and raises score notification before <see cref="GuildWarScore.HasEnded"/>.
    /// </summary>
    [Test]
    public void ReachingMaximumScoreByFirstGuildSetsWinnerAndNotifiesInOrder()
    {
        var score = new GuildWarScore { MaximumScore = 5 };
        var notifications = new List<string?>();
        GuildWarTeam? winnerDuringScoreNotification = null;
        score.PropertyChanged += (_, args) =>
        {
            if (args.PropertyName == nameof(GuildWarScore.FirstGuildScore))
            {
                winnerDuringScoreNotification = score.Winners;
            }

            notifications.Add(args.PropertyName);
        };

        score.IncreaseFirstGuildScore(5);

        Assert.That(score.FirstGuildScore, Is.EqualTo(5));
        Assert.That(score.HasEnded, Is.True);
        Assert.That(score.Winners, Is.EqualTo(GuildWarTeam.First));
        Assert.That(winnerDuringScoreNotification, Is.EqualTo(GuildWarTeam.First));
        Assert.That(
            notifications,
            Is.EqualTo(new[] { nameof(GuildWarScore.FirstGuildScore), nameof(GuildWarScore.HasEnded) }));
    }

    /// <summary>
    /// Verifies reaching <see cref="GuildWarScore.MaximumScore"/> by the second guild sets <see cref="GuildWarScore.Winners"/>
    /// and raises score notification before <see cref="GuildWarScore.HasEnded"/>.
    /// </summary>
    [Test]
    public void ReachingMaximumScoreBySecondGuildSetsWinnerAndNotifiesInOrder()
    {
        var score = new GuildWarScore { MaximumScore = 5 };
        var notifications = new List<string?>();
        score.PropertyChanged += (_, args) => notifications.Add(args.PropertyName);

        score.IncreaseSecondGuildScore(5);

        Assert.That(score.SecondGuildScore, Is.EqualTo(5));
        Assert.That(score.HasEnded, Is.True);
        Assert.That(score.Winners, Is.EqualTo(GuildWarTeam.Second));
        Assert.That(
            notifications,
            Is.EqualTo(new[] { nameof(GuildWarScore.SecondGuildScore), nameof(GuildWarScore.HasEnded) }));
    }

    /// <summary>
    /// Verifies further score increases after the war has ended are ignored and do not raise notifications.
    /// </summary>
    [Test]
    public void ScoreIncreaseAfterEndedIsIgnoredAndRaisesNoNotifications()
    {
        var score = new GuildWarScore { MaximumScore = 3 };
        var notifications = new List<string?>();
        score.PropertyChanged += (_, args) => notifications.Add(args.PropertyName);

        score.IncreaseFirstGuildScore(3);
        notifications.Clear();

        var lateNotifications = new List<string?>();
        score.PropertyChanged += (_, args) => lateNotifications.Add(args.PropertyName);

        score.IncreaseFirstGuildScore(2);
        score.IncreaseSecondGuildScore(5);

        Assert.That(score.FirstGuildScore, Is.EqualTo(3));
        Assert.That(score.SecondGuildScore, Is.EqualTo(0));
        Assert.That(score.Winners, Is.EqualTo(GuildWarTeam.First));
        Assert.That(notifications, Is.Empty);
        Assert.That(lateNotifications, Is.Empty);
    }

    /// <summary>
    /// Verifies scores exceeding <see cref="byte.MaxValue"/> are clamped to <see cref="byte.MaxValue"/>.
    /// </summary>
    [Test]
    public void ScoreExceedingByteMaxValueIsClamped()
    {
        var score = new GuildWarScore { MaximumScore = byte.MaxValue };

        score.IncreaseFirstGuildScore(200);
        score.IncreaseFirstGuildScore(100);

        Assert.That(score.FirstGuildScore, Is.EqualTo(byte.MaxValue));
        Assert.That(score.HasEnded, Is.True);
        Assert.That(score.Winners, Is.EqualTo(GuildWarTeam.First));
    }

    /// <summary>
    /// Verifies a zero increment while the war is still active still raises the corresponding score notification.
    /// </summary>
    [Test]
    public void ZeroIncrementWhileActiveStillRaisesScoreNotification()
    {
        var score = new GuildWarScore { MaximumScore = 10 };
        var notifications = new List<string?>();
        score.PropertyChanged += (_, args) => notifications.Add(args.PropertyName);

        score.IncreaseSecondGuildScore(0);

        Assert.That(score.SecondGuildScore, Is.EqualTo(0));
        Assert.That(score.HasEnded, Is.False);
        Assert.That(score.Winners, Is.Null);
        Assert.That(notifications, Is.EqualTo(new[] { nameof(GuildWarScore.SecondGuildScore) }));
    }
}
