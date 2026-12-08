using System.Net;
using System.Text;
using System.Text.Json;
using MUnique.OpenMU.GameLogic.Narrative;
using static NarrativeContract.Program;

namespace NarrativeContract;

internal static class ClusterChecks
{
    public static async Task Run()
    {
        var w = new WorldChronicle(); var v = View("0", "house", Guid.NewGuid(), Ana, Beren);
        w.Witnesses.Meet(v);
        w.Witnesses.WriteLetter(v, Ana, "secret-first"); w.Witnesses.WriteLetter(v, Beren, "secret-second");
        var a = StoryDirector.Step(w, v, "scene"); var a2 = a with { Speaker = "other", Evidence = ["unrelated history"] };
        var p = PromptBook.Build(w, v, a, "你从哪来", 4096)!;
        var q = PromptBook.Build(w, v with { Now = v.Now.AddDays(2), Character = Guid.NewGuid(), Neighbours = ["1", "2"] }, a2, "different input", 4096)!;
        Check(p.Hash == q.Hash && Encoding.UTF8.GetBytes(p.Prefix).SequenceEqual(Encoding.UTF8.GetBytes(q.Prefix)) && p.Suffix != q.Suffix,
            "Stable prefix across roles, dictionary order, time and history");
        var huge = a with { Evidence = Enumerable.Repeat(new string('界', 450), 16).ToArray() };
        var tiny = PromptBook.Build(w, v, huge, new string('界', 1000), 4096)!;
        Check(Encoding.UTF8.GetByteCount(tiny.Prefix + tiny.Suffix) <= 4096 - 830 && tiny.Facts < 16, "Small context budgets actual serialized bytes");
        Check(PromptBook.Build(w, v, a, "", 1024) == null, "Impossible window falls back");
        const string good = "{\"act\":\"say\",\"line\":\"The seal rings twice.\",\"facts\":[0]}";
        Check(SpeechEnvelope.Parse("<think>discard</think>\n```json\n" + good + "\n```", 1, false)?.Line == "The seal rings twice.", "Thinking and fences stripped");
        foreach (var bad in new[] { "<think>unfinished", good.Replace("[0]", "[4]"), good.Replace("say", "execute"), good.Replace("[0]", "[0,0]"), good.Replace("say", "escort"), good.Replace("\"act\":", "\"reward\":3,\"act\":") })
            Check(SpeechEnvelope.Parse(bad, 1, false) == null, "Reject invalid intent or fabricated facts");
        Check(SpeechEnvelope.Parse(good.Replace("\"facts\":", "\"proposal\":\"parley\",\"facts\":"), 1, false)?.Proposal == "parley", "Only enumerated commission proposals");
        var traces = new List<(string Route, string Body)>();
        using var client = new HttpClient(new Handler(async (req, ct) =>
        {
            var uri = req.RequestUri!.AbsolutePath; var body = await req.Content!.ReadAsStringAsync(ct);
            lock (traces) traces.Add((uri, body));
            if (uri == "/slow") { await Task.Delay(Timeout.Infinite, ct); throw new InvalidOperationException(); }
            if (uri == "/bad") return Reply(JsonSerializer.Serialize(new { choices = new[] { new { message = new { content = "{\"reward\":99}" } } } }));
            if (uri == "/actor")
            {
                var left = JsonSerializer.Serialize(new { choices = new[] { new { delta = new { content = "<think>hidden</think>" + good[..18] } } } });
                var right = JsonSerializer.Serialize(new { choices = new[] { new { delta = new { content = good[18..] } } }, usage = new { prompt_tokens = 111, prompt_tokens_details = new { cached_tokens = 75 } } });
                return Reply("data: " + left + "\n\ndata: " + right + "\n\ndata: [DONE]\n", "text/event-stream");
            }
            if (uri == "/scene") return Reply(JsonSerializer.Serialize(new { content = new[] { new { type = "text", text = good } }, usage = new { input_tokens = 40, cache_read_input_tokens = 60 } }));
            return Reply(JsonSerializer.Serialize(new { candidates = new[] { new { content = new { parts = new[] { new { text = good } } } } }, usageMetadata = new { promptTokenCount = 87, cachedContentTokenCount = 47 } }));
        }));
        ModelRoute R(string name, string api, string[] roles, string cache = "implicit") => new(name, api, "https://fixture.invalid/" + name, name, roles, 4096, name == "slow" ? 60 : 1000, Cache: cache);
        var cluster = new ModelCluster([R("slow", "openai", ["actor"]), R("actor", "openai", ["actor"], "openai"), R("scene", "anthropic", ["scene"], "anthropic")], client);
        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        using var heldClient = new HttpClient(new Handler(async (_, token) =>
        {
            entered.TrySetResult();
            await release.Task.WaitAsync(token);
            return Reply(JsonSerializer.Serialize(new { choices = new[] { new { message = new { content = good } } } }));
        }));
        var heldCluster = new ModelCluster([R("held", "openai", ["actor"]) with { TimeoutMs = 30000 }], heldClient);
        var held = heldCluster.PerformAsync(w, v, a with { Partner = null }, "at the bell", default);
        try
        {
            await entered.Task.WaitAsync(TimeSpan.FromSeconds(10));
            Check(!held.IsCompleted, "The game caller returns while the model transport is explicitly held");
        }
        finally { release.TrySetResult(); }
        await held;
        var performance = await cluster.PerformAsync(w, v, a, "at the bell", default);
        Check(performance.Text.Contains("Beren ·") && performance.Text.Contains("rings twice") && traces.Count == 3, "Finite scene, slow primary -> heterogeneous fallback -> one reply");
        Check(traces.All(t => !t.Body.Contains("secret-first") && !t.Body.Contains("secret-second")), "No private letters forwarded into either scene prompt");
        Check(traces.Any(t => t.Route == "/actor" && t.Body.Contains("prompt_cache_key")) && traces.Last().Body.Contains("cache_control"), "Adapter cache controls");
        var gem = R("gem", "gemini", ["*"], "gemini") with { CachedHash = p.Hash, CachedContent = "cachedContents/example" };
        var answer = await new ProviderTransport(client).InvokeAsync(gem, p, default);
        Check(answer.Input == 87 && answer.Cached == 47 && traces.Last().Body.Contains("cachedContents/example"), "Gemini explicit cache identity and real usage");
        var changed = p with { Hash = "bad" };
        await new ProviderTransport(client).InvokeAsync(gem, changed, default); Check(!traces.Last().Body.Contains("cachedContents/example"), "Never reuse cached handle for altered prefix");
        var solo = new ModelCluster([R("bad", "openai", ["*"])], client); int before = traces.Count;
        for (int i = 0; i < 3; i++) Check((await solo.PerformAsync(w, v, a with { Partner = null }, "", default)).Text == a.Text, "Local fallback on invalid provider");
        Check(traces.Count - before == 2, "Open circuit bypasses third failure");
        Check((await new ModelCluster([], client).PerformAsync(w, v, a with { Partner = null }, "", default)).Text == a.Text, "No providers required");
        var noRoutes = new ModelCluster([], client);
        Check((await noRoutes.PerformAsync(w, v, a with { Role = "companion", Partner = null, PublicScene = false }, "hold", default)).Act == "hold" &&
            (await noRoutes.PerformAsync(w, v, a with { Role = "actor", Partner = null }, "hold", default)).Act == "say",
            "Offline companion order survives provider loss; ordinary actors gain no ability");
        var all = await Task.WhenAll(Enumerable.Range(0, 30).Select(_ => cluster.PerformAsync(w, v, a with { Partner = null }, "", default)));
        Check(all.Length == 30 && all.All(x => x.Text.Length > 0), "Bounded concurrent scenes complete");

        await VerifyStaticPrefixAndResilienceAsync(v, a, good);
    }

