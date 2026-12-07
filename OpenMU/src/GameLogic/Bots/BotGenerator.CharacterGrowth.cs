// <copyright file="BotGenerator.CharacterGrowth.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Seed character levels, classes, points and learned skills.
// Entry: CreateCharacter for the account seed plan.
// Collaborators: BotProgression and configured experience and reset data.
// Invariant: Preserve the same evolution milestones and repeat-cycle accounting.
namespace MUnique.OpenMU.GameLogic.Bots;

using System.Linq;
using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Resets;
using MUnique.OpenMU.Persistence;

/// <summary>Seed character levels, classes, points and learned skills.</summary>
internal sealed partial class BotGenerator
{
    /// <summary>
    /// Spends the character's level-up points, so a high-level bot actually has high-level stats.
    /// Without this a generated level-80 bot would fight with level-1 base stats (tiny health and
    /// damage) and die instantly. The split follows the class build in <see cref="BotProgression"/>
    /// - the same split the bot keeps using for points it earns at runtime - and respects each stat's
    /// configured maximum (fun servers) as well as the bot's personal vitality target on reset-meta servers.
    /// </summary>
    private static void DistributeStatPoints(Character character, CharacterClass characterClass, bool resetMeta)
    {
        var points = character.LevelUpPoints;
        if (points <= 0)
        {
            return;
        }

        var weights = BotProgression.GetStatWeights(characterClass, character.Name);
        var vitalityTarget = resetMeta ? BotProgression.GetVitalityTarget(character.Name) : (int?)null;

        long CapacityOf(AttributeDefinition stat)
        {
            var attribute = character.Attributes.FirstOrDefault(a => a.Definition == stat);
            if (attribute is null)
            {
                return 0;
            }

            var classBase = characterClass.StatAttributes.FirstOrDefault(a => a.Attribute == stat);
            var capacity = long.MaxValue;
            if (classBase?.Attribute?.MaximumValue is { } maximumValue)
            {
                capacity = (long)maximumValue - (long)attribute.Value;
            }

            if (vitalityTarget is { } target && stat == Stats.BaseVitality)
            {
                var invested = (long)attribute.Value - (long)(classBase?.BaseValue ?? 0f);
                capacity = Math.Min(capacity, target - invested);
            }

            return capacity;
        }

        foreach (var (stat, amount) in BotProgression.SplitPoints(points, weights, CapacityOf))
        {
            var attribute = character.Attributes.FirstOrDefault(a => a.Definition == stat);
            if (attribute is not null)
            {
                attribute.Value += amount;
                character.LevelUpPoints -= amount;
            }
        }
    }

    /// <summary>
    /// Calculates the level-up points a character with the given reset history would have available,
    /// so a seeded bot invests the same total a player of that history would: the points granted by
    /// the resets themselves (looped through <see cref="ResetProgressionCalculator"/>, so tiers,
    /// multipliers and the replace/add mode of the server's configuration all apply) plus the points
    /// earned by leveling. With <see cref="ResetConfiguration.ResetStats"/> the level points of the
    /// finished cycles were invested and wiped again at each reset, so only the current cycle's count;
    /// without it every cycle's investment survived and still counts.
    /// </summary>
    private static int CalculateLevelUpPoints(
        CharacterClass characterClass,
        int level,
        int seededResets,
        ResetConfiguration? resetConfiguration,
        GameConfiguration configuration)
    {
        var campaign = SoloTides.IsEnabled(configuration);
        var pointsPerLevel = (int)characterClass.StatAttributes
            .First(a => a.Attribute == Stats.PointsPerLevelUp).BaseValue
            + SoloBalance.GetLevelUpPointBonus(configuration);
        int GetCyclePoints(int startingLevel, int reachedLevel) => campaign
            ? SoloTides.PointsFromLevels(startingLevel, reachedLevel)
            : Math.Max(0, reachedLevel - startingLevel) * pointsPerLevel;

        if (seededResets <= 0 || resetConfiguration is null)
        {
            return GetCyclePoints(1, level);
        }

        var pointsPerResetOverride = (int)(characterClass.StatAttributes.FirstOrDefault(
            a => a.Attribute == Stats.PointsPerReset)?.BaseValue ?? 0f);
        var resetPoints = 0;
        for (var reset = 0; reset < seededResets; reset++)
        {
            var progression = ResetProgressionCalculator.Calculate(reset, pointsPerResetOverride, resetConfiguration);
            resetPoints = resetConfiguration.ReplacePointsPerReset
                ? progression.TotalPointsAfterReset
                : resetPoints + progression.PointsForReset;
        }

        var currentCyclePoints = GetCyclePoints(resetConfiguration.LevelAfterReset, level);
        if (resetConfiguration.ResetStats)
        {
            return resetPoints + currentCyclePoints;
        }

        var firstCyclePoints = GetCyclePoints(1, resetConfiguration.RequiredLevel);
        var laterCyclesPoints = (seededResets - 1)
            * GetCyclePoints(resetConfiguration.LevelAfterReset, resetConfiguration.RequiredLevel);
        return resetPoints + firstCyclePoints + laterCyclesPoints + currentCyclePoints;
    }

