// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 把已构造的模型请求发送给所配置的提供方。
// InvokeAsync
// ModelCluster 决定何时调用、重试及验证内容。
// 超时和取消由调用方控制；不改变密钥及缓存边界。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Net.Http;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;

/// <summary>Production HTTP boundary. Both JSON and SSE are bounded before decoding. Provider reasoning deltas are ignored.</summary>
public sealed class ProviderTransport(HttpClient http)
{
    public sealed record Answer(string Text, long Input, long Cached);

    public async Task<Answer> InvokeAsync(ModelRoute route, PromptBook p, CancellationToken ct)
    {
        using var req = new HttpRequestMessage(HttpMethod.Post, route.Endpoint);
        var secret = route.SecretEnv is null ? null : Environment.GetEnvironmentVariable(route.SecretEnv);
        if (route.SecretEnv != null && string.IsNullOrEmpty(secret)) throw new InvalidDataException(
            "Missing operator secret.");
        var payload = Request(route, p, req, secret);
        req.Content = new StringContent(payload.ToJsonString(), Encoding.UTF8, "application/json");
        using var res = await http.SendAsync(req, HttpCompletionOption.ResponseHeadersRead, ct).ConfigureAwait(false);
        res.EnsureSuccessStatusCode();
        await using var input = await res.Content.ReadAsStreamAsync(ct).ConfigureAwait(false);
        using var body = new MemoryStream();
        var chunk = new byte[2048];
        while (true)
        {
            var count = await input.ReadAsync(chunk.AsMemory(), ct).ConfigureAwait(false);
            if (count == 0) break;
            if (body.Length + count > 98304) throw new InvalidDataException("Oversized inference response.");
            await body.WriteAsync(chunk.AsMemory(0, count), ct).ConfigureAwait(false);
        }
        var text = new UTF8Encoding(false, true).GetString(body.GetBuffer(), 0, checked((int)body.Length));
        var trimmed = text.TrimStart();
        var sse = string.Equals(
            res.Content.Headers.ContentType?.MediaType, "text/event-stream", StringComparison.OrdinalIgnoreCase)
            || trimmed.StartsWith("data:", StringComparison.Ordinal)
            || trimmed.StartsWith("event:", StringComparison.Ordinal);
        var output = new StringBuilder(); long total = 0, cached = 0;
        if (!sse) Extract(route.Api, JsonNode.Parse(text), output, ref total, ref cached);
        else
        {
            foreach (var line in text.Split('\n'))
            {
                if (!line.StartsWith("data:", StringComparison.Ordinal)) continue;
                var data = line[5..].Trim();
                if (data is "" or "[DONE]") continue;
                Extract(route.Api, JsonNode.Parse(data), output, ref total, ref cached);
                if (output.Length > 12000) throw new InvalidDataException("Oversized model line.");
            }
        }
        return new(output.ToString(), Math.Max(0, total), Math.Clamp(cached, 0, Math.Max(0, total)));
    }

