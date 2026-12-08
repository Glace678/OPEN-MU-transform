// <copyright file="ModelCluster.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 选择模型路线并协调调用、前缀缓存观测、429 退避熔断、半开单探针恢复和本地降级。
// PerformAsync、ReflectAsync、RouteUsage、RouteCacheObservability
// PromptBook 组装上下文；ProviderTransport 返回待验证结果。
// 保持取消归一化、主对话优先占槽、公开/私密边界、熔断和并发槽释放顺序。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.Diagnostics.Metrics;
using System.IO;
using System.Net;
using System.Net.Http;
using System.Text.Json;
using System.Threading;

/// <summary>
/// Finite model calls and separate telemetry for prefix cache stability, threshold eligibility, and provider usage.
/// </summary>
public sealed class ModelCluster
{
    private static readonly SemaphoreSlim Capacity = new(12);
    private static readonly Meter Meter = new("OpenMU.Narrative", "2.0");
    private static readonly Counter<long> Input = Meter.CreateCounter<long>("narrative.input_tokens");
    private static readonly Counter<long> Cached = Meter.CreateCounter<long>("narrative.cached_input_tokens");
    private static readonly Counter<long> Local = Meter.CreateCounter<long>("narrative.local_fallbacks");
    private static readonly Counter<long> CacheEligible = Meter.CreateCounter<long>(
        "narrative.prefix_cache_eligible_requests");
    private static readonly Counter<long> ProviderCacheHits = Meter.CreateCounter<long>(
        "narrative.provider_cache_hits");
    private static readonly Counter<long> RateLimited = Meter.CreateCounter<long>(
        "narrative.rate_limited_fallbacks");

    private readonly Entry[] _routes;
    private readonly ProviderTransport _transport;
    private readonly TimeProvider _time;
    private readonly CounterBox _offline;

    /// <summary>Initializes a new instance of the <see cref="ModelCluster"/> class.</summary>
    /// <param name="routes">Validated operator model routes.</param>
    /// <param name="client">HTTP client used by the transport adapter.</param>
    /// <param name="time">Optional virtual or system time provider for circuit cooldowns.</param>
    /// <param name="previous">Optional prior generation cluster whose unchanged route breakers are preserved.</param>
    public ModelCluster(
        IEnumerable<ModelRoute> routes,
        HttpClient client,
        TimeProvider? time = null,
        ModelCluster? previous = null)
    {
        this._routes = routes.Select(r => CreateEntry(r, previous)).ToArray();
        this._transport = new ProviderTransport(client);
        this._time = time ?? TimeProvider.System;
        this._offline = previous?._offline ?? new CounterBox();
    }

    /// <summary>Gets the total number of turns answered via deterministic local templates.</summary>
    public long LocalReplies => Interlocked.Read(ref this._offline.Value);

    /// <summary>Reads cumulative usage counters for a named route.</summary>
    /// <param name="name">The route name.</param>
    /// <returns>A snapshot of route usage, or <c>null</c> if the route does not exist.</returns>
    public Usage? RouteUsage(string name) =>
        this._routes.FirstOrDefault(r => r.Route.Name == name)?.Stats.Read();

    /// <summary>Reads prefix length, hash stability, threshold eligibility, and rate-limit diagnostics.</summary>
    /// <param name="name">The route name.</param>
    /// <returns>A snapshot of prefix cache observability, or <c>null</c> if the route does not exist.</returns>
    public CacheObservability? RouteCacheObservability(string name) =>
        this._routes.FirstOrDefault(r => r.Route.Name == name)?.Stats.ReadObservability();

    /// <summary>Records an explicit local template fallback without invoking any external provider.</summary>
    public void RecordLocal()
    {
        Interlocked.Increment(ref this._offline.Value);
        Local.Add(1);
    }