    private static async Task VerifyStaticPrefixAndResilienceAsync(StoryView view, StoryTurn turn, string good)
    {
        var origin = new WorldChronicle();
        var s1 = PromptBook.Build(origin, view, turn, "first question", 16384, "static", 4096)!;
        var mutated = new WorldChronicle();
        StoryDirector.Step(mutated, view, "theme 蒸汽浮空岛吞没旧港");
        StoryDirector.Step(mutated, view, "genre 齿轮夜航纪 | 80,40,90,35");
        var s2 = PromptBook.Build(mutated, view with { Language = "zh-CN", Character = Guid.NewGuid() }, turn with { Speaker = "other" }, "第二问", 16384, "static", 4096)!;
        Check(s1.IsStaticPrefix && s2.IsStaticPrefix && s1.VerifyPrefixHash() && s1.Hash == s2.Hash && s1.Prefix == s2.Prefix,
            "Static 4K+ prefix remains byte-identical across worldline theme, genre, language and speaker changes");
        Check(s1.EstimatedPrefixTokens >= 4096 && s2.Suffix.Contains("\"worldline\"") && s2.Suffix.Contains("蒸汽浮空岛"),
            "Dynamic worldline travels in user suffix while static prefix exceeds 4096-token floor");
        var s8k = PromptBook.Build(mutated, view, turn, "high floor", 32768, "static", 8192)!;
        Check(s8k.EstimatedPrefixTokens >= 8192 && s8k.VerifyPrefixHash(), "Configurable MinPrefixTokens scales static prefix floor");

        var gemPayloads = new List<string>();
        using var gemClient = new HttpClient(new Handler(async (req, ct) =>
        {
            gemPayloads.Add(await req.Content!.ReadAsStringAsync(ct));
            return Reply(JsonSerializer.Serialize(new
            {
                candidates = new[] { new { content = new { parts = new[] { new { text = good } } } } },
                usageMetadata = new { promptTokenCount = 5200, cachedContentTokenCount = 4800 },
            }));
        }));
        var staticGem = new ModelRoute("gem-static", "gemini", "https://fixture.invalid/gem", "gemini-2.5-flash", ["*"],
            32768, 1500, Cache: "gemini", CachedContent: "cachedContents/chronicle-static", CachedHash: s1.Hash,
            PrefixProfile: "static", MinPrefixTokens: 4096);
        Check(staticGem.IsValid() && staticGem.EffectiveMinPrefixTokens == 4096, "Static route configuration validates");
        var gemCluster = new ModelCluster([staticGem], gemClient);
        _ = await gemCluster.PerformAsync(origin, view, turn with { Partner = null }, "hello", default);
        _ = await gemCluster.PerformAsync(mutated, view, turn with { Partner = null }, "after rewrite", default);
        var obs = gemCluster.RouteCacheObservability("gem-static")!;
        Check(gemPayloads.Count == 2 && gemPayloads.All(b => b.Contains("cachedContents/chronicle-static")) &&
            obs is { Requests: 2, StaticPrefixRequests: 2, ThresholdEligibleRequests: 2, ProviderCacheHitResponses: 2 } &&
            obs.LastPrefixHash == s1.Hash,
            "Gemini CachedContent handle and cache observability survive worldline rewrites");

        var clock = new AdvanceClock(Noon);
        var hitCount = 0;
        var probeHold = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var probeEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        using var rateClient = new HttpClient(new Handler(async (_, ct) =>
        {
            var call = Interlocked.Increment(ref hitCount);
            if (call == 1)
            {
                var limited = new HttpResponseMessage(HttpStatusCode.TooManyRequests);
                limited.Headers.RetryAfter = new(TimeSpan.FromSeconds(45));
                return limited;
            }

            probeEntered.TrySetResult();
            await probeHold.Task.WaitAsync(ct);
            return Reply(JsonSerializer.Serialize(new { choices = new[] { new { message = new { content = good } } } }));
        }));
        var rateRoute = new ModelRoute("limited", "openai", "https://fixture.invalid/limited", "gpt", ["*"], 16384, 2000,
            PrefixProfile: "static", MinPrefixTokens: 4096);
        var rateCluster = new ModelCluster([rateRoute], rateClient, clock);
        Check((await rateCluster.PerformAsync(origin, view, turn with { Partner = null }, "one", default)).Text == turn.Text && hitCount == 1,
            "First HTTP 429 falls back locally");
        clock.Advance(TimeSpan.FromSeconds(20));
        Check((await rateCluster.PerformAsync(origin, view, turn with { Partner = null }, "two", default)).Text == turn.Text && hitCount == 1,
            "Retry-After 45s keeps circuit open on 1st 429 hit");
        clock.Advance(TimeSpan.FromSeconds(26));
        var probe = rateCluster.PerformAsync(origin, view, turn with { Partner = null }, "probe", default);
        await probeEntered.Task.WaitAsync(TimeSpan.FromSeconds(5));
        var bypassed = await rateCluster.PerformAsync(origin, view, turn with { Partner = null }, "concurrent", default);
        probeHold.TrySetResult();
        var recovered = await probe;
        Check(bypassed.Text == turn.Text && recovered.Text.Contains("rings twice") && hitCount == 2 &&
            rateCluster.RouteCacheObservability("limited")!.RateLimitedFallbacks == 1,
            "Half-open circuit admits exactly one probe while concurrent turn falls back immediately");

        using var cancelCts = new CancellationTokenSource();
        using var abortClient = new HttpClient(new Handler((_, _) =>
        {
            cancelCts.Cancel();
            throw new IOException("Socket closed during cancellation race.");
        }));
        var abortCluster = new ModelCluster([rateRoute], abortClient);
        bool normalizedCancel = false;
        try { await abortCluster.PerformAsync(origin, view, turn with { Partner = null }, "abort", cancelCts.Token); }
        catch (OperationCanceledException) { normalizedCancel = true; }
        Check(normalizedCancel, "Cancellation race IOException normalizes to OperationCanceledException");
    }

    private static HttpResponseMessage Reply(string body, string type = "application/json") =>
        new(HttpStatusCode.OK) { Content = new StreamContent(new Fragments(Encoding.UTF8.GetBytes(body))) { Headers = { ContentType = new(type) } } };

    private sealed class Handler(Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> f) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage r, CancellationToken t) => f(r, t);
    }

    private sealed class Fragments(byte[] b) : MemoryStream(b)
    {
        public override ValueTask<int> ReadAsync(Memory<byte> buffer, CancellationToken token = default) =>
            base.ReadAsync(buffer[..Math.Min(buffer.Length, 7)], token);
    }

    private sealed class AdvanceClock(DateTimeOffset start) : TimeProvider
    {
        private long _utcMs = start.ToUnixTimeMilliseconds();

        public override DateTimeOffset GetUtcNow() => DateTimeOffset.FromUnixTimeMilliseconds(Interlocked.Read(ref this._utcMs));

        public void Advance(TimeSpan delta) => Interlocked.Add(ref this._utcMs, (long)delta.TotalMilliseconds);
    }
}
