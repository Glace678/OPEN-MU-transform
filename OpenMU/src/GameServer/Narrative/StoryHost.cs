// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameServer.Narrative;

using System.IO;
using System.Net.Http;
using System.Threading;
using System.Threading.Channels;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameServer.RemoteView;

/// <summary>A bounded mailbox; workers do not inherit the packet handler's reentrant persistence-lock context.</summary>
internal static class StoryHost
{
    private static readonly Channel<Func<Task>> Queue = Channel.CreateBounded<Func<Task>>(64);
    private static readonly Lazy<ModelRoute[]> Registry = new(() => ModelRoute.Load(Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS")));
    private static readonly HttpClient Client = new(new HttpClientHandler { AllowAutoRedirect = false });
    private static readonly Lazy<ModelCluster> Cluster = new(() => new(Registry.Value, Client));

    static StoryHost()
    {
        using (ExecutionContext.SuppressFlow())
            for (int i = 0; i < 8; i++) _ = Task.Run(ConsumeAsync);
    }

    internal static string Routes()
    {
        try { return string.Join("; ", Registry.Value.Select(r => r.Name + ": " + string.Join(",", r.Roles))); }
        catch (Exception ex) when (ex is IOException or InvalidDataException or ArgumentException or System.Text.Json.JsonException) { return "registry unavailable"; }
    }

    internal static bool TryQueue(Func<Task> work) => Queue.Writer.TryWrite(work);

    internal static async Task<ModelCluster.Performance> RunAsync(string root, string worldKey, StoryView v, string command, bool online,
        Func<ValueTask<bool>> authorized, CancellationToken ct)
    {
        var store = new ChronicleStore(root);
        var (verb, args) = StoryDirector.Split(command);
        for (int attempt = 0; attempt < 4; attempt++)
        {
            ct.ThrowIfCancellationRequested();
            var old = await store.ReadAsync(worldKey, ct).ConfigureAwait(false);
            if (old is null && !v.CanDirect) return new("This timeline has not been founded by its leader.");
            if (old != null && verb == "new") return new("That slot already contains a chronicle. Use start to reopen it.");
            var world = old ?? new WorldChronicle();
            var turn = StoryDirector.Step(world, v, verb == "new" ? "start" : command);
            if (!await authorized().ConfigureAwait(false)) return new("This journey no longer belongs to your current party or map.");
            if (!await store.CommitAsync(worldKey, world.Revision, world, ct).ConfigureAwait(false))
            { await Task.Delay(12 * (attempt + 1), ct).ConfigureAwait(false); continue; }
            // World facts are already committed. Slow providers never hold the file lease or any player/map lock.
            if (online && turn.Generate)
            {
                try
                {
                    var result = await Cluster.Value.PerformAsync(world, v, turn, args, ct).ConfigureAwait(false);
                    var latest = await store.ReadAsync(worldKey, ct).ConfigureAwait(false);
                    if (verb == "commission" && result.Proposal is { } suggestion && QuestBoard.Known(suggestion)
                        && latest?.Edition == world.Edition && latest.Revision == world.Revision && latest.Heroes.TryGetValue(v.Character, out var owner)
                        && await authorized().ConfigureAwait(false))
                    {
                        owner.Offer = suggestion;
                        if (await store.CommitAsync(worldKey, latest.Revision, latest, ct).ConfigureAwait(false))
                            return new(result.Text + "\nCommission: " + QuestBoard.Describe(suggestion) + " Use accept.");
                    }
                    if (latest?.Edition != world.Edition) return new("The chapter changed while the witness was speaking. Consult the new ledger.");
                    if (verb is "talk" or "companion" && v.Speakers.FirstOrDefault(s => s.Key == turn.Speaker) is { } author
                        && await authorized().ConfigureAwait(false))
                    {
                        // Remember only words heard by this character. An improvised line is not a public world fact.
                        latest.Witnesses.WriteLetter(v, author, result.Text, true);
                        _ = await store.CommitAsync(worldKey, latest.Revision, latest, ct).ConfigureAwait(false);
                    }
                    return verb == "perform" ? result with { Act = "say", PublicPerformance = true } : result;
                }
                catch (Exception e) when (!ct.IsCancellationRequested && e is IOException or InvalidDataException or System.Text.Json.JsonException or ArgumentException or UnauthorizedAccessException)
                { return new(turn.Text); }
            }
            if (turn.Partner is { } partner && v.Speakers.FirstOrDefault(s => s.Key == partner) is { } other)
                return new(turn.Text + "\n" + other.Name + ": " + (other.Stance == "skeptic" ? "But who saw the mark first?" : "Then let us compare our seals."));
            if (verb == "perform" && turn.Generate) return new(turn.Text, PublicPerformance: true);
            return new(turn.Text, turn.Role == "companion" && args.ToLowerInvariant() is "escort" or "hold" ? args.ToLowerInvariant() : "say");
        }
        return new("Another traveller changed this chronicle. No progress was consumed; please try again.");
    }

    internal static void SignalCompanion(RemotePlayer p, StoryView view, string act)
    {
        var key = view.Speakers.FirstOrDefault(s => s.Companion)?.Key;
        if (key == null || p.Party?.PartyMaster != p || p.Party is not { } party) return;
        foreach (var bot in party.PartyList.OfType<BotPlayer>())
            if (bot.SelectedCharacter is { } character && "bot:" + character.Id.ToString("N") == key)
            { bot.TryQueueNarrativeSignal(p, act == "escort"); return; }
    }

    internal static async ValueTask SendAsync(RemotePlayer p, uint id, string text, CancellationToken ct = default, bool cue = false)
    {
        if (p.Connection is not { Connected: true } connection) return;
        foreach (var frame in StoryWire.Pages(id, text, cue))
        {
            ct.ThrowIfCancellationRequested();
            await MUnique.OpenMU.Network.ConnectionExtensions.SendAsync(connection, () =>
            {
                frame.AsSpan().CopyTo(connection.Output.GetSpan(frame.Length));
                return frame.Length;
            }).ConfigureAwait(false);
        }
    }

    private static async Task ConsumeAsync()
    {
        await foreach (var job in Queue.Reader.ReadAllAsync().ConfigureAwait(false))
        {
            try { await job().ConfigureAwait(false); }
            catch (Exception e) { System.Diagnostics.Trace.TraceWarning("Narrative delivery failed: {0}", e.GetType().Name); }
        }
    }
}