    /// <summary>Determines whether a dedicated companion route exists apart from actor/director wildcards.</summary>
    /// <param name="speaker">The companion speaker key.</param>
    /// <returns><c>true</c> if a dedicated companion route is configured; otherwise, <c>false</c>.</returns>
    public bool HasDedicatedCompanion(string speaker) =>
        this._routes.Any(r =>
            r.Route.Roles.Contains(speaker, StringComparer.Ordinal)
            || (r.Route.Roles.Contains("companion", StringComparer.Ordinal)
                && !r.Route.Roles.Any(x => x is "*" or "actor" or "director")));

    /// <summary>Executes a narrative turn across matching model routes with bounded concurrency.</summary>
    /// <param name="w">World chronicle snapshot.</param>
    /// <param name="v">Authorized player scene view.</param>
    /// <param name="t">Prepared story turn.</param>
    /// <param name="input">Player speech or scene prompt.</param>
    /// <param name="ct">Request cancellation token.</param>
    /// <returns>The validated model or local fallback performance.</returns>
    public async Task<Performance> PerformAsync(
        WorldChronicle w,
        StoryView v,
        StoryTurn t,
        string input,
        CancellationToken ct)
    {
        if (!t.Generate)
        {
            return new Performance(t.Text, Panel: t.Panel);
        }

        var partner = ResolvePartner(v, t);
        var hasSecond = partner is not null
            && (t.PublicScene || (partner.Companion && this.HasDedicatedCompanion(partner.Key)));
        var (result, parallelCompanion, partnerFallback) = await this.RunPrimaryAndCompanionAsync(
            w, v, t, input, partner, hasSecond, ct).ConfigureAwait(false);
        if (t.MakeBlueprint)
        {
            return new Performance(t.Text, Blueprint: result?.Blueprint, Panel: t.Panel);
        }

        var line = ComposePrimaryLine(t, result?.Speech);
        if (hasSecond && partner is { } other)
        {
            line = await this.AppendPartnerBeatAsync(w, v, t, other, line, parallelCompanion, partnerFallback, ct)
                .ConfigureAwait(false);
        }

        var order = input.Trim().ToLowerInvariant();
        var localAct = t.Role == "companion" && !t.PublicScene && order is "escort" or "hold" ? order : "say";
        return new Performance(
            line,
            result?.Speech?.Act ?? localAct,
            result?.Speech?.Proposal,
            Panel: t.Panel,
            PrivateLine: result?.Speech?.Line);
    }

    /// <summary>Generates a bounded background memory impression for compacted private witness letters.</summary>
    /// <param name="w">World chronicle snapshot.</param>
    /// <param name="v">Authorized player scene view.</param>
    /// <param name="target">Digest target containing salient quotes.</param>
    /// <param name="ct">Cancellation token.</param>
    /// <returns>A single validated impression line, or <c>null</c> on fallback.</returns>
    public async Task<string?> ReflectAsync(
        WorldChronicle w,
        StoryView v,
        WitnessNetwork.DigestTarget target,
        CancellationToken ct)
    {
        var work = new StoryTurn("reflection", target.Witness, string.Empty, target.Quotes, true);
        var reply = await this.OneAsync(w, v, work, string.Empty, ct, explicitRole: true).ConfigureAwait(false);
        return reply?.Speech?.Line;
    }

    private static Entry CreateEntry(ModelRoute route, ModelCluster? previous)
    {
        var old = previous?._routes.FirstOrDefault(x => x.Route.Name == route.Name);
        var unchanged = old is not null && SameRoute(old.Route, route);
        return new Entry(route, unchanged ? old!.Breaker : new Circuit(), old?.Stats ?? new RouteStats());
    }

    private static StorySpeaker? ResolvePartner(StoryView view, StoryTurn turn)
    {
        if (turn.MakeBlueprint || turn.Partner is null)
        {
            return null;
        }

        return view.Speakers.FirstOrDefault(s => s.Key == turn.Partner);
    }

    private static string ComposePrimaryLine(StoryTurn turn, SpeechEnvelope? speech)
    {
        var line = speech?.Line ?? turn.Text;
        if (speech is not null && (turn.Role == "director" || turn.Speaker == "quartermaster"))
        {
            line += "\n\n" + turn.Text;
        }

        return line;
    }

