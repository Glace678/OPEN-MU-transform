// <copyright file="LegacyAreaCastContracts.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.MessageHandler;
using MUnique.OpenMU.GameServer.RemoteView.World;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Verifies legacy cast authorization within the server, without constructing network requests.</summary>
[TestFixture]
[NonParallelizable]
public sealed class LegacyAreaCastContracts
{
    /// <summary>Runs a legal cast through the selected view; a spectator acquires no grant.</summary>
    /// <param name="episode">The versioned game protocol.</param>
    [TestCase(75)]
    [TestCase(95)]
    public async Task AcceptedAnimationAuthorizesOnlyCasterAsync(int episode)
    {
        var scene = new ScopeFanoutScene();
        var plugins = (PlugInManager)scene.Game.PlugInManager;
        plugins.RegisterPlugIn<IShowAreaSkillAnimationPlugIn, ShowAreaSkillAnimationPlugIn075>();
        plugins.RegisterPlugIn<IShowAreaSkillAnimationPlugIn, ShowAreaSkillAnimationPlugIn095>();
        var (caster, _) = await scene.PlayerAsync(new Point(10, 10)).ConfigureAwait(false);
        var (observer, _) = await scene.PlayerAsync(new Point(11, 10)).ConfigureAwait(false);
        caster.ClientVersion = new ClientVersion(0, (byte)episode, ClientLanguage.English);
        observer.ClientVersion = caster.ClientVersion;
        var view = caster.ViewPlugIns.GetPlugIn<IShowAreaSkillAnimationPlugIn>();
        var expected = episode == 75
            ? typeof(ShowAreaSkillAnimationPlugIn075)
            : typeof(ShowAreaSkillAnimationPlugIn095);
        Assert.That(view, Is.InstanceOf(expected));
        var skill = new Basic.Skill
        {
            Id = Guid.NewGuid(),
            Name = "Area test",
            Number = 9,
            SkillType = SkillType.AreaSkillExplicitHits,
        };
        await caster.SkillList!.AddLearnedSkillAsync(skill).ConfigureAwait(false);
        var before = Environment.TickCount64;
        var authorizedBefore = AreaSkillHitHandlerPlugInLegacyState.HasRecentCast(caster, skill, before);
        Assert.That(authorizedBefore, Is.False);
        await new AreaSkillAttackAction().AttackAsync(caster, 0, (ushort)skill.Number, caster.Position, 0)
            .ConfigureAwait(false);
        var now = Environment.TickCount64;
        Assert.That(AreaSkillHitHandlerPlugInLegacyState.HasRecentCast(caster, skill, now), Is.True);
        Assert.That(AreaSkillHitHandlerPlugInLegacyState.HasRecentCast(observer, skill, now), Is.False);
        Assert.That(AreaSkillHitHandlerPlugInLegacyState.HasRecentCast(caster, new Basic.Skill(), now), Is.False);
        Assert.That(AreaSkillHitHandlerPlugInLegacyState.HasRecentCast(caster, skill, now + 10001), Is.False);
        caster.IsAlive = false;
        Assert.That(AreaSkillHitHandlerPlugInLegacyState.HasRecentCast(caster, skill, now), Is.False);
        caster.IsAlive = true;
        caster.CurrentMap = null;
        caster.SetCurrentMapSilently(scene.Map);
        Assert.That(AreaSkillHitHandlerPlugInLegacyState.HasRecentCast(caster, skill, now), Is.False);
    }
}
