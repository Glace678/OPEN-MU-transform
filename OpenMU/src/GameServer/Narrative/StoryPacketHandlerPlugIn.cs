// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameServer.Narrative;

using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameServer.MessageHandler;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.PlugIns;

/// <summary>Only an explicit opt-in request on an enabled host opens a narrative timeline. Never waits for inference.</summary>
[PlugIn]
[Guid("237D9703-A689-441E-B684-966F53829294")]
[MinimumClient(6, 0, ClientLanguage.Invariant)]
internal sealed class StoryPacketHandlerPlugIn : IPacketHandlerPlugIn
{
    private const string Start = "start family|party|realm [slot 0..7]; online opts this session into configured model routes; classic leaves.";
    public byte Key => StoryWire.Code;
    public bool IsEncryptionExpected => false;

    public ValueTask HandlePacketAsync(Player player, Memory<byte> packet)
    {
        if (player is not RemotePlayer p || p.SelectedCharacter is not { } hero || p.CurrentMap is null || p.Account is null ||
            (p.PlayerState.CurrentState != PlayerState.EnteredWorld && p.PlayerState.CurrentState != PlayerState.NpcDialogOpened) ||
            !StoryWire.TryRequest(packet.Span, out var id, out var command)) return ValueTask.CompletedTask;
        var (verb, args) = StoryDirector.Split(command);
        var root = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        if (string.IsNullOrWhiteSpace(root)) return StoryHost.SendAsync(p, id, "The chronicle is closed on this server. Classic rules are unchanged.");
        var s = StorySession.For(p);
        if (verb == "classic") { s.Reset(true); return StoryHost.SendAsync(p, id, "Classic mode. Your chronicle is preserved."); }
        if (verb == "start" || verb == "new")
        {
            var parts = args.Split(' ', StringSplitOptions.RemoveEmptyEntries);
            var scope = parts.Length == 0 ? "family" : parts[0];
            int slot = 0;
            if (parts.Length > 2 || (parts.Length == 2 && (!int.TryParse(parts[1], NumberStyles.None, CultureInfo.InvariantCulture, out slot) || slot > 7))
                || StoryCapture.World(p, scope, slot, out _) == null) return StoryHost.SendAsync(p, id, Start);
            s.Select(hero.Id, scope, slot);
        }
        if (!s.Enabled || StoryCapture.World(p, s.Scope, s.Slot, out var founder) is not { } world)
            return StoryHost.SendAsync(p, id, Start);
        if (verb is "online" or "offline") { s.Online = verb == "online"; s.Reset(false); return StoryHost.SendAsync(p, id, s.Online ?
            "Configured inference routes enabled for this session; your words and selected memories may leave this server." : "Local voices only."); }
        if (verb == "audience")
        {
            if (args is not ("on" or "off") || s.Scope == "family") return StoryHost.SendAsync(p, id, "Choose audience on or audience off in a party or realm chronicle.");
            s.SetAudience(args == "on");
            return StoryHost.SendAsync(p, id, args == "on" ? "Public companion performances in this timeline are audible." : "Public companion performances are muted.");
        }
        if (verb == "perform" && (args is not ("nearby" or "party") || p.Party?.PartyMaster != p || p.Account?.ChatBanUntil > DateTime.UtcNow ||
            !s.TryStage(hero.Id, false))) return StoryHost.SendAsync(p, id, "A party leader with audience on may stage one public scene every thirty seconds.");
        if (verb == "models") return StoryHost.SendAsync(p, id, "Configured model roles (no secrets): " + StoryHost.Routes());
        if (s.TryBegin(id, verb is "start" or "new") is not { } request) return StoryHost.SendAsync(p, id, "Please give the scribe a moment.");
        return QueueTurn(p, s, root, world, founder, id, command, request, false);
    }

    internal static ValueTask QueueTurn(RemotePlayer p, StorySession s, string root, string world, bool founder, uint id,
        string command, CancellationTokenSource request, bool cue)
    {
        var view = StoryCapture.Snapshot(p, s, founder);
        var scopeNow = s.Scope; var slotNow = s.Slot; var online = s.Online; var mapNow = p.CurrentMap;
        if (!StoryHost.TryQueue(async () =>
        {
            try
            {
                var performance = await StoryHost.RunAsync(root, world, view, command, online,
                    () => p.RunPersistenceExclusiveAsync(() => new ValueTask<bool>(p.SelectedCharacter?.Id == view.Character && p.CurrentMap == mapNow &&
                        StoryCapture.World(p, scopeNow, slotNow, out var stillFounder) == world && stillFounder == view.CanDirect), request.Token), request.Token).ConfigureAwait(false);
                var valid = await p.RunPersistenceExclusiveAsync(() => new ValueTask<bool>(
                    !request.IsCancellationRequested && p.Connection is { Connected: true } && p.SelectedCharacter?.Id == view.Character && p.CurrentMap == mapNow &&
                    StoryCapture.World(p, scopeNow, slotNow, out _) == world), request.Token).ConfigureAwait(false);
                if (!valid) return;
                if (performance.PublicPerformance)
                    await StoryStage.DeliverAsync(p, view, world, StoryDirector.Split(command).Args, performance.Text, request.Token).ConfigureAwait(false);
                else if (performance.Act is "escort" or "hold")
                    await p.RunPersistenceExclusiveAsync(() => { StoryHost.SignalCompanion(p, view, performance.Act); return ValueTask.CompletedTask; }, request.Token).ConfigureAwait(false);
                await StoryHost.SendAsync(p, id, performance.Text, request.Token, cue).ConfigureAwait(false);
            }
            catch (OperationCanceledException) when (request.IsCancellationRequested) { }
            catch (Exception e)
            {
                Microsoft.Extensions.Logging.LoggerExtensions.LogWarning(p.Logger, "Narrative request failed ({ErrorType}).", e.GetType().Name);
                if (!cue && !request.IsCancellationRequested) await StoryHost.SendAsync(p, id, "The scribe could not open this chronicle. Classic play is unaffected.", request.Token).ConfigureAwait(false);
            }
            finally { s.Finish(request); }
        }))
        {
            s.Finish(request);
            if (cue) return ValueTask.CompletedTask;
            return StoryHost.SendAsync(p, id, "The scribes are busy. Try again after the next bell.");
        }
        return ValueTask.CompletedTask;
    }
}
