// <copyright file="SummonPartySkillPlugin.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

using System.Runtime.InteropServices;
using System.Threading;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// The summon skill action for Dark Lord.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.SummonPartySkillPlugin_Name),
    Description = nameof(PlugInResources.SummonPartySkillPlugin_Description), ResourceType = typeof(PlugInResources))]
[Guid("44e34497-c9e1-4c15-9388-589dfa3fa820")]
public class SummonPartySkillPlugin : TargetedSkillPluginBase
{
    private static readonly int CountdownSeconds = 5;

    /// <inheritdoc />
    public override short Key => 63;

    /// <inheritdoc />
    public override async ValueTask PerformSkillAsync(Player player, IAttackable target, ushort skillId)
    {
        var skillEntry = player.SkillList?.GetSkill(skillId);
        if (skillEntry?.Skill is not { } skill || !this.CanPlayerSummon(player))
        {
            return;
        }

        var cancellationTokenSource = new SkillCancellationTokenSource();
        if (!player.TryClaimSkillCancelTokenSource(cancellationTokenSource))
        {
            cancellationTokenSource.Dispose();
            return;
        }

        try
        {
            if (!this.CanPlayerSummon(player) || !await player.TryConsumeForSkillAsync(skillEntry).ConfigureAwait(false))
            {
                player.ReleaseSkillCancelTokenSource(cancellationTokenSource);
                return;
            }

            await player.ForEachWorldObserverAsync<IShowSkillAnimationPlugIn>(p => p.ShowSkillAnimationAsync(player,
                player, skill.Number, true), true).ConfigureAwait(false);
        }
        catch
        {
            player.ReleaseSkillCancelTokenSource(cancellationTokenSource);
            throw;
        }

        _ = Task.Run(() => this.RunSummonPartyAsync(player, cancellationTokenSource));
    }

    private async ValueTask RunSummonPartyAsync(Player player, SkillCancellationTokenSource cancellationTokenSource)
    {
        try
        {
            var cancellationToken = cancellationTokenSource.Token;
            if (player.Party is not { } party)
            {
                return;
            }

            var targetPlayers = party.PartyList.OfType<Player>().Where(p => p != player).ToList();

            for (var count = CountdownSeconds; count > 0; count--)
            {
                cancellationToken.ThrowIfCancellationRequested();

                if (!player.IsAlive || player.IsAtSafezone() || !this.CanPlayerSummon(player))
                {
                    await this.SendPartySummoningCanceledAsync(player).ConfigureAwait(false);
                    return;
                }

                targetPlayers.RemoveAll(target => !this.CanPlayerSummonTarget(player, target));

                foreach (var targetPlayer in targetPlayers)
                {
                    var countdownMessage = targetPlayer.GetLocalizedMessage("SummoningInSecondsFormat", count);
                    await targetPlayer.InvokeViewPlugInAsync<IChatViewPlugIn>(
                        p => p.ChatMessageAsync(countdownMessage, player.Name, ChatMessageType.Party)).ConfigureAwait(false);
                }

                await Task.Delay(1000, cancellationToken).ConfigureAwait(false);
            }

            await this.SummonTargetsAsync(player, targetPlayers).ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // Handle cancellation (if needed)
            await this.SendPartySummoningCanceledAsync(player).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            // Log unexpected exceptions
            player.Logger.LogWarning(ex, "Error during countdown");
        }
        finally
        {
            player.ReleaseSkillCancelTokenSource(cancellationTokenSource);
        }
    }

    /// <summary>
    /// Sends the localized "summoning canceled" party-channel message to every online party member,
    /// using each member's own culture.
    /// </summary>
    /// <param name="player">The summoning player whose party is notified.</param>
    private async ValueTask SendPartySummoningCanceledAsync(Player player)
    {
        if (player.Party is not { } party)
        {
            return;
        }

        foreach (var member in party.PartyList.OfType<Player>())
        {
            try
            {
                var message = member.GetLocalizedMessage("SummoningCanceled");
                await member.InvokeViewPlugInAsync<IChatViewPlugIn>(
                    p => p.ChatMessageAsync(message, player.Name, ChatMessageType.Party)).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                player.Logger.LogDebug(ex, "Error sending summoning canceled message to {Name}", member.Name);
            }
        }
    }

    private async ValueTask SummonTargetsAsync(Player player, IEnumerable<Player> targetPlayers)
    {
        if (!player.IsAlive || player.IsAtSafezone() || !this.CanPlayerSummon(player) || player.CurrentMap is not { } currentMap)
        {
            await this.SendPartySummoningCanceledAsync(player).ConfigureAwait(false);
            return;
        }

        foreach (var targetPlayer in targetPlayers)
        {
            if (!this.CanPlayerSummonTarget(player, targetPlayer))
            {
                continue;
            }

            Point targetPoint = player.Position;
            bool foundValidPoint = false;
            int maxAttempts = 10;
            int attempts = 0;

            while (!foundValidPoint && attempts < maxAttempts)
            {
                attempts++;

                var offsetX = Rand.NextInt(-2, 3);
                var offsetY = Rand.NextInt(-2, 3);
                var candidateX = (byte)Math.Clamp(player.Position.X + offsetX, byte.MinValue, byte.MaxValue);
                var candidateY = (byte)Math.Clamp(player.Position.Y + offsetY, byte.MinValue, byte.MaxValue);
                Point testPoint = new(candidateX, candidateY);

                if (currentMap.Terrain.WalkMap[testPoint.X, testPoint.Y]
                    && player.Position.EuclideanDistanceTo(testPoint) < 6)
                {
                    targetPoint = testPoint;
                    foundValidPoint = true;
                }
            }

            if (currentMap.Definition.TryGetRequirementError(targetPlayer, out var errorMessage))
            {
                await targetPlayer.ShowBlueMessageAsync(errorMessage).ConfigureAwait(false);
                continue;
            }

            await targetPlayer.TeleportToMapAsync(currentMap, targetPoint).ConfigureAwait(false);
        }
    }

    private bool CanPlayerSummon(Player player)
    {
        return player.IsAlive
               && !player.IsAtSafezone()
               && player.CurrentMap is not null
               && player.Party is not null
               && player.OpenedNpc is null
               && player.CurrentMiniGame is null;

        // todo, not in:
        // * Kalima
        // * kanturu boss (39)
        // * raklion boss when state is RAKLION_STATE_CLOSE_DOOR, RAKLION_STATE_ALL_USER_DIE, RAKLION_STATE_NOTIFY_4, RAKLION_STATE_END
        // * not during pandora box event
        // -> we could add some kind of flag in the map definition to check for this
    }

    private bool CanPlayerSummonTarget(Player player, Player target)
    {
        var allowedByState = target.IsActive()
            && target.Party?.Equals(player.Party) is true
            && target.OpenedNpc is null
            && target.TradingPartner is null
            && target.CurrentMiniGame is null;

        // todo: not during castle siege for players which are not in the same ally
        if (!allowedByState)
        {
            return false;
        }

        var warpInfo = player.GameContext.Configuration.WarpList.Where(
            w => w.Gate?.Map == player.CurrentMap?.Definition).OrderBy(w => w.LevelRequirement).FirstOrDefault();
        if (warpInfo is null)
        {
            return true;
        }

        if (target.Attributes?[Stats.TotalLevel] is not { } totalLevel)
        {
            return false;
        }

        return warpInfo.LevelRequirement <= totalLevel;
    }
}
