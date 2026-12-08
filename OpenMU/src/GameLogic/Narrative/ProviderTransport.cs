// <copyright file="ProviderTransport.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 把已构造的模型请求发送给所配置的提供方，并保留限流退避信号。
// InvokeAsync、ProviderTransport.HttpStatusException
// ModelCluster 决定何时调用、熔断、重试及验证内容。
// 超时和取消由调用方控制；不改变密钥及缓存边界。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Net;
using System.Net.Http;
using System.Text.Json.Nodes;
using System.Threading;

/// <summary>
/// Production HTTP boundary. Both JSON and SSE are bounded before decoding. Provider reasoning deltas are ignored.
/// </summary>
/// <param name="http">Configured HTTP client without automatic redirects.</param>
public sealed class ProviderTransport(HttpClient http)
{
    private const int MaxResponseBytes = 98304;
    private const int MaxExtractedCharacters = 12000;

    /// <summary>Invokes the configured LLM endpoint and decodes bounded JSON or SSE chunks.</summary>
    /// <param name="route">Target route configuration.</param>
    /// <param name="p">Assembled prompt book.</param>
    /// <param name="ct">Linked cancellation/timeout token.</param>
    /// <returns>The decoded model answer and usage metadata.</returns>
    public async Task<Answer> InvokeAsync(ModelRoute route, PromptBook p, CancellationToken ct)
    {
        using var req = new HttpRequestMessage(HttpMethod.Post, route.Endpoint);
        var secret = route.SecretEnv is null ? null : Environment.GetEnvironmentVariable(route.SecretEnv);
        if (route.SecretEnv is not null && string.IsNullOrEmpty(secret))
        {
            throw new InvalidDataException("Missing operator secret.");
        }

        var payload = BuildRequest(route, p, req, secret);
        req.Content = new StringContent(payload.ToJsonString(), Encoding.UTF8, "application/json");
        try
        {
            using var res = await http.SendAsync(
                req,
                HttpCompletionOption.ResponseHeadersRead,
                ct).ConfigureAwait(false);
            if (!res.IsSuccessStatusCode)
            {
                throw CreateStatusException(res);
            }

            var text = await ReadBoundedBodyAsync(res, ct).ConfigureAwait(false);
            var isSse = res.Content.Headers.ContentType?.MediaType == "text/event-stream"
                || text.TrimStart().StartsWith("data:", StringComparison.Ordinal);
            return ParsePayload(route.Api, text, isSse);
        }
        catch (Exception ex) when (ct.IsCancellationRequested && ex is IOException or HttpRequestException)
        {
            throw new OperationCanceledException(ex.Message, ex, ct);
        }
    }

    private static async Task<string> ReadBoundedBodyAsync(HttpResponseMessage response, CancellationToken ct)
    {
        await using var input = await response.Content.ReadAsStreamAsync(ct).ConfigureAwait(false);
        await using var body = new MemoryStream();
        var chunk = new byte[2048];
        while (true)
        {
            var count = await input.ReadAsync(chunk.AsMemory(), ct).ConfigureAwait(false);
            if (count == 0)
            {
                break;
            }

            if (body.Length + count > MaxResponseBytes)
            {
                throw new InvalidDataException("Oversized inference response.");
            }

            await body.WriteAsync(chunk.AsMemory(0, count), ct).ConfigureAwait(false);
        }

        return new UTF8Encoding(false, true).GetString(body.GetBuffer(), 0, checked((int)body.Length));
    }

    private static Answer ParsePayload(string api, string text, bool isSse)
    {
        var output = new StringBuilder();
        long total = 0;
        long cached = 0;
        if (!isSse)
        {
            Extract(api, JsonNode.Parse(text), output, ref total, ref cached);
        }
        else
        {
            ExtractSseStream(api, text, output, ref total, ref cached);
        }

        var clampedTotal = Math.Max(0, total);
        return new Answer(output.ToString(), clampedTotal, Math.Clamp(cached, 0, clampedTotal));
    }

    private static void ExtractSseStream(
        string api,
        string text,
        StringBuilder output,
        ref long total,
        ref long cached)
    {
        foreach (var line in text.Split('\n'))
        {
            if (!line.StartsWith("data:", StringComparison.Ordinal))
            {
                continue;
            }

            var data = line[5..].Trim();
            if (data is "" or "[DONE]")
            {
                continue;
            }

            Extract(api, JsonNode.Parse(data), output, ref total, ref cached);
            if (output.Length > MaxExtractedCharacters)
            {
                throw new InvalidDataException("Oversized model line.");
            }
        }
    }

    private static HttpStatusException CreateStatusException(HttpResponseMessage response)
    {
        TimeSpan? retryAfter = null;
        if (response.Headers.RetryAfter is { } header)
        {
            var raw = header.Delta ?? (header.Date.HasValue ? header.Date.Value - DateTimeOffset.UtcNow : null);
            if (raw.HasValue && raw.Value > TimeSpan.Zero)
            {
                var clampedSeconds = Math.Clamp(raw.Value.TotalSeconds, 1.0, 300.0);
                retryAfter = TimeSpan.FromSeconds(clampedSeconds);
            }
        }

        return new HttpStatusException(
            response.StatusCode,
            retryAfter,
            $"Provider returned HTTP {(int)response.StatusCode}.");
    }

