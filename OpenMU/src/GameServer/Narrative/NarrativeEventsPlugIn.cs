// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameServer.Narrative;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.PlugIns;

/// <summary>Only opted-in characters have battle counters; disconnect clears session-local work.</summary>
[PlugIn]
[Guid("A1FA4DF6-32F4-4C8C-9E39-74D423730435")]
public sealed class NarrativeEventsPlugIn : IAttackableGotKilledPlugIn, IPlayerStateChangedPlugIn
{
    public ValueTask AttackableGotKilledAsync(IAttackable killed, IAttacker? killer)
    {
        if (killer is MUnique.OpenMU.GameServer.RemoteView.RemotePlayer p && killed is Monster { IsSummonedMonster: false } m && p.SelectedCharacter is { } ch
            && StorySession.Find(p, out var session) && session!.Kill(ch.Id, m.Definition.Number is 459 or 275 ? m.Definition.Designation.GetTranslation(p.Culture) : null))
            StoryCue.Arm(p, session, ch.Id);
        return ValueTask.CompletedTask;
    }

    public ValueTask PlayerStateChangedAsync(Player player, State previousState, State currentState)
    {
        if (StorySession.Find(player, out var session))
        {
            if (currentState == PlayerState.ChangingMap) session!.Reset(false);
            else if (currentState == PlayerState.CharacterSelection || currentState == PlayerState.Authenticated
                || currentState == PlayerState.Disconnected || currentState == PlayerState.Finished) session!.Reset(true);
        }
        return ValueTask.CompletedTask;
    }
}
