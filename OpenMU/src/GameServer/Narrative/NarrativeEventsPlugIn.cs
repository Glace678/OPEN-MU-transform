// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 把服务端已发生的游戏事件交给编年史。
// NarrativeEventsPlugIn 的游戏事件回调
// 将真实战斗事实汇入 StorySession。
// 不得采信客户端自报战绩。

namespace MUnique.OpenMU.GameServer.Narrative;

using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.PlugIns;

/// <summary>Server-credited victory and defeat, sampled on the native combat event without IO.</summary>
[PlugIn]
[Guid("A1FA4DF6-32F4-4C8C-9E39-74D423730435")]
public sealed class NarrativeEventsPlugIn : IAttackableGotKilledPlugIn, IPlayerStateChangedPlugIn
{
    private static readonly ConditionalWeakTable<MonsterDefinition,Threat> Threats = new();

    public ValueTask AttackableGotKilledAsync(IAttackable killed, IAttacker? killer)
    {
        if (killed is Monster { IsSummonedMonster: false } m
            && killer is RemotePlayer winner
            && winner.SelectedCharacter is { } hero
            && StorySession.Find(winner, out var s)
            && s!.Battle(
                hero.Id,
                m.Definition.Number,
                StoryCapture.MapKey(m.CurrentMap.Definition),
                true,
                Classify(m),
                out var winCueToken,
                out var winCueGeneration))
        {
            StoryCue.Arm(winner, s, hero.Id, winCueToken, winCueGeneration);
        }

        if (killed is RemotePlayer victim
            && killer is Monster { IsSummonedMonster: false } monster
            && victim.SelectedCharacter is { } fallen
            && StorySession.Find(victim, out var session)
            && session!.Battle(
                fallen.Id,
                monster.Definition.Number,
                StoryCapture.MapKey(monster.CurrentMap.Definition),
                false,
                Classify(monster),
                out var fallCueToken,
                out var fallCueGeneration))
        {
            StoryCue.Arm(victim, session, fallen.Id, fallCueToken, fallCueGeneration);
        }

        return ValueTask.CompletedTask;
    }

    private static bool Classify(Monster m) => Threats.GetValue(m.Definition,d =>
    {
        var level = 0; var hp = 0f;
        foreach (var a in d.Attributes ?? [])
        {
            if (a.AttributeDefinition == Stats.Level) level = (int)a.Value;
            else if (a.AttributeDefinition == Stats.MaximumHealth) hp = a.Value;
        }

        return new(ThreatRegistry.IsStrong(d.Number,level,hp,d.RespawnDelay,d.Designation));
    }).Strong;

    public ValueTask PlayerStateChangedAsync(Player player,State previousState,State currentState)
    {
        if (StorySession.Find(player,out var s))
        {
            if (currentState == PlayerState.ChangingMap) s!.Reset(false);
            else if (currentState == PlayerState.CharacterSelection || currentState == PlayerState.Authenticated ||
                     currentState == PlayerState.Disconnected || currentState == PlayerState.Finished) s!.Reset(true);
        }

        return ValueTask.CompletedTask;
    }

    private sealed record Threat(bool Strong);
}