    private static Reply? ParseReply(
        WorldChronicle world,
        StoryView view,
        StoryTurn turn,
        string text,
        int factCount)
    {
        if (turn.MakeBlueprint)
        {
            var blueprint = BlueprintPatch.Parse(text, world.EnsureBlueprint(), view.Locale);
            return blueprint is null ? null : new Reply(null, blueprint);
        }

        var privatelySpeakingCompanion = turn.Role == "companion" && !turn.PublicScene;
        var speech = SpeechEnvelope.Parse(text, factCount, privatelySpeakingCompanion);
        return speech is not null && view.Locale.FitsSpeech(speech.Line) ? new Reply(speech, null) : null;
    }

    private static bool IsRateLimitOrOverload(HttpStatusCode? status) =>
        status is HttpStatusCode.TooManyRequests
            or HttpStatusCode.ServiceUnavailable
            or (HttpStatusCode)529;

    private static bool IsRecoverableProviderError(Exception ex) =>
        ex is HttpRequestException
            or IOException
            or InvalidDataException
            or JsonException
            or OperationCanceledException
            or InvalidOperationException
            or ArgumentException
            or FormatException;

    private static bool SameRoute(ModelRoute a, ModelRoute b) =>
        a.Api == b.Api
        && a.Endpoint == b.Endpoint
        && a.Model == b.Model
        && a.SecretEnv == b.SecretEnv
        && a.TimeoutMs == b.TimeoutMs
        && a.Window == b.Window
        && a.Cache == b.Cache
        && a.CachedContent == b.CachedContent
        && a.CachedHash == b.CachedHash
        && a.PrefixProfile == b.PrefixProfile
        && a.MinPrefixTokens == b.MinPrefixTokens;

    private static async Task<(bool Entered, bool IsProbe)> TryEnterCircuitAsync(
        Circuit circuit,
        long nowMs,
        CancellationToken ct)
    {
        var openUntil = Volatile.Read(ref circuit.OpenUntil);
        if (openUntil > nowMs)
        {
            return (false, false);
        }

        var halfOpen = openUntil != 0 && Volatile.Read(ref circuit.Failures) >= 2;
        if (halfOpen && Interlocked.CompareExchange(ref circuit.Probing, 1, 0) != 0)
        {
            return (false, false);
        }

        if (!await circuit.Slots.WaitAsync(0, ct).ConfigureAwait(false))
        {
            if (halfOpen)
            {
                Interlocked.Exchange(ref circuit.Probing, 0);
            }

            return (false, false);
        }

        return (true, halfOpen);
    }

    private async Task<(Reply? Primary, Task<Reply?>? Companion, string Fallback)> RunPrimaryAndCompanionAsync(
        WorldChronicle world,
        StoryView view,
        StoryTurn turn,
        string input,
        StorySpeaker? partner,
        bool hasSecond,
        CancellationToken ct)
    {
        // Reserve the primary player turn slot first so an optional companion beat cannot starve the main reply.
        var primary = this.OneAsync(world, view, turn, input, ct);
        if (!hasSecond || turn.PublicScene || partner is null)
        {
            return (await primary.ConfigureAwait(false), null, string.Empty);
        }

        var fallbackKey = partner.Stance == "skeptic" ? "npc.secondSkeptic" : "npc.secondGuide";
        var partnerFallback = view.Locale.Text(fallbackKey);
        var partnerFacts = turn.PartnerFacts ?? [];
        var second = new StoryTurn("companion", partner.Key, partnerFallback, partnerFacts, true, PublicScene: true);
        var parallelCompanion = this.OneAsync(world, view, second, string.Empty, ct);
        await Task.WhenAll(primary, parallelCompanion).ConfigureAwait(false);
        return (await primary.ConfigureAwait(false), parallelCompanion, partnerFallback);
    }

