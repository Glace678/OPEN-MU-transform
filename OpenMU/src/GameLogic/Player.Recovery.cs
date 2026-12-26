// <copyright file="Player.Recovery.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 再生、属性恢复与进入世界后的属性订阅。
// 入口：RegenerateAsync、SetReclaimableAttributesToMaximum。
// 协作：共享 Player.cs 持有的状态和依赖。
// 资源上限按当前属性计算；保持已有属性变更通知顺序。

namespace MUnique.OpenMU.GameLogic;

using System;
using System.Globalization;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.GameLogic.Views.Duel;
using MUnique.OpenMU.GameLogic.Views.Guild;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.MuHelper;
using MUnique.OpenMU.GameLogic.Views.Quest;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

public partial class Player
{
    /// <summary>
    /// Regenerates the attributes specified in <see cref="Stats.IntervalRegenerationAttributes"/>.
    /// </summary>
    public async Task RegenerateAsync()
    {
        try
        {
            if (this.Attributes is not { } attributes)
            {
                return;
            }

            var now = DateTime.UtcNow;
            foreach (var r in Stats.IntervalRegenerationAttributes)
            {
                if ((r.EnablerAttribute is { } enabler && attributes[enabler] < 1)
                    || (r.HiatusAttribute is { } hiatus && attributes[hiatus] < r.HiatusThreshold))
                {
                    continue;
                }

                var factor = 0f;
                var interval = r.Interval;
                if (attributes[Stats.IsResting] > 0)
                {
                    interval = r.IntervalResting;

                    if (r.CurrentAttribute == Stats.CurrentMana)
                    {
                        // Mana recovery while resting is on top of regular recovery
                        factor += (float)((now - this._lastRegenerate) / r.Interval);
                    }
                }

                factor += (float)((now - this._lastRegenerate) / interval);

                attributes[r.CurrentAttribute] = Math.Min(
                    attributes[r.CurrentAttribute] +
                        (((attributes[r.MaximumAttribute] * attributes[r.RegenerationMultiplier])
                            + attributes[r.AbsoluteAttribute]) * factor),
                    attributes[r.MaximumAttribute]);

                // this.Logger.LogDebug($"Regenerated {r.CurrentAttribute} with elapsed time {now - this._lastRegenerate} and factor {factor}");
            }

            await this.RegenerateHeroStateAsync().ConfigureAwait(false);
        }
        catch (InvalidOperationException)
        {
            // May happen after a character disconnected in the meantime.
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Unexpected error when regenerating.");
        }
        finally
        {
            this._lastRegenerate = DateTime.UtcNow;
        }
    }

    /// <summary>
    /// Sets the current values of the regeneration attributes to their maximum values.
    /// </summary>
    internal void SetReclaimableAttributesToMaximum()
    {
        foreach (var regeneration in Stats.IntervalRegenerationAttributes)
        {
            this.Attributes![regeneration.CurrentAttribute] = this.Attributes[regeneration.MaximumAttribute];
        }
    }

    /// <summary>
    /// Regenerates the hero and outlaw (PK) state of the character monotonically based on real-time elapsed intervals.
    /// 根据实际流逝的时间间隔，单调衰减并逐步恢复角色的英雄与罪恶 (PK) 状态。
    /// </summary>
    /// <remarks>
    /// Hero/PK State Monotonicity Contract (GL-03 / R2-GL03) / 状态机衰减单调性契约:
    /// 1. Time Delta Calculation: Must compute <c>DateTime.UtcNow.Subtract(this._lastRegenerate)</c> (positive delta),
    ///    subtracting elapsed seconds from <see cref="Character.StateRemainingSeconds"/> so that remaining time monotonically counts down to 0.
    ///    时间差值方向：必须严格采用当前时间减去上次刷新时间计算正向流逝秒数，使得剩余等待时间持续单调递减归零。
    /// 2. State Step Transitions: When <see cref="Character.StateRemainingSeconds"/> drops to 0 or below:
    ///    - If <c>State > HeroState.Normal</c>, the character moves one step down towards <see cref="HeroState.Normal"/>.
    ///    - If <c>State &lt; HeroState.Normal</c>, the character moves one step up towards <see cref="HeroState.Normal"/>.
    ///    状态跃迁阶段：倒计时归零时按阶段朝 Normal (正常状态) 靠拢，每次跃迁重新赋予 1 小时阶段倒计时，直至恢复为普通玩家。
    /// 3. Observer Synchronization: Broadcasts <see cref="IUpdateCharacterHeroStatePlugIn"/> to notify all observing clients in scope.
    ///    视野同步：状态跃迁即时向周围视距内的所有观察者客户端广播最新状态。
    /// </remarks>
    private async ValueTask RegenerateHeroStateAsync()
    {
        var currentCharacter = this._selectedCharacter;
        if (currentCharacter?.StateRemainingSeconds > 0)
        {
            var secondsSinceLastRegenerate = DateTime.UtcNow.Subtract(this._lastRegenerate).TotalSeconds;
            currentCharacter.StateRemainingSeconds -= (int)Math.Round(secondsSinceLastRegenerate);
            if (currentCharacter.StateRemainingSeconds <= 0)
            {
                // Change the status.
                if (currentCharacter.State > HeroState.Normal)
                {
                    currentCharacter.State--;
                }
                else if (currentCharacter.State < HeroState.Normal)
                {
                    currentCharacter.State++;
                }
                else
                {
                    // State is already Normal, no change needed.
                }

                await this.ForEachWorldObserverAsync<IUpdateCharacterHeroStatePlugIn>(p
                    => p.UpdateCharacterHeroStateAsync(this), true).ConfigureAwait(false);
                currentCharacter.StateRemainingSeconds = currentCharacter.State == HeroState.Normal
                    ? 0
                    : (int)TimeSpan.FromHours(1).TotalSeconds;
            }
        }
    }

