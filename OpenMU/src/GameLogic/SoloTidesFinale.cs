// <copyright file="SoloTidesFinale.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.NPC;

/// <summary>
/// Defines the actual solo finish, killing the existing Selupan encounter, not reaching a
/// number in the level UI. The saved mark has no combat effect and does not mint currency.
/// </summary>
public static class SoloTidesFinale
{
    /// <summary>The per-character completion attribute in the existing stat persistence model.</summary>
    public static readonly Guid CompletionAttributeId = new("2d1d0927-c3e6-44a1-ac98-c25b4c5c0ae4");

    /// <summary>Gets the canonical monster number of Selupan.</summary>
    public const short BossNumber = 459;

    /// <summary>Gets the map number of the real boss chamber.</summary>
    public const short ChamberMapNumber = 58;

    /// <summary>Checks the stored first-clear mark, independent of levels or account alts.</summary>
    /// <param name="character">The character to inspect.</param>
    /// <returns>Whether this character has finished the campaign.</returns>
    public static bool IsCompleted(Character character) =>
        character.Attributes.Any(a => a.Definition?.Id == CompletionAttributeId && a.Value >= 1);

    /// <summary>Persists and announces the first clear for the killer or a legitimate owned summon.</summary>
    /// <param name="player">The own-character recipient resolved by the existing hit-notification path.</param>
    /// <param name="character">The character selected when the kill was processed.</param>
    /// <param name="killed">The defeated encounter.</param>
    internal static async ValueTask RecordAfterKillAsync(Player player, Character character, AttackableNpcBase killed)
    {
        // The combat budget is assigned only on an automatic spawn in the actual chamber. No
        // arbitrary monster with the same number, GM-spawned target, or training dummy qualifies.
        if (killed is not Monster { FinaleBudget: { IsFinalBoss: true } } || killed.IsAlive || killed.IsSummonedMonster
            || player.IsTemplatePlayer || player is Offline.OfflinePlayer
            || player.Account is null || player.CurrentMiniGame is not null || player.CurrentMap != killed.CurrentMap)
        {
            return;
        }

        var committed = await TryRecordAsync(player, character).ConfigureAwait(false);
        if (committed)
        {
            var message = player.Culture.TwoLetterISOLanguageName == "zh"
                ? "潮汐远征已通关：你击败了 Selupan。大师成长为可选内容。"
                : "Solo campaign complete: Selupan is defeated. Master progression is optional.";
            await player.ShowBlueMessageAsync(message).ConfigureAwait(false);
        }
    }

    /// <summary>Writes exactly one mark on the active character through its normal save lock.</summary>
    /// <param name="player">The active owner of the character.</param>
    /// <param name="character">The character which earned the progress.</param>
    /// <returns>Whether a new correct mark was persisted by this call.</returns>
    internal static ValueTask<bool> TryRecordAsync(Player player, Character character) =>
        player.RunPersistenceExclusiveAsync(async () =>
        {
            var configuration = player.GameContext.Configuration;
            if (!SoloTides.IsEnabled(configuration) || !ReferenceEquals(character, player.SelectedCharacter)
                || IsCompleted(character)
                || configuration.Attributes.FirstOrDefault(a => a.Id == CompletionAttributeId) is not { } definition)
            {
                return false;
            }

            var mark = player.PersistenceContext.CreateNew<StatAttribute>(definition, 1f);
            character.Attributes.Add(mark);
            try
            {
                if (await player.SaveProgressAsync().ConfigureAwait(false))
                {
                    return true;
                }
            }
            catch (Exception exception)
            {
                player.Logger.LogWarning(exception, "The solo campaign completion marker could not be saved.");
            }

            // A failed save must not send a completed message or consume the next legitimate clear.
            character.Attributes.Remove(mark);
            player.PersistenceContext.Detach(mark);
            return false;
        });
}
