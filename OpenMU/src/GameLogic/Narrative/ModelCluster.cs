// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 选择模型路线并协调调用、限流和降级。
// PerformAsync
// PromptBook 组装上下文；提供方传输返回待验证结果。
// 保持取消、公开/私密边界、熔断和并发槽释放顺序。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Diagnostics.Metrics;
using System.IO;
using System.Net.Http;
using System.Text.Json;
using System.Threading;

/// <summary>Finite model calls and separate telemetry for cache affinity and provider-reported usage.</summary>
public sealed class ModelCluster
{
    private static readonly SemaphoreSlim Capacity = new(12);
    private static Reply? ParseReply(
        WorldChronicle world, StoryView view, StoryTurn turn, string text, int factCount)
    {
        if (turn.MakeBlueprint)
        {
            var blueprint = BlueprintPatch.Parse(text, world.EnsureBlueprint(), view.Locale);
            return blueprint is null ? null : new(null, blueprint);
        }

        var privatelySpeakingCompanion = turn.Role == "companion" && !turn.PublicScene;
        var speech = SpeechEnvelope.Parse(text, factCount, privatelySpeakingCompanion);
        return speech is not null && view.Locale.FitsSpeech(speech.Line) ? new(speech, null) : null;
    }

    private static readonly Meter Meter = new("OpenMU.Narrative","2.0");
    private static readonly Counter<long> Input = Meter.CreateCounter<long>("narrative.input_tokens");
    private static readonly Counter<long> Cached = Meter.CreateCounter<long>("narrative.cached_input_tokens");
    private static readonly Histogram<int> PrefixSize = Meter.CreateHistogram<int>("narrative.prefix_bytes");
    private static readonly Counter<long> Local = Meter.CreateCounter<long>("narrative.local_fallbacks");
    private readonly Entry[] _routes;
    private readonly ProviderTransport _transport;
    private readonly TimeProvider _time;
    private readonly CounterBox _offline;

    public ModelCluster(IEnumerable<ModelRoute> routes,HttpClient client,TimeProvider? time=null,ModelCluster? previous=
        null)
    {
        this._routes = routes.Select(r =>
        {
            var old = previous?._routes.FirstOrDefault(x => x.Route.Name == r.Name);
            var unchanged = old != null && SameRoute(old.Route,r);
            return new Entry(r,unchanged ? old!.Breaker : new(),old?.Stats ?? new());
        }).ToArray();
        this._transport = new(client); this._time = time ?? TimeProvider.System;
        this._offline = previous?._offline ?? new();
    }

    public sealed record Performance(string Text,string Act="say",string? Proposal=null,bool PublicPerformance=false,
        BlueprintPatch? Blueprint=null,
        ChroniclePanel? Panel=null,string? PrivateLine=null,string? PrivateNotice=null);
    public sealed record Usage(long Requests,long InputTokens,long CachedTokens,long RepeatedPrefixes,long Fallbacks);
    public Usage? RouteUsage(string name) => this._routes.FirstOrDefault(r => r.Route.Name == name)?.Stats.Read();
    public long LocalReplies => Interlocked.Read(ref this._offline.Value);

    public void RecordLocal()
    {
        Interlocked.Increment(ref this._offline.Value);
        Local.Add(1);
    }

    public bool HasDedicatedCompanion(string speaker) => this._routes.Any(r => r.Route.Roles.Contains(speaker,
        StringComparer.Ordinal) ||
        r.Route.Roles.Contains("companion",StringComparer.Ordinal) && !r.Route.Roles.Any(x
            => x is "*" or "actor" or "director"));