    private async Task<string> AppendPartnerBeatAsync(
        WorldChronicle world,
        StoryView view,
        StoryTurn turn,
        StorySpeaker other,
        string line,
        Task<Reply?>? parallelCompanion,
        string partnerFallback,
        CancellationToken ct)
    {
        Reply? answer;
        if (parallelCompanion is not null)
        {
            answer = await parallelCompanion.ConfigureAwait(false);
        }
        else
        {
            var fallbackKey = other.Stance == "skeptic" ? "npc.secondSkeptic" : "npc.secondGuide";
            partnerFallback = view.Locale.Text(fallbackKey);
            var role = other.Companion ? "companion" : "scene";
            var facts = turn.PartnerFacts ?? [];
            var second = new StoryTurn(role, other.Key, partnerFallback, facts, true, PublicScene: true);
            answer = await this.OneAsync(world, view, second, NarrativeText.Limit(line, 360), ct)
                .ConfigureAwait(false);
        }

        var speakerName = WorldLens.Name(world.EnsureBlueprint(), other, view.Locale);
        return line + "\n\n" + speakerName + " · " + (answer?.Speech?.Line ?? partnerFallback);
    }

    private async Task<Reply?> OneAsync(
        WorldChronicle world,
        StoryView view,
        StoryTurn turn,
        string input,
        CancellationToken ct,
        bool explicitRole = false)
    {
        if (!await Capacity.WaitAsync(0, ct).ConfigureAwait(false))
        {
            this.RecordLocal();
            return null;
        }

        Entry? last = null;
        try
        {
            foreach (var entry in this.SelectCandidates(turn, explicitRole))
            {
                last = entry;
                ct.ThrowIfCancellationRequested();
                var (outcome, reply) = await this.TryInvokeEntryAsync(entry, world, view, turn, input, ct)
                    .ConfigureAwait(false);
                if (outcome)
                {
                    return reply;
                }
            }
        }
        finally
        {
            Capacity.Release();
        }

        last?.Stats.Fallback();
        this.RecordLocal();
        return null;
    }

    private IEnumerable<Entry> SelectCandidates(StoryTurn turn, bool explicitRole) =>
        this._routes
            .Where(x => explicitRole
                ? x.Route.Roles.Contains(turn.Role, StringComparer.Ordinal)
                : x.Route.Matches(turn))
            .OrderByDescending(x => x.Route.Roles.Contains(turn.Speaker, StringComparer.Ordinal))
            .ThenByDescending(x => x.Route.Roles.Contains(turn.Role, StringComparer.Ordinal))
            .Take(2);

    private async Task<(bool Succeeded, Reply? Reply)> TryInvokeEntryAsync(
        Entry entry,
        WorldChronicle world,
        StoryView view,
        StoryTurn turn,
        string input,
        CancellationToken ct)
    {
        var circuit = entry.Breaker;
        var nowMs = this._time.GetUtcNow().ToUnixTimeMilliseconds();
        var (entered, isProbe) = await TryEnterCircuitAsync(circuit, nowMs, ct).ConfigureAwait(false);
        if (!entered)
        {
            return (false, null);
        }

        try
        {
            var route = entry.Route;
            var prompt = PromptBook.Build(
                world, view, turn, input, route.Window, route.PrefixProfile, route.MinPrefixTokens);
            if (prompt is null || !prompt.VerifyPrefixHash())
            {
                return (false, null);
            }

            var answer = await this.SendTrackedAsync(entry, prompt, ct).ConfigureAwait(false);
            var parsed = ParseReply(world, view, turn, answer.Text, prompt.Facts);
            if (parsed is null)
            {
                throw new InvalidDataException("Invalid structured output.");
            }

            Interlocked.Exchange(ref circuit.Failures, 0);
            Interlocked.Exchange(ref circuit.OpenUntil, 0);
            return (true, parsed);
        }
        catch (Exception ex) when (ct.IsCancellationRequested && ex is IOException or HttpRequestException)
        {
            throw new OperationCanceledException(ex.Message, ex, ct);
        }
        catch (Exception ex) when (!ct.IsCancellationRequested && IsRecoverableProviderError(ex))
        {
            this.RecordCircuitFailure(entry, ex, isProbe);
            return (false, null);
        }
        finally
        {
            if (isProbe)
            {
                Interlocked.Exchange(ref circuit.Probing, 0);
            }

            circuit.Slots.Release();
        }
    }

