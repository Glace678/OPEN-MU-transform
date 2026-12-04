// <copyright file="SoloTidesBudgetSheetTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Buffers.Binary;
using System.IO;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.Character;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.GameServer.RemoteView.Character;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;

/// <summary>Exercise production item/skill definitions through the same projection and wire writer used on entry.</summary>
[TestFixture]
public class SoloTidesBudgetSheetTests
{
    [Test]
    public async Task CompareSeasonSixGameplayRequirementsWithEncodedRowsAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false);
        using var read = provider.CreateNewConfigurationContext();
        var config = (await read.GetAsync<GameConfiguration>()).Single();
        var stockSkill = config.Skills.Sum(s => s.AttackDamage);
        var stockGear = config.Items.Sum(i => i.BasePowerUpAttributes.Sum(a => (double)a.BaseValue));
        await SoloTidesRuntimeProjection.InstallAsync(config);
        Assert.That(SoloTides.IsEnabled(config), Is.True);
        Assert.That(ProjectedConfiguration.IsFrozen(config), Is.True);
        Assert.That(ProjectedConfiguration.IsFrozen(config.Items.First()), Is.True);
        Assert.That(config.Skills.Sum(s => s.AttackDamage), Is.LessThan(stockSkill));
        Assert.That(config.Items.Sum(i => i.BasePowerUpAttributes.Sum(a => (double)a.BaseValue)), Is.LessThan(stockGear));
        var once = config.Skills.Sum(s => s.AttackDamage);
        await SoloTidesRuntimeProjection.InstallAsync(config);
        Assert.That(config.Skills.Sum(s => s.AttackDamage), Is.EqualTo(once));
        var frames = new List<byte[]>();
        var oracle = new List<string>();
        var attrs = new[] { Stats.Level, Stats.TotalStrength, Stats.TotalAgility, Stats.TotalVitality, Stats.TotalEnergy, Stats.TotalLeadership };
        var skills = config.Skills.Where(s => s.Number is >= 0 and < SoloTidesBudgetSheet.SkillLimit).OrderBy(s => s.Number).ToArray();
        var skillsRead = 0;
        foreach (var packet in SoloTidesBudgetSheet.CreateSkills(config.Skills, (_, r) => r.MinimumValue))
        {
            frames.Add(packet);
            Assert.That(BinaryPrimitives.ReadUInt16BigEndian(packet.AsSpan(1)), Is.EqualTo(packet.Length));
            int count = BinaryPrimitives.ReadUInt16LittleEndian(packet.AsSpan(10));
            Assert.That(count, Is.InRange(1, 32));
            Assert.That(packet.Length, Is.EqualTo(12 + count * 24));
            Assert.That(BinaryPrimitives.ReadUInt16LittleEndian(packet.AsSpan(8)), Is.EqualTo(skillsRead));
            for (var k = 0; k < count; k++)
            {
                var skill = skills[skillsRead++];
                var costs = skill.ConsumeRequirements;
                var fields = new List<int> {skill.AttackDamage, costs.Where(c=>c.Attribute == Stats.CurrentMana).Sum(c=>c.MinimumValue),
                    costs.Where(c=>c.Attribute == Stats.CurrentAbility).Sum(c=>c.MinimumValue)};
                fields.AddRange(attrs.Select(a => skill.Requirements.Where(r=>r.Attribute == a || (a==Stats.Level && r.Attribute==Stats.TotalLevel))
                    .Select(r=>r.MinimumValue).DefaultIfEmpty().Max()));
                var cursor = 12 + k*24;
                Assert.That((int)BinaryPrimitives.ReadUInt16LittleEndian(packet.AsSpan(cursor)), Is.EqualTo((int)skill.Number));
                for (int j=0;j<fields.Count;j++)
                    Assert.That((int)BinaryPrimitives.ReadUInt16LittleEndian(packet.AsSpan(cursor + 2 + 2*j)), Is.EqualTo(fields[j]));
                Assert.That((int)BinaryPrimitives.ReadUInt32LittleEndian(packet.AsSpan(cursor+20)), Is.EqualTo(skill.CooldownSeconds*1000));
                oracle.Add($"S {skill.Number} {string.Join(" ", fields)} {skill.CooldownSeconds*1000}");
            }
        }
        Assert.That(skillsRead, Is.EqualTo(skills.Length).And.GreaterThan(250));

        var serializer = new ItemSerializerExtended();
        var profession = config.CharacterClasses.First(c=>c.Number == 4);
        var normalItems = config.Items
            .OrderBy(d=>d.Group).ThenBy(d=>d.Number).ToArray();
        var uniqueDefinitions = new HashSet<(int,int)>();
        var itemRows = 0;
        using var previewContext = provider.CreateNewContext(config);
        Item Make(ItemDefinition d, byte level)
        {
            var i = previewContext.CreateNew<Item>();
            i.Definition=d; i.Level=level; i.Durability=13;
            return i;
        }

        var blade = config.Items.First(d => d.Name == "Blade");
        var reinforced = Enumerable.Range(0,16).Select(n=>Make(blade,(byte)n)).ToArray();
        var powers = reinforced.Select(i=>SoloTidesBudgetSheet.ItemValues(i,profession)[1]).ToArray();
        for (var level=1;level<=15;level++)
            Assert.That(powers[level], Is.GreaterThan(powers[level-1]), $"Blade +{level} real maximum must grow");
        var ornate=Make(blade,13);
        void Option(Item item, IncreasableItemOption option, int level)
        {
            var link=previewContext.CreateNew<ItemOptionLink>();
            link.ItemOption=option; link.Level=(byte)level; item.ItemOptions.Add(link);
        }
        var options=blade.PossibleItemOptions.SelectMany(g=>g.PossibleOptions).ToArray();
        Option(ornate,options.First(o=>o.OptionType==ItemOptionTypes.Option),3);
        Option(ornate,options.First(o=>o.OptionType==ItemOptionTypes.Luck),1);
        Option(ornate,options.First(o=>o.OptionType==ItemOptionTypes.Excellent && o.PowerUpDefinition?.TargetAttribute==Stats.ExcellentDamageChance),1);
        Assert.That(SoloTidesBudgetSheet.ItemValues(ornate,profession)[1],Is.GreaterThan(powers[13]));
        var harmony=Make(blade,13);
        Option(harmony,config.ItemOptions.Single(g=>g.Name=="Harmony Physical Attack Options").PossibleOptions.Single(o=>o.Number==3),8);
        Assert.That(SoloTidesBudgetSheet.ItemValues(harmony,profession)[4],Is.LessThan(SoloTidesBudgetSheet.ItemValues(reinforced[13],profession)[4]));
        var hyon=config.ItemSetGroups.First(s=>s.Name=="Hyon").Items.First(x=>x.ItemDefinition!.Name=="Lighting Sword");
        var ancient=Make(hyon.ItemDefinition!,15);
        ancient.ItemSetGroups.Add(hyon); Option(ancient,hyon.BonusOption!,2);
        foreach (var batch in normalItems.SelectMany(d=>new byte[]{0,9,13,15}.Select(n=>Make(d,n)))
                     .Concat(reinforced).Concat([ornate,harmony,ancient]).Chunk(32))
        {
            var packet = SoloTidesBudgetSheet.CreateItems(batch, serializer, profession);
            var cursor = 12;
            foreach (var item in batch)
            {
                var width = packet[cursor++];
                var key = packet.AsSpan(cursor,width).ToArray();
                cursor += width;
                var actual = Enumerable.Range(0,SoloTidesBudgetSheet.ItemFields).Select(n=>(int)BinaryPrimitives.ReadUInt16LittleEndian(packet.AsSpan(cursor+2*n))).ToArray();
                var requirements = item.Definition!.Requirements.Select(item.GetRequirement).ToArray();
                for (int j=0;j<attrs.Length;j++)
                {
                    var expected = requirements.Where(r=>r.Attr==attrs[j] || (j==0 && r.Attr==Stats.TotalLevel)).Select(r=>r.Value).DefaultIfEmpty().Max();
                    Assert.That(actual[3+j],Is.EqualTo(Math.Max(0,expected)));
                }
                Assert.That(actual[9],Is.EqualTo(item.Definition.QualifiedCharacters.Contains(profession) ? 1 : 0));
                if (item.Definition.ItemSlot is null && item.Definition.Group is 12 or 15 && item.Definition.Skill is { } learned)
                {
                    Assert.That(actual[0], Is.EqualTo(Math.Max(0,(int)learned.AttackDamage)));
                    Assert.That(actual[1], Is.EqualTo(Math.Max(0,learned.AttackDamage+learned.AttackDamage/2)));
                }
                if (item.Definition.Group == 0 && item.ItemOptions.Count == 0)
                {
                    int Base(AttributeDefinition a) => (int)item.Definition.BasePowerUpAttributes.Where(b=>b.TargetAttribute==a)
                        .Sum(b=> b.BaseValue + (b.BonusPerLevelTable?.BonusPerLevel.FirstOrDefault(v=>v.Level==item.Level)?.AdditionalValue??0));
                    Assert.That(actual[0], Is.EqualTo(Base(Stats.MinimumPhysBaseDmgByWeapon)), $"min {item.Definition.Number}+{item.Level}");
                    Assert.That(actual[1], Is.EqualTo(Base(Stats.MaximumPhysBaseDmgByWeapon)), $"max {item.Definition.Number}+{item.Level}");
                }
                oracle.Add($"I {Convert.ToHexString(key)} {string.Join(" ",actual)}");
                uint mask = (uint)actual[10] | ((uint)actual[11] << 16);
                foreach (var cls in config.CharacterClasses)
                    Assert.That((mask & (1u << cls.Number))!=0,Is.EqualTo(item.Definition.QualifiedCharacters.Contains(cls)), $"class {cls.Number}");
                cursor += 2 * SoloTidesBudgetSheet.ItemFields;
                uniqueDefinitions.Add((item.Definition.Group,item.Definition.Number));
                itemRows++;
            }
            Assert.That(cursor,Is.EqualTo(packet.Length));
            frames.Add(packet);
        }
        Assert.That(uniqueDefinitions.Count,Is.GreaterThan(300));
        await using var game = await SoloTidesRealmPersistenceTests.CreateGameAsync(new InMemoryPersistenceContextProvider());
        await using var player = await SoloTidesRealmPersistenceTests.OpenSessionAsync(game,"WireAlice");
        await new CreateCharacterAction().CreateCharacterAsync(player,"WireAlice",4);
        await player.SetSelectedCharacterAsync(player.Account!.Characters.Single());
        var heroFrame=SoloTidesBudgetSheet.CreateHero(player);
        var a=player.Attributes!;
        var r=player.GetSoloTidesPanelRanges();
        int[] expectedHero = [player.Level,(int)a[Stats.TotalStrength],(int)a[Stats.TotalAgility],(int)a[Stats.TotalVitality],(int)a[Stats.TotalEnergy],
            (int)a[Stats.TotalLeadership],r.PhysMin,r.PhysMax,r.MagicMin,r.MagicMax,r.CurseMin,r.CurseMax,(int)a[Stats.DefensePvm],(int)a[Stats.AttackRatePvm],(int)a[Stats.DefenseRatePvm]];
        for (int j=0;j<expectedHero.Length;j++)
            Assert.That(BinaryPrimitives.ReadInt32LittleEndian(heroFrame.AsSpan(12+4*j)),Is.EqualTo(expectedHero[j]));
        frames.Add(heroFrame); oracle.Add($"H {string.Join(" ",expectedHero)}");
        TestContext.Progress.WriteLine($"SOLO_TIDES_WIRE skills={skillsRead} distinctDefinitions={uniqueDefinitions.Count} rows={itemRows}");
        if (Environment.GetEnvironmentVariable("MU_SOLO_BUDGET_FIXTURE") is {Length:>0} output)
        {
            await File.WriteAllBytesAsync(output, frames.SelectMany(frame=>frame).ToArray());
            await File.WriteAllLinesAsync(output+".txt",oracle);
        }
    }
}