    public async Task<Performance> PerformAsync(WorldChronicle w,StoryView v,StoryTurn t,string input,
        CancellationToken ct)
    {
        if (!t.Generate) return new(t.Text, Panel: t.Panel, PrivateNotice: t.PrivateNotice);
        var partner = !t.MakeBlueprint && t.Partner is not null
            ? v.Speakers.FirstOrDefault(s => s.Key == t.Partner)
            : null;
        var secondSpeaker = partner is not null
            && (t.PublicScene || (partner.Companion && this.HasDedicatedCompanion(partner.Key)))
            ? partner
            : null;
        var partnerFallback = "";
        if (secondSpeaker is not null)
        {
            var fallbackKey = secondSpeaker.Stance == "skeptic" ? "npc.secondSkeptic" : "npc.secondGuide";
            partnerFallback = v.Locale.Text(fallbackKey);
        }

        Task<Reply?>? parallelCompanion = null;
        if (secondSpeaker is not null && !t.PublicScene)
        {
            var second = new StoryTurn("companion", secondSpeaker.Key, partnerFallback, t.PartnerFacts ?? [], true,
                PublicScene: true);
            // Launch companion beat concurrently: it never receives any private input or first-model output.
            parallelCompanion = this.OneAsync(w, v, second, "", ct);
        }

        Reply? result;
        if (parallelCompanion != null)
        {
            var primary = this.OneAsync(w,v,t,input,ct);
            await Task.WhenAll(primary,parallelCompanion).ConfigureAwait(false);
            result = await primary.ConfigureAwait(false);
        }
        else
        {
            result = await this.OneAsync(w,v,t,input,ct).ConfigureAwait(false);
        }

        if (t.MakeBlueprint)
            return new(t.Text, Blueprint: result?.Blueprint, Panel: t.Panel, PrivateNotice: t.PrivateNotice);
        var speech = result?.Speech;
        var line = speech?.Line ?? t.Text;
        var privateLine = speech?.Line;
        if (speech != null && (t.Role == "director" || t.Speaker == "quartermaster")) line += "\n\n" + t.Text;
        if (secondSpeaker is not null)
        {
            Reply? answer;
            if (parallelCompanion != null)
            {
                answer = await parallelCompanion.ConfigureAwait(false);
            }
            else
            {
                var second = new StoryTurn(secondSpeaker.Companion ? "companion" : "scene", secondSpeaker.Key,
                    partnerFallback, t.PartnerFacts ?? [], true, PublicScene: true);
                answer = await this.OneAsync(w, v, second, NarrativeText.Limit(line, 360), ct).ConfigureAwait(false);
            }

            line += "\n\n" + WorldLens.Name(w.EnsureBlueprint(), secondSpeaker, v.Locale) + " · "
                + (answer?.Speech?.Line ?? partnerFallback);
        }

        var order = input.Trim().ToLowerInvariant();
        var localAct = t.Role == "companion" && !t.PublicScene && order is "escort" or "hold" ? order : "say";
        return new(line, speech?.Act ?? localAct, speech?.Proposal, Panel: t.Panel, PrivateLine: privateLine,
            PrivateNotice: t.PrivateNotice);
    }

    public async Task<string?> ReflectAsync(WorldChronicle w,StoryView v,WitnessNetwork.DigestTarget target,
        CancellationToken ct)
    {
        var work = new StoryTurn("reflection",target.Witness,"",target.Quotes,true);
        return (await this.OneAsync(w,v,work,"",ct,explicitRole:true).ConfigureAwait(false))?.Speech?.Line;
    }

    private async Task<Reply?> OneAsync(WorldChronicle w,StoryView v,StoryTurn t,string input,CancellationToken ct,
        bool explicitRole=false)
    {
        if (!await Capacity.WaitAsync(0,ct).ConfigureAwait(false)) { this.RecordLocal(); return null; }
        Entry? last = null;
        try
        {
            var choices = this._routes.Where(x => explicitRole ? x.Route.Roles.Contains(t.Role,StringComparer.Ordinal)
                : x.Route.Matches(t))
                .OrderByDescending(x=>x.Route.Roles.Contains(t.Speaker,StringComparer.Ordinal))
                .ThenByDescending(x=>x.Route.Roles.Contains(t.Role,StringComparer.Ordinal)).Take(2);
            foreach (var entry in choices)
            {
                last = entry;
                ct.ThrowIfCancellationRequested();
                var reply = await this.InvokeRouteAsync(entry, w, v, t, input, ct).ConfigureAwait(false);
                if (reply != null)
                {
                    return reply;
                }
            }
        }
        finally { Capacity.Release(); }
        last?.Stats.Fallback();
        this.RecordLocal();
        return null;
    }

    private async Task<Reply?> InvokeRouteAsync(
        Entry entry, WorldChronicle w, StoryView v, StoryTurn t, string input, CancellationToken ct)
    {
        var route = entry.Route;
        var circuit = entry.Breaker;
        if (!await circuit.Slots.WaitAsync(0, ct).ConfigureAwait(false))
        {
            return null;
        }

        if (!circuit.TryEnter(this._time.GetUtcNow().ToUnixTimeMilliseconds(), out var lease))
        {
            circuit.Slots.Release();
            return null;
        }

        var settled = false;
        try
        {
            var prompt = PromptBook.Build(w, v, t, input, route.Window, route.PrefixProfile, route.PrefixMinimumTokens);
            if (prompt == null)
            {
                circuit.ReleaseUnusedProbe(lease);
                settled = true;
                return null;
            }

            using var timeout = CancellationTokenSource.CreateLinkedTokenSource(ct);
            timeout.CancelAfter(route.TimeoutMs);
            entry.Stats.Request(prompt.Hash);
            PrefixSize.Record(System.Text.Encoding.UTF8.GetByteCount(prompt.Prefix),
                new KeyValuePair<string, object?>("tier", prompt.Tier));
            var answer = await this._transport.InvokeAsync(route, prompt, timeout.Token).ConfigureAwait(false);
            entry.Stats.Response(answer.Input, answer.Cached);
            Input.Add(answer.Input, new KeyValuePair<string, object?>("route", route.Name));
            Cached.Add(answer.Cached, new KeyValuePair<string, object?>("route", route.Name));
            var parsed = ParseReply(w, v, t, answer.Text, prompt.Facts);
            if (parsed == null)
            {
                throw new InvalidDataException("Invalid structured output.");
            }

            circuit.RecordSuccess(lease);
            settled = true;
            return parsed;
        }
        catch (Exception ex) when (!ct.IsCancellationRequested && IsTransientFailure(ex))
        {
            circuit.RecordFailure(lease, this._time.GetUtcNow().ToUnixTimeMilliseconds());
            settled = true;
            return null;
        }
        finally
        {
            if (lease.IsProbe && !settled)
            {
                circuit.RecordFailure(lease, this._time.GetUtcNow().ToUnixTimeMilliseconds());
            }

            circuit.Slots.Release();
        }
    }

