// <copyright file="AreaSkillHitHandlerPlugInLegacyState.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.MessageHandler;

using System.Runtime.CompilerServices;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;

/// <summary>Short-lived server-accepted casts for clients without a per-target animation reference.</summary>
internal sealed class AreaSkillHitHandlerPlugInLegacyState
{
    // Match the modern validator's time horizon and maximum number of in-flight animations.
    private const int Capacity = 51;
    private const long MaximumAgeMilliseconds = 10_000;
    private static readonly ConditionalWeakTable<Player, AreaSkillHitHandlerPlugInLegacyState> Sessions = new();
    private readonly Stamp[] _records = new Stamp[Capacity];
    private int _next;
    private bool _observesMapChanges;

    /// <summary>Records only the authoritative animation sent to its own caster, never a spectator's copy.</summary>
    /// <param name="recipient">The owner of the view.</param>
    /// <param name="caster">The accepted action's actor.</param>
    /// <param name="skill">The accepted skill.</param>
    internal static void RecordForSelf(Player recipient, Player caster, Skill skill)
    {
        if (!ReferenceEquals(caster, recipient) || skill.SkillType != SkillType.AreaSkillExplicitHits
            || caster.CurrentMap is not { } map || caster.SelectedCharacter is not { } character || !caster.IsAlive)
        {
            return;
        }

        var records = Sessions.GetValue(caster, static _ => new AreaSkillHitHandlerPlugInLegacyState());
        lock (records)
        {
            if (!records._observesMapChanges)
            {
                caster.PlayerLeftMap += records.OnMapDeparture;
                records._observesMapChanges = true;
            }

            var stamp = new Stamp(skill, character, map, caster.LastDeath, Environment.TickCount64);
            records._records[records._next] = stamp;
            records._next = (records._next + 1) % Capacity;
        }
    }

    /// <summary>Validates decoded skill identity against the same living character and map.</summary>
    /// <param name="caster">The current session actor.</param>
    /// <param name="skill">The skill mapped from the legacy skill-list index.</param>
    /// <param name="now">Monotonic milliseconds.</param>
    /// <returns>True while an accepted, matching animation is in flight.</returns>
    internal static bool HasRecentCast(Player caster, Skill? skill, long now)
    {
        if (skill is null || !caster.IsAlive || !caster.IsConnected || !Sessions.TryGetValue(caster, out var records))
        {
            return false;
        }

        lock (records)
        {
            foreach (ref readonly var stamp in records._records.AsSpan())
            {
                if (ReferenceEquals(stamp.Skill, skill) && ReferenceEquals(stamp.Map, caster.CurrentMap)
                    && ReferenceEquals(stamp.Character, caster.SelectedCharacter)
                    && ReferenceEquals(stamp.Death, caster.LastDeath)
                    && now - stamp.Timestamp is >= 0 and <= MaximumAgeMilliseconds)
                {
                    return true;
                }
            }
        }

        return false;
    }

    private void OnMapDeparture(object? sender, (Player Player, GameMap Map) departure)
    {
        lock (this)
        {
            Array.Clear(this._records);
            this._next = 0;
        }
    }

    private readonly record struct Stamp(
        Skill Skill,
        DataModel.Entities.Character Character,
        GameMap Map,
        DeathInformation? Death,
        long Timestamp);
}