    /// <summary>
    /// Adds the missing stat attributes, e.g., after the character class has been changed outside the game.
    /// </summary>
    private void AddMissingStatAttributes()
    {
        if (this.SelectedCharacter is not { CharacterClass: { } characterClass } character)
        {
            throw new InvalidOperationException(
                $"The character {this.SelectedCharacter} has no assigned character class.");
        }

        var missingStats = characterClass.StatAttributes.Where(a => this.SelectedCharacter.Attributes.All(c
            => c.Definition != a.Attribute));

        var attributes = missingStats.Select(a => this.PersistenceContext.CreateNew<StatAttribute>(a.Attribute,
            a.BaseValue)).ToList();
        attributes.ForEach(character.Attributes.Add);
    }

    /// <summary>
    /// Sets the reclaimable attributes before a character enters the game.
    /// Current shield and mana are set to their maximum values.
    /// Current ability starts at the half of the maximum (as at the original server).
    /// The current health value was restored from the previous session and is not set to the maximum value - it's just limited by the maximum value.
    /// </summary>
    private void SetReclaimableAttributesBeforeEnterGame()
    {
        this.Attributes![Stats.CurrentShield] = this.Attributes[Stats.MaximumShield];
        this.Attributes[Stats.CurrentMana] = this.Attributes[Stats.MaximumMana];
        this.Attributes[Stats.CurrentAbility] = this.Attributes[Stats.MaximumAbility] / 2;
        this.Attributes[Stats.CurrentHealth] = Math.Min(this.Attributes[Stats.CurrentHealth],
            this.Attributes[Stats.MaximumHealth]);
    }

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "VSTHRD100:Avoid async void methods", Justification =
        "Catching all Exceptions.")]
    private async void OnAttributeValueChanged(object? sender, IAttribute attribute)
    {
        if (this.SelectedCharacter is null || this.IsDisposing || this.IsDisposed || this.Attributes is null)
        {
            return;
        }

        try
        {
            _ = LimitCurrentAttribute(Stats.MaximumHealth, Stats.CurrentHealth)
                || LimitCurrentAttribute(Stats.MaximumMana, Stats.CurrentMana)
                || LimitCurrentAttribute(Stats.MaximumShield, Stats.CurrentShield)
                || LimitCurrentAttribute(Stats.MaximumAbility, Stats.CurrentAbility);

            await this.InvokeViewPlugInAsync<IUpdateStatsPlugIn>(p => p.UpdateStatsAsync(attribute.Definition,
                attribute.Value)).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(
                ex, $"{nameof(this.OnAttributeValueChanged)} failed for attribute {attribute.Definition}.");
        }

        bool LimitCurrentAttribute(AttributeDefinition maximumDefinition, AttributeDefinition currentDefinition)
        {
            if (attribute.Definition == maximumDefinition && attribute.Value < this.Attributes![currentDefinition])
            {
                this.Attributes![currentDefinition] = attribute.Value;
                return true;
            }

            return false;
        }
    }

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "VSTHRD100:Avoid async void methods", Justification =
        "Catching all Exceptions.")]
    private async void OnAmmunitionAmountChanged(object? sender, EventArgs args)
    {
        if (this.SelectedCharacter is null || this.IsDisposing || this.IsDisposed || this.Attributes is null)
        {
            return;
        }

        try
        {
            // Clamp to the byte range instead of casting, which would wrap an amount > 255.
            var rawAmount = this.Attributes![Stats.AmmunitionAmount];
            var value = (int)Math.Clamp(rawAmount, byte.MinValue, byte.MaxValue);
            if (this.Inventory?.EquippedAmmunitionItem is { } ammoItem
                && (int)ammoItem.Durability != value)
            {
                ammoItem.Durability = value;
                if (ammoItem.Durability == 0)
                {
                    await this.DestroyInventoryItemAsync(ammoItem).ConfigureAwait(false);
                }
                else
                {
                    await this.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(p => p.ItemDurabilityChangedAsync(
                        ammoItem, false)).ConfigureAwait(false);
                }
            }
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, nameof(this.OnAmmunitionAmountChanged));
        }
    }
}