    private static bool IsTransientFailure(Exception ex) =>
        ex is HttpRequestException or IOException or InvalidDataException or JsonException
            or OperationCanceledException or InvalidOperationException
            or ArgumentException or FormatException;

    private static bool SameRoute(ModelRoute a, ModelRoute b) => a.Api == b.Api && a.Endpoint == b.Endpoint
        && a.Model == b.Model && a.SecretEnv == b.SecretEnv && a.TimeoutMs == b.TimeoutMs && a.Window == b.Window
        && a.Cache == b.Cache && a.CachedContent == b.CachedContent && a.CachedHash == b.CachedHash
        && a.PrefixProfile == b.PrefixProfile && a.PrefixMinimumTokens == b.PrefixMinimumTokens;

    private enum CircuitState
    {
        Closed,
        Open,
        HalfOpen,
    }

    private readonly record struct CircuitLease(long Epoch, bool IsProbe);
    private sealed record Reply(SpeechEnvelope? Speech,BlueprintPatch? Blueprint);
    private sealed record Entry(ModelRoute Route,Circuit Breaker,RouteStats Stats);
    private sealed class CounterBox { internal long Value; }
    private sealed class Circuit
    {
        private const int FailureThreshold = 2;
        private const long CooldownMs = 30_000;
        internal readonly SemaphoreSlim Slots = new(4);
        private readonly object _gate = new();
        private CircuitState _state = CircuitState.Closed;
        private int _failures;
        private long _openUntilMs;
        private long _epoch;

        internal bool TryEnter(long nowMs, out CircuitLease lease)
        {
            lock (this._gate)
            {
                if (this._state == CircuitState.Closed)
                {
                    lease = new(this._epoch, false);
                    return true;
                }

                if (this._state == CircuitState.Open && nowMs >= this._openUntilMs)
                {
                    this._state = CircuitState.HalfOpen;
                    this._epoch++;
                    lease = new(this._epoch, true);
                    return true;
                }

                lease = default;
                return false;
            }
        }

        internal void RecordSuccess(CircuitLease lease)
        {
            lock (this._gate)
            {
                if (lease.Epoch != this._epoch)
                {
                    return;
                }

                this._state = CircuitState.Closed;
                this._failures = 0;
                this._openUntilMs = 0;
                this._epoch++;
            }
        }

        internal void RecordFailure(CircuitLease lease, long nowMs)
        {
            lock (this._gate)
            {
                if (lease.Epoch != this._epoch)
                {
                    return;
                }

                if (lease.IsProbe)
                {
                    this._state = CircuitState.Open;
                    this._failures = FailureThreshold;
                    this._openUntilMs = nowMs + CooldownMs;
                    this._epoch++;
                    return;
                }

                this._failures++;
                if (this._failures >= FailureThreshold)
                {
                    this._state = CircuitState.Open;
                    this._openUntilMs = nowMs + CooldownMs;
                }
            }
        }

        internal void ReleaseUnusedProbe(CircuitLease lease)
        {
            lock (this._gate)
            {
                if (lease.IsProbe && lease.Epoch == this._epoch && this._state == CircuitState.HalfOpen)
                {
                    this._state = CircuitState.Open;
                }
            }
        }
    }

    private sealed class RouteStats
    {
        private readonly object _lock=new();
        private readonly HashSet<string> _hashes=new(StringComparer.Ordinal);
        private readonly Queue<string> _order=new();
        private long _requests,_input,_cached,_reuse,_fallback;
        internal void Request(string hash)
        {
            lock (this._lock)
            {
                this._requests++;
                if (!this._hashes.Add(hash)) { this._reuse++; return; }
                this._order.Enqueue(hash);
                if (this._order.Count>96) this._hashes.Remove(this._order.Dequeue());
            }
        }

        internal void Response(long input,
            long cached) { lock (this._lock) { this._input+=input; this._cached+=cached; } }
        internal void Fallback() => Interlocked.Increment(ref this._fallback);
        internal Usage Read() { lock (this._lock) return new(this._requests,this._input,this._cached,this._reuse,
            Interlocked.Read(ref this._fallback)); }
    }
}
