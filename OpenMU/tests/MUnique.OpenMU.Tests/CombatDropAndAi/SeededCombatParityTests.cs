// <copyright file="SeededCombatParityTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Compare seeded production damage outcomes across combat mode boundaries.
// Entry: NUnit 2,560-hit recorded parity check.
// Collaborators: PlayerTestHelper, Rand and AttackableExtensions.
// Invariant: Scope the fixed random seed to this test's thread and restore its existing value.

namespace MUnique.OpenMU.Tests;

using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Compare seeded production damage outcomes across combat mode boundaries.</summary>
[TestFixture]
[NonParallelizable]
public class SeededCombatParityTests
{
    /// <summary>Check the exact sampled damage, mana and status flags across five combat profiles.</summary>
    [Test]
    public async Task SeededHitsMatchPinnedCombatRulesAsync()
    {
        await using var attacker = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await using var defender = await PlayerTestHelper.CreatePlayerAsync(attacker.GameContext).ConfigureAwait(false);
        var randomField = typeof(Rand).GetField("_randomInstance", BindingFlags.Static | BindingFlags.NonPublic)!;
        var previous = randomField.GetValue(null);
        try
        {
            randomField.SetValue(null, new Random(13_365));
            var fingerprint = RecordHits(attacker, defender);
            // Captured from the unchanged combat calculation at the pinned base.
            Assert.That(fingerprint,
                Is.EqualTo("DA0452497EFC5AC0CE24D05AEEC363ECCD8C2831878E7C4F95A4BC3830251E27"));
        }
        finally
        {
            randomField.SetValue(null, previous);
        }
    }

    private static string RecordHits(Player attacker, Player defender)
    {
        using var bytes = new MemoryStream();
        using var writer = new BinaryWriter(bytes);
        var mockNpc = new Mock<IAttackable>();
        mockNpc.Setup(npc => npc.Attributes).Returns(defender.Attributes!);
        var profile = new ConstValueAttribute(1, new AttributeDefinition { Id = BalanceV1.ProfileAttributeId });
        var markers = attacker.GameContext.Configuration.GlobalBaseAttributeValues;
        SetAttacker(attacker.Attributes!);
        SetDefender(defender.Attributes!);
        try
        {
            RecordMode(writer, attacker, mockNpc.Object);
            RecordMode(writer, attacker, defender);
            attacker.DuelRoom = new DuelRoom(new DuelArea(), attacker, defender);
            RecordMode(writer, attacker, defender);
            attacker.DuelRoom = null;
            defender.Attributes![Stats.MaximumShield] = 200;
            defender.Attributes[Stats.CurrentShield] = 200;
            RecordMode(writer, attacker, defender);
            markers.Add(profile);
            defender.Attributes[Stats.MaximumShield] = 0;
            defender.Attributes[Stats.CurrentShield] = 0;
            RecordMode(writer, attacker, mockNpc.Object);
        }
        finally
        {
            attacker.DuelRoom = null;
            markers.Remove(profile);
        }

        writer.Flush();
        return Convert.ToHexString(SHA256.HashData(bytes.ToArray()));
    }

    private static void RecordMode(BinaryWriter writer, Player attacker, IAttackable defender)
    {
        var stats = attacker.Attributes!;
        for (var index = 0; index < 512; index++)
        {
            var dualWield = index % 3 == 1;
            stats[Stats.HasDoubleWield] = dualWield ? 1 : 0;
            stats[Stats.IsTwoHandedWeaponEquipped] = index % 3 == 2 ? 1 : 0;
            stats[Stats.MinimumPhysBaseDmg] = dualWield ? 55 : 100;
            stats[Stats.MaximumPhysBaseDmg] = dualWield ? 83 : 152;
            var draw = attacker.CalculateDamageAsync(defender, null, index % 2 == 0);
            if (!draw.IsCompletedSuccessfully)
            {
                throw new InvalidOperationException("The sampled production calculation changed threading");
            }

            var hit = draw.Result;
            writer.Write(hit.HealthDamage);
            writer.Write(hit.ShieldDamage);
            writer.Write(hit.ManaToll);
            writer.Write((int)hit.Attributes);
        }
    }

    private static void SetAttacker(IAttributeSystem stats)
    {
        stats[Stats.Level] = 148;
        stats[Stats.TotalLevel] = 148;
        stats[Stats.AttackRatePvp] = 400;
        stats[Stats.AttackRatePvm] = 500;
        stats[Stats.AttackDamageIncrease] = 1.08f;
        stats[Stats.CriticalDamageChance] = 0.34f;
        stats[Stats.ExcellentDamageChance] = 0.16f;
        stats[Stats.DefenseIgnoreChance] = 0.22f;
        stats[Stats.DoubleDamageChance] = 0.28f;
        stats[Stats.CriticalDamageBonus] = 9;
        stats[Stats.ExcellentDamageBonus] = 13;
        stats[Stats.TwoHandedWeaponDamageIncrease] = 0.17f;
        stats[Stats.ShieldBypassChance] = 0.26f;
        stats[Stats.ShieldDecreaseRateIncrease] = 0.07f;
        stats[Stats.ComboBonus] = 38;
    }

    private static void SetDefender(IAttributeSystem stats)
    {
        stats[Stats.MaximumShield] = 0;
        stats[Stats.CurrentShield] = 0;
        stats[Stats.DefensePvp] = 130;
        stats[Stats.DefensePvm] = 94;
        stats[Stats.DefenseRatePvp] = 120;
        stats[Stats.DefenseRatePvm] = 85;
        stats[Stats.DefenseDecrement] = 0.93f;
        stats[Stats.DamageReceiveDecrement] = 0.91f;
        stats[Stats.CurrentMana] = 90;
        stats[Stats.SoulBarrierManaTollPerHit] = 12;
        stats[Stats.SoulBarrierReceiveDecrement] = 0.41f;
    }
}