    private static JsonObject BuildRequest(ModelRoute r, PromptBook p, HttpRequestMessage req, string? key)
    {
        if (r.Api == "anthropic")
        {
            return BuildAnthropicRequest(r, p, req, key);
        }

        if (r.Api == "gemini")
        {
            return BuildGeminiRequest(r, p, req, key);
        }

        return BuildOpenAiRequest(r, p, req, key);
    }

    private static JsonObject BuildAnthropicRequest(ModelRoute r, PromptBook p, HttpRequestMessage req, string? key)
    {
        req.Headers.Add("anthropic-version", "2023-06-01");
        if (key is not null)
        {
            req.Headers.Add("x-api-key", key);
        }

        var rules = new JsonObject { ["type"] = "text", ["text"] = p.Prefix };
        if (r.Cache == "anthropic")
        {
            rules["cache_control"] = new JsonObject { ["type"] = "ephemeral" };
        }

        return new JsonObject
        {
            ["model"] = r.Model,
            ["max_tokens"] = p.MaxOutput,
            ["stream"] = true,
            ["system"] = new JsonArray(rules),
            ["messages"] = new JsonArray(new JsonObject { ["role"] = "user", ["content"] = p.Suffix }),
        };
    }

    private static JsonObject BuildGeminiRequest(ModelRoute r, PromptBook p, HttpRequestMessage req, string? key)
    {
        if (key is not null)
        {
            req.Headers.Add("x-goog-api-key", key);
        }

        static JsonObject Parts(string s) => new() { ["parts"] = new JsonArray(new JsonObject { ["text"] = s }) };
        var body = new JsonObject
        {
            ["contents"] = new JsonArray(Parts(p.Suffix)),
            ["generationConfig"] = new JsonObject
            {
                ["maxOutputTokens"] = p.MaxOutput,
                ["responseMimeType"] = "application/json",
            },
        };
        if (r.Cache == "gemini" && r.CachedHash == p.Hash && r.CachedContent is { Length: > 0 })
        {
            body["cachedContent"] = r.CachedContent;
        }
        else
        {
            body["systemInstruction"] = Parts(p.Prefix);
        }

        return body;
    }

    private static JsonObject BuildOpenAiRequest(ModelRoute r, PromptBook p, HttpRequestMessage req, string? key)
    {
        if (key is not null)
        {
            req.Headers.Authorization = new("Bearer", key);
        }

        var open = new JsonObject
        {
            ["model"] = r.Model,
            ["stream"] = true,
            ["max_tokens"] = p.MaxOutput,
            ["messages"] = new JsonArray(
                new JsonObject { ["role"] = "system", ["content"] = p.Prefix },
                new JsonObject { ["role"] = "user", ["content"] = p.Suffix }),
        };
        if (r.Cache is "openai" or "vllm")
        {
            open["stream_options"] = new JsonObject { ["include_usage"] = true };
        }

        if (r.Cache == "openai")
        {
            open["prompt_cache_key"] = p.Hash[..32];
        }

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
        if (root["candidates"] is JsonArray { Count: > 0 } candidates
            && candidates[0]?["content"]?["parts"] is JsonArray parts)
        {
            AppendGeminiParts(parts, text);
        }

        if (root["usageMetadata"] is { } usage)
        {
            total = ReadCount(usage["promptTokenCount"]);
            cached = ReadCount(usage["cachedContentTokenCount"]);
        }
    }

    private static void AppendGeminiParts(JsonArray parts, StringBuilder text)
    {
        foreach (var part in parts)
        {
            if ((bool?)part?["thought"] != true)
            {
                text.Append((string?)part?["text"]);
            }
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
            AppendAnthropicParts(parts, text);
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

    private static void AppendAnthropicParts(JsonArray parts, StringBuilder text)
    {
        foreach (var part in parts)
        {
            if ((string?)part?["type"] == "text")
            {
                text.Append((string?)part?["text"]);
            }
        }
    }

    private static void ExtractOpenAi(JsonObject root, StringBuilder text, ref long total, ref long cached)
    {
        if (root["choices"] is JsonArray { Count: > 0 } choices)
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

    /// <summary>Raw model output text along with provider-reported input and cached token counts.</summary>
    /// <param name="Text">Concatenated assistant content.</param>
    /// <param name="Input">Total prompt tokens reported by the provider.</param>
    /// <param name="Cached">Cached prompt tokens reported by the provider.</param>
    public sealed record Answer(string Text, long Input, long Cached);

    /// <summary>
    /// Represents a non-success HTTP status returned by an external LLM provider, preserving rate-limit backoff.
    /// </summary>
    public sealed class HttpStatusException : HttpRequestException
    {
        /// <summary>Initializes a new instance of the <see cref="HttpStatusException"/> class.</summary>
        /// <param name="statusCode">HTTP status code returned by the provider.</param>
        /// <param name="retryAfter">Optional clamped <c>Retry-After</c> delay.</param>
        /// <param name="message">Diagnostic error message without credentials.</param>
        public HttpStatusException(HttpStatusCode statusCode, TimeSpan? retryAfter, string message)
            : base(message, null, statusCode)
        {
            this.RetryAfter = retryAfter;
        }

        /// <summary>Gets the optional provider-requested backoff duration parsed from <c>Retry-After</c>.</summary>
        public TimeSpan? RetryAfter { get; }
    }
}
