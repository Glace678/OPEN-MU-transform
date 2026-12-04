// <copyright file="SoloTides.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

/// <summary>
/// Shared policy for the Season 6 solo campaign. The marker is installed after all legacy
/// configuration updates, so servers running another gameplay profile retain their original rules.
/// </summary>
public static class SoloTides
{
    /// <summary>The persistent configuration attribute for version 1 of the solo campaign.</summary>
    public static readonly Guid ProfileAttributeId = new("550fc04e-d826-4936-ad0c-300c05a25960");

    /// <summary>Determines whether a game configuration runs the solo campaign.</summary>
    /// <param name="configuration">The active configuration, if available.</param>
    /// <returns><c>true</c> if both solo and the solo campaign are installed.</returns>
    public static bool IsEnabled(GameConfiguration? configuration) =>
        configuration is { GlobalBaseAttributeValues: { } values }
        && values.Any(v => v.Definition?.Id == ProfileAttributeId && v.Value == 1)
        && values.Any(v => v.Definition?.Id == SoloBalance.ProfileAttributeId && v.Value >= 1);

    /// <summary>Uses a modest opening allocation and one extra point per level in the later campaign.</summary>
    internal static int PointsForLevel(int reachedLevel) => reachedLevel < 2 ? 0 : reachedLevel < 50 ? 4 : 5;

    /// <summary>Gets the same award total when generating a character at a later level.</summary>
    internal static int PointsFromLevels(int fromLevel, int toLevel)
    {
        var start = Math.Max(1, fromLevel);
        var end = Math.Max(start, toLevel);
        var early = Math.Max(0, Math.Min(end, 49) - start);
        return (early * 4) + ((end - start - early) * 5);
    }

    /// <summary>Calculates the class bits understood by both the character-list packet and the creation action.</summary>
    /// <param name="configuration">The active configuration.</param>
    /// <param name="account">The account choosing a class.</param>
    /// <returns>The combined class bits, without altering the account's saved unlocks.</returns>
    public static byte GetCreationUnlockFlags(GameConfiguration configuration, Account account)
    {
        var classes = IsEnabled(configuration)
            ? configuration.CharacterClasses.Where(c => c.CanGetCreated && c.HomeMap is not null)
            : account.UnlockedCharacterClasses ?? Enumerable.Empty<CharacterClass>();
        byte flags = 0;
        foreach (var characterClass in classes)
        {
            flags = (byte)(flags | characterClass.CreationAllowedFlag);
        }

        return flags;
    }
}
