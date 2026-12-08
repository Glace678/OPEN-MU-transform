// <copyright file="ModelRoute.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 描述单条模型路线、缓存门槛配置约束及角色匹配。
// Matches、IsValid、Load
// 由 ModelRegistry 装载，ModelCluster 筛选，PromptBook 消费前缀策略。
// 时限毫秒、上下文 token、缓存门槛与角色可见性不能混用。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text.Json;

/// <summary>
/// Operator-owned capability card. Provider secrets come from environment variables, never from save files.
/// </summary>
/// <param name="Name">Unique operator route identifier.</param>
/// <param name="Api">Adapter family (<c>openai</c>, <c>anthropic</c>, or <c>gemini</c>).</param>
/// <param name="Endpoint">HTTPS endpoint or loopback HTTP endpoint.</param>
/// <param name="Model">Target model identifier.</param>
/// <param name="Roles">Assigned narrative roles or speaker keys.</param>
/// <param name="Window">Context window budget in tokens.</param>
/// <param name="TimeoutMs">Per-call timeout in milliseconds.</param>
/// <param name="SecretEnv">Optional environment variable holding the API key.</param>
/// <param name="Cache">Provider cache control mode.</param>
/// <param name="CachedContent">Optional Gemini pre-created cachedContent resource name.</param>
/// <param name="CachedHash">Expected SHA-256 prefix hash bound to <paramref name="CachedContent"/>.</param>
/// <param name="PrefixProfile">Profile (<c>auto</c>, <c>compact</c>, <c>extended</c>, or <c>static</c>).</param>
/// <param name="MinPrefixTokens">Target prefix cache token floor (0 uses profile default).</param>
public sealed record ModelRoute(
    string Name,
    string Api,
    string Endpoint,
    string Model,
    string[] Roles,
    int Window = 4096,
    int TimeoutMs = 1500,
    string? SecretEnv = null,
    string Cache = "implicit",
    string? CachedContent = null,
    string? CachedHash = null,
    string PrefixProfile = "auto",
    int MinPrefixTokens = 0)
{
    /// <summary>Gets the effective prefix token floor required for provider prefix caching on this route.</summary>
    public int EffectiveMinPrefixTokens => this.PrefixProfile switch
    {
        "compact" => 0,
        "static" or "extended" => Math.Max(NarrativePrefixPolicy.DefaultCacheThresholdTokens, this.MinPrefixTokens),
        _ => this.MinPrefixTokens,
    };

    /// <summary>Loads and validates an operator route array from a local JSON file.</summary>
    /// <param name="path">Optional path to the JSON route registry.</param>
    /// <returns>The validated route list, or an empty array when unconfigured.</returns>
    public static ModelRoute[] Load(string? path)
    {
        if (string.IsNullOrEmpty(path))
        {
            return [];
        }

        if (new FileInfo(path).Length > 65536)
        {
            throw new InvalidDataException("Model registry is too large.");
        }

        var options = new JsonSerializerOptions { PropertyNameCaseInsensitive = true };
        var routes = JsonSerializer.Deserialize<ModelRoute[]>(File.ReadAllText(path), options);
        if (routes is null
            || routes.Length > 32
            || routes.Any(r => r is null || !r.IsValid())
            || routes.Select(r => r.Name).Distinct(StringComparer.Ordinal).Count() != routes.Length)
        {
            throw new InvalidDataException("Invalid model capability registry.");
        }

        return routes;
    }

    /// <summary>Determines whether this route serves the requested turn speaker or role.</summary>
    /// <param name="turn">The narrative turn to match.</param>
    /// <returns><c>true</c> if the route covers the turn; otherwise, <c>false</c>.</returns>
    public bool Matches(StoryTurn turn) =>
        this.Roles.Contains(turn.Speaker, StringComparer.Ordinal)
        || this.Roles.Contains(turn.Role, StringComparer.Ordinal)
        || this.Roles.Contains("*", StringComparer.Ordinal);

    /// <summary>Validates route bounds, transport security, and prefix cache threshold coherence.</summary>
    /// <returns><c>true</c> when the capability card is safe to publish; otherwise, <c>false</c>.</returns>
    public bool IsValid() =>
        this.Name is { Length: > 0 and <= 80 }
        && this.Model is { Length: > 0 and <= 120 }
        && this.Api is "openai" or "anthropic" or "gemini"
        && this.Window is >= 1024 and <= 1048576
        && this.PrefixProfile is "auto" or "compact" or "extended" or "static"
        && this.MinPrefixTokens is >= 0 and <= NarrativePrefixPolicy.MaxConfigurablePrefixTokens
        && this.MinPrefixTokens < this.Window
        && this.Cache is "implicit" or "openai" or "anthropic" or "gemini" or "vllm"
        && this.TimeoutMs is >= 50 and <= 5000
        && this.Roles is { Length: > 0 and <= 128 }
        && Uri.TryCreate(this.Endpoint, UriKind.Absolute, out var uri)
        && string.IsNullOrEmpty(uri.UserInfo)
        && string.IsNullOrEmpty(uri.Fragment)
        && !this.Name.Any(char.IsControl)
        && this.Roles.All(r => r is { Length: > 0 and <= 110 } && !r.Any(char.IsControl))
        && (uri.Scheme == "https" || (uri.Scheme == "http" && uri.IsLoopback));
}