    private async Task<ProviderTransport.Answer> SendTrackedAsync(
        Entry entry,
        PromptBook prompt,
        CancellationToken ct)
    {
        var route = entry.Route;
        var eligible = route.EffectiveMinPrefixTokens > 0
            && prompt.EstimatedPrefixTokens >= route.EffectiveMinPrefixTokens;
        entry.Stats.Request(prompt, eligible);
        if (eligible)
        {
            CacheEligible.Add(1, new KeyValuePair<string, object?>("route", route.Name));
        }

        using var timeout = CancellationTokenSource.CreateLinkedTokenSource(ct);
        timeout.CancelAfter(route.TimeoutMs);
        var answer = await this._transport.InvokeAsync(route, prompt, timeout.Token).ConfigureAwait(false);
        entry.Stats.Response(answer.Input, answer.Cached);
        var tag = new KeyValuePair<string, object?>("route", route.Name);
        Input.Add(answer.Input, tag);
        Cached.Add(answer.Cached, tag);
        if (answer.Cached > 0)
        {
            ProviderCacheHits.Add(1, tag);
        }

        return answer;
    }

    private void RecordCircuitFailure(Entry entry, Exception ex, bool isProbe)
    {
        var circuit = entry.Breaker;
        var now = this._time.GetUtcNow();
        if (ex is ProviderTransport.HttpStatusException httpEx && IsRateLimitOrOverload(httpEx.StatusCode))
        {
            entry.Stats.RecordRateLimit();
            RateLimited.Add(1, new KeyValuePair<string, object?>("route", entry.Route.Name));
            var rawSeconds = (httpEx.RetryAfter ?? TimeSpan.FromSeconds(30)).TotalSeconds;
            var delaySeconds = Math.Clamp(rawSeconds, 5.0, 120.0);
            var failures = Interlocked.Increment(ref circuit.Failures);
            if (failures < 2)
            {
                Interlocked.Exchange(ref circuit.Failures, 2);
            }

            Interlocked.Exchange(ref circuit.OpenUntil, now.AddSeconds(delaySeconds).ToUnixTimeMilliseconds());
            return;
        }

        if (isProbe || Interlocked.Increment(ref circuit.Failures) >= 2)
        {
            Interlocked.Exchange(ref circuit.OpenUntil, now.AddSeconds(30).ToUnixTimeMilliseconds());
        }
    }

    /// <summary>Validated narrative performance ready for delivery or post-turn verification.</summary>
    /// <param name="Text">Rendered character or director prose.</param>
    /// <param name="Act">Validated speech act or companion coordination verb.</param>
    /// <param name="Proposal">Optional enumerated commission proposal.</param>
    /// <param name="PublicPerformance">Whether the output targets a public companion stage.</param>
    /// <param name="Blueprint">Optional validated genesis blueprint patch.</param>
    /// <param name="Panel">Optional localized status panel.</param>
    /// <param name="PrivateLine">Optional unmerged private speaker utterance for letter archival.</param>
    public sealed record Performance(
        string Text,
        string Act = "say",
        string? Proposal = null,
        bool PublicPerformance = false,
        BlueprintPatch? Blueprint = null,
        ChroniclePanel? Panel = null,
        string? PrivateLine = null);

    /// <summary>Per-route request, token, local prefix reuse, and fallback counters.</summary>
    /// <param name="Requests">Total outbound requests attempted on this route.</param>
    /// <param name="InputTokens">Total prompt tokens reported by the provider.</param>
    /// <param name="CachedTokens">Total cached prompt tokens reported by the provider.</param>
    /// <param name="RepeatedPrefixes">Requests that reused a previously observed SHA-256 prefix hash.</param>
    /// <param name="Fallbacks">Turns where this route was the final failed attempt before local fallback.</param>
    public sealed record Usage(
        long Requests,
        long InputTokens,
        long CachedTokens,
        long RepeatedPrefixes,
        long Fallbacks);