    private static JsonObject Request(ModelRoute r, PromptBook p, HttpRequestMessage req, string? key)
    {
        static JsonObject Text(string s) => new() { ["type"] = "text", ["text"] = s };
        if (r.Api == "anthropic")
        {
            req.Headers.Add("anthropic-version", "2023-06-01");
            if (key != null) req.Headers.Add("x-api-key", key);
            var rules = Text(p.Prefix);
            if (r.Cache == "anthropic") rules["cache_control"] = new JsonObject { ["type"] = "ephemeral" };
            return new() { ["model"] = r.Model, ["max_tokens"] = p.MaxOutput, ["stream"] = true, ["system"] =
                new JsonArray(rules),
                ["messages"] = new JsonArray(new JsonObject { ["role"] = "user", ["content"] = p.Suffix }) };
        }
        if (r.Api == "gemini")
        {
            if (key != null) req.Headers.Add("x-goog-api-key", key);
            static JsonObject Parts(string s) => new() { ["parts"] = new JsonArray(new JsonObject { ["text"] = s }) };
            var body = new JsonObject { ["contents"] = new JsonArray(Parts(p.Suffix)),
                ["generationConfig"] = new JsonObject { ["maxOutputTokens"] = p.MaxOutput, ["responseMimeType"] =
                    "application/json" } };
            if (r.Cache == "gemini" && r.CachedHash == p.Hash
                && r.CachedContent is { Length: > 0 }) body["cachedContent"] = r.CachedContent;
            else body["systemInstruction"] = Parts(p.Prefix);
            return body;
        }
        if (key != null) req.Headers.Authorization = new("Bearer", key);
        var open = new JsonObject { ["model"] = r.Model, ["stream"] = true, ["max_tokens"] = p.MaxOutput,
            ["messages"] = new JsonArray(new JsonObject { ["role"] = "system", ["content"] = p.Prefix },
                new JsonObject { ["role"] = "user", ["content"] = p.Suffix }) };
        if (r.Cache is "openai" or "vllm") open["stream_options"] = new JsonObject { ["include_usage"] = true };
        if (r.Cache == "openai") open["prompt_cache_key"] = p.Hash[..32];
        return open;
    }

    private static void Extract(string api, JsonNode? obj, StringBuilder text, ref long total, ref long cached)
    {
        if (obj is not JsonObject root)
        {
            throw new InvalidDataException("Unexpected model event.");
        }

        switch (api)
        {
            case "gemini":
                ExtractGemini(root, text, ref total, ref cached);
                break;
            case "anthropic":
                ExtractAnthropic(root, text, ref total, ref cached);
                break;
            default:
                ExtractOpenAi(root, text, ref total, ref cached);
                break;
        }
    }

    private static void ExtractGemini(JsonObject root, StringBuilder text, ref long total, ref long cached)
    {
        if (root["candidates"] is JsonArray candidates
            && candidates.Count > 0
            && candidates[0]?["content"]?["parts"] is JsonArray parts)
        {
            foreach (var part in parts)
            {
                if ((bool?)part?["thought"] != true)
                {
                    text.Append((string?)part?["text"]);
                }
            }
        }

        if (root["usageMetadata"] is { } usage)
        {
            total = ReadCount(usage["promptTokenCount"]);
            cached = ReadCount(usage["cachedContentTokenCount"]);
        }
    }

    private static void ExtractAnthropic(JsonObject root, StringBuilder text, ref long total, ref long cached)
    {
        if (root["delta"]?["type"]?.ToString() == "text_delta")
        {
            text.Append((string?)root["delta"]?["text"]);
        }

        if (root["content"] is JsonArray parts)
        {
            foreach (var part in parts)
            {
                if ((string?)part?["type"] == "text")
                {
                    text.Append((string?)part?["text"]);
                }
            }
        }

        var usage = root["message"]?["usage"] ?? root["usage"];
        if (usage?["input_tokens"] is null)
        {
            return;
        }

        if (usage["cache_read_input_tokens"] is { } cacheRead)
        {
            cached = ReadCount(cacheRead);
        }

        var cacheCreated = ReadCount(usage["cache_creation_input_tokens"]);
        total = Math.Max(total, ReadCount(usage["input_tokens"]) + cached + cacheCreated);
    }

    private static void ExtractOpenAi(JsonObject root, StringBuilder text, ref long total, ref long cached)
    {
        if (root["choices"] is JsonArray choices && choices.Count > 0)
        {
            var message = choices[0]?["delta"]?["content"] ?? choices[0]?["message"]?["content"];
            text.Append((string?)message);
        }

        if (root["usage"] is { } usage)
        {
            total = ReadCount(usage["prompt_tokens"]);
            cached = ReadCount(usage["prompt_tokens_details"]?["cached_tokens"] ?? usage["prompt_cache_hit_tokens"]);
        }
    }

    private static long ReadCount(JsonNode? node) =>
        node is JsonValue value && value.TryGetValue<long>(out var count) ? count : 0;
}
