// Licensed under the MIT License. See LICENSE in the project root.
namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Diagnostics.Metrics;
using System.IO;
using System.Net.Http;
using System.Text.Json;
using System.Threading;

/// <summary>Bounded scene coordination. Routes share data, never hidden reasoning, KV tensors or engine pointers.</summary>
public sealed class ModelCluster
{
    private static readonly Meter Meter = new("OpenMU.Narrative", "1.0");
    private static readonly Counter<long> Inputs = Meter.CreateCounter<long>("narrative.input_tokens");
    private static readonly Counter<long> Cached = Meter.CreateCounter<long>("narrative.cached_input_tokens");
    private static readonly Counter<long> Fallbacks = Meter.CreateCounter<long>("narrative.local_fallbacks");
    private readonly (ModelRoute Route, Circuit Breaker)[] _routes;
    private readonly ProviderTransport _transport;
    private readonly SemaphoreSlim _capacity = new(12);
    private readonly TimeProvider _time;
    public ModelCluster(IEnumerable<ModelRoute> routes, HttpClient client, TimeProvider? time = null)
    {
        this._routes = routes.Select(r => (r, new Circuit())).ToArray();
        this._transport = new(client);
        this._time = time ?? TimeProvider.System;
    }

    public sealed record Performance(string Text, string Act = "say", string? Proposal = null, bool PublicPerformance = false);
    public async Task<Performance> PerformAsync(WorldChronicle w, StoryView v, StoryTurn turn, string input, CancellationToken ct)
    {
        if (!turn.Generate) return new(turn.Text);
        var first = await this.OneAsync(w, v, turn, input, ct).ConfigureAwait(false);
        var result = first?.Line ?? turn.Text;
        // Canonical objectives always remain visible; an unreliable narrator is not the quest log.
        if (first != null && turn.Role is "genesis" or "director") result += "\n" + turn.Text;
        if (turn.Partner is not null && v.Speakers.FirstOrDefault(s => s.Key == turn.Partner) is { } other)
        {
            var facts = w.Witnesses.Recall(v, other).Where(WitnessNetwork.IsPublic);
            var second = new StoryTurn("scene", other.Key, other.Stance == "skeptic" ? "A report is not a witness. Who saw it first?" :
                "Let us compare the two seals before we decide.", new[] { "Speaking as " + other.Name, "Stance: " + other.Stance, WorldLens.Persona(w.Lore, other) }.Concat(facts).ToArray(), true);
            // Never forward the first role's private prompt or letters. Only the displayed sentence from this public scene.
            var answer = await this.OneAsync(w, v, second, NarrativeText.Limit(result, 384), ct).ConfigureAwait(false);
            result += "\n" + other.Name + ": " + (answer?.Line ?? second.Text);
        }
        var localAct = turn.Role == "companion" && input.Trim().ToLowerInvariant() is "escort" or "hold" ? input.Trim().ToLowerInvariant() : "say";
        return new(result, first?.Act ?? localAct, first?.Proposal);
    }

    private async Task<SpeechEnvelope?> OneAsync(WorldChronicle w, StoryView v, StoryTurn t, string input, CancellationToken ct)
    {
        if (!await this._capacity.WaitAsync(0, ct).ConfigureAwait(false)) { Fallbacks.Add(1); return null; }
        try
        {
            var choices = this._routes.Where(x => x.Route.Matches(t))
                .OrderByDescending(x => x.Route.Roles.Contains(t.Speaker, StringComparer.Ordinal)).Take(2);
            foreach (var (r, circuit) in choices)
            {
                ct.ThrowIfCancellationRequested();
                if (Volatile.Read(ref circuit.OpenUntil) > this._time.GetUtcNow().ToUnixTimeMilliseconds() || !await circuit.Slots.WaitAsync(0, ct).ConfigureAwait(false)) continue;
                try
                {
                    var p = PromptBook.Build(w, v, t, input, r.Window);
                    if (p is null) continue;
                    using var timeout = CancellationTokenSource.CreateLinkedTokenSource(ct);
                    timeout.CancelAfter(r.TimeoutMs);
                    var answer = await this._transport.InvokeAsync(r, p, timeout.Token).ConfigureAwait(false);
                    Inputs.Add(answer.Input, new KeyValuePair<string, object?>("route", r.Name));
                    Cached.Add(answer.Cached, new KeyValuePair<string, object?>("route", r.Name));
                    var envelope = SpeechEnvelope.Parse(answer.Text, p.Facts, t.Role == "companion") ?? throw new InvalidDataException("Invalid utterance.");
                    Interlocked.Exchange(ref circuit.Failures, 0);
                    return envelope;
                }
                catch (Exception ex) when (!ct.IsCancellationRequested && ex is HttpRequestException or IOException or InvalidDataException or OperationCanceledException or JsonException or InvalidOperationException or FormatException or ArgumentException)
                {
                    if (Interlocked.Increment(ref circuit.Failures) >= 2)
                        Interlocked.Exchange(ref circuit.OpenUntil, this._time.GetUtcNow().AddSeconds(30).ToUnixTimeMilliseconds());
                }
                finally { circuit.Slots.Release(); }
            }
        }
        finally { this._capacity.Release(); }
        Fallbacks.Add(1);
        return null;
    }

    private sealed class Circuit
    {
        internal readonly SemaphoreSlim Slots = new(4);
        internal int Failures;
        internal long OpenUntil;
    }
}