    /// <summary>Detailed prefix cache diagnostics separating local threshold/hash eligibility from hits.</summary>
    /// <param name="Requests">Total requests sent on this route.</param>
    /// <param name="StaticPrefixRequests">Requests assembled with isolated <c>static</c> prefixes.</param>
    /// <param name="ThresholdEligibleRequests">Requests meeting the route's target cache floor.</param>
    /// <param name="ProviderCacheHitResponses">Responses where the provider reported <c>Cached &gt; 0</c>.</param>
    /// <param name="RateLimitedFallbacks">Failures caused by HTTP 429/503/529 responses.</param>
    /// <param name="LastPrefixBytes">UTF-8 byte length of the most recent prefix on this route.</param>
    /// <param name="LastEstimatedPrefixTokens">Token floor estimate of the most recent prefix.</param>
    /// <param name="LastPrefixHash">SHA-256 hex digest of the most recent prefix sent on this route.</param>
    public sealed record CacheObservability(
        long Requests,
        long StaticPrefixRequests,
        long ThresholdEligibleRequests,
        long ProviderCacheHitResponses,
        long RateLimitedFallbacks,
        int LastPrefixBytes,
        int LastEstimatedPrefixTokens,
        string? LastPrefixHash);

    private sealed record Reply(SpeechEnvelope? Speech, BlueprintPatch? Blueprint);

    private sealed record Entry(ModelRoute Route, Circuit Breaker, RouteStats Stats);

    private sealed class CounterBox
    {
        internal long Value;
    }

    private sealed class Circuit
    {
        internal readonly SemaphoreSlim Slots = new(4);
        internal int Failures;
        internal long OpenUntil;
        internal int Probing;
    }

    private sealed class RouteStats
    {
        private readonly object _lock = new();
        private readonly HashSet<string> _hashes = new(StringComparer.Ordinal);
        private readonly Queue<string> _order = new();
        private long _requests;
        private long _input;
        private long _cached;
        private long _reuse;
        private long _fallback;
        private long _staticRequests;
        private long _eligibleRequests;
        private long _cacheHitResponses;
        private long _rateLimits;
        private int _lastPrefixBytes;
        private int _lastPrefixTokens;
        private string? _lastHash;

        internal void Request(PromptBook prompt, bool eligible)
        {
            lock (this._lock)
            {
                this._requests++;
                this._lastPrefixBytes = prompt.PrefixBytes;
                this._lastPrefixTokens = prompt.EstimatedPrefixTokens;
                this._lastHash = prompt.Hash;
                if (prompt.IsStaticPrefix)
                {
                    this._staticRequests++;
                }

                if (eligible)
                {
                    this._eligibleRequests++;
                }

                if (!this._hashes.Add(prompt.Hash))
                {
                    this._reuse++;
                    return;
                }

                this._order.Enqueue(prompt.Hash);
                if (this._order.Count > 96)
                {
                    this._hashes.Remove(this._order.Dequeue());
                }
            }
        }

        internal void Response(long input, long cached)
        {
            lock (this._lock)
            {
                this._input += input;
                this._cached += cached;
                if (cached > 0)
                {
                    this._cacheHitResponses++;
                }
            }
        }

        internal void Fallback() => Interlocked.Increment(ref this._fallback);

        internal void RecordRateLimit() => Interlocked.Increment(ref this._rateLimits);

        internal Usage Read()
        {
            lock (this._lock)
            {
                return new Usage(
                    this._requests,
                    this._input,
                    this._cached,
                    this._reuse,
                    Interlocked.Read(ref this._fallback));
            }
        }

        internal CacheObservability ReadObservability()
        {
            lock (this._lock)
            {
                return new CacheObservability(
                    this._requests,
                    this._staticRequests,
                    this._eligibleRequests,
                    this._cacheHitResponses,
                    Interlocked.Read(ref this._rateLimits),
                    this._lastPrefixBytes,
                    this._lastPrefixTokens,
                    this._lastHash);
            }
        }
    }
}