    private void CreateCharacter(
        IPlayerContext context,
        Account account,
        string name,
        CharacterClass characterClass,
        int level,
        byte slot,
        long[] experienceTable,
        int seededResets,
        byte starterItemLevel,
        ResetConfiguration? resetConfiguration)
    {
        // A character generated beyond the class evolution level was created as its second-generation
        // class right away - like a player who completed the class quest long ago. Everything downstream
        // (stat weights, skills, gear) keys off the evolved class. A character with a seeded reset
        // history evolved in its first cycle at the latest - provided the reset's required level lies
        // beyond the evolution level (the check below), which makes it pass the evolution on the way
        // to its first reset regardless of its current in-cycle level.
        var passedEvolutionInEarlierCycle = seededResets > 0
            && resetConfiguration?.RequiredLevel >= BotProgression.ClassEvolutionLevel;
        if ((level >= BotProgression.ClassEvolutionLevel || passedEvolutionInEarlierCycle)
            && BotProgression.GetEvolutionTarget(characterClass) is { } evolvedClass)
        {
            characterClass = evolvedClass;
        }

        var character = context.CreateNew<Character>();
        character.CharacterClass = characterClass;
        character.Name = name;
        character.CharacterSlot = slot;
        character.CreateDate = DateTime.UtcNow;
        character.KeyConfiguration = CreateDefaultKeyConfiguration();

        foreach (var attribute in characterClass.StatAttributes
                     .Select(a => context.CreateNew<StatAttribute>(a.Attribute, a.BaseValue)))
        {
            character.Attributes.Add(attribute);
        }

        character.CurrentMap = characterClass.HomeMap;
        var spawnGate = character.CurrentMap!.ExitGates.Where(g => g.IsSpawnGate).SelectRandom();
        if (spawnGate is not null)
        {
            character.PositionX = (byte)Rand.NextInt(spawnGate.X1, spawnGate.X2);
            character.PositionY = (byte)Rand.NextInt(spawnGate.Y1, spawnGate.Y2);
        }

        var levelAttribute = character.Attributes.First(a => a.Definition == Stats.Level);
        levelAttribute.Value = level;
        if (seededResets > 0
            && character.Attributes.FirstOrDefault(a => a.Definition == Stats.Resets) is { } resetsAttribute)
        {
            // Persisted exactly like a real player's resets (a per-character stat attribute), so the
            // reset counter, the effective level and the reset limit all see the seeded history.
            resetsAttribute.Value = seededResets;
        }

        character.Experience = experienceTable[Math.Min(level, experienceTable.Length - 1)];
        character.LevelUpPoints = CalculateLevelUpPoints(
            characterClass,
            level,
            seededResets,
            resetConfiguration,
            this._gameContext.Configuration);
        character.InventoryExtensions = BotInventoryExtensions;
        DistributeStatPoints(character, characterClass, resetConfiguration is not null);

        // Skills survive resets, so a seeded veteran knows everything the highest level of its past
        // cycles unlocked - level-gated skills are checked against that level, not the current one.
        var highestLevelReached = seededResets > 0 && resetConfiguration is not null
            ? Math.Max(level, resetConfiguration.RequiredLevel)
            : level;
        this.LearnClassSkills(context, character, characterClass, highestLevelReached);

        character.Inventory = context.CreateNew<ItemStorage>();
        character.Inventory.Money = StartMoney;
        this.EquipStarterGear(context, character, starterItemLevel);

        account.Characters.Add(character);
    }

    /// <summary>
    /// Teaches the character the class skills appropriate to its level and stats - attack skills as well
    /// as the class's own buffs and heals (e.g. elf Heal/Greater Defense/Greater Damage). Only skills the
    /// class is qualified for are ever learned, gated by the skills' real learn requirements from the game
    /// configuration (total energy, leadership, character level, ...) evaluated against the stats the bot
    /// was just given - exactly the requirements a human player has to meet for the same skill.
    /// </summary>
    private void LearnClassSkills(IPlayerContext context, Character character, CharacterClass characterClass, int level)
    {
        float? GetValue(AttributeDefinition attribute)
        {
            if (BotProgression.TotalToBaseStat(attribute) is not { } baseStat)
            {
                return null;
            }

            return baseStat == Stats.Level
                ? level
                : character.Attributes.FirstOrDefault(a => a.Definition == baseStat)?.Value;
        }

        var learnedNumbers = new HashSet<short>(character.LearnedSkills.Select(s => s.Skill!.Number));
        var itemGrantedSkillNumbers = BotProgression.GetItemGrantedSkillNumbers(this._gameContext.Configuration);
        foreach (var skill in this._gameContext.Configuration.Skills)
        {
            if (!BotProgression.IsBotLearnableSkill(skill, itemGrantedSkillNumbers)
                || !skill.QualifiedCharacters.Contains(characterClass)
                || !BotProgression.MeetsRequirements(skill, GetValue)
                || !learnedNumbers.Add(skill.Number))
            {
                continue;
            }

            var entry = context.CreateNew<SkillEntry>();
            entry.Skill = skill;
            entry.Level = 0;
            character.LearnedSkills.Add(entry);
        }
    }
}
