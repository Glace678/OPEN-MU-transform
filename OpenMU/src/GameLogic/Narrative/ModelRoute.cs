// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 描述单条模型路线、配置约束及角色匹配。
// Matches
// 由 ModelRegistry 装载，ModelCluster 筛选。
// 时限毫秒、上下文 token 与角色可见性不能混用。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text.Json;

/// <summary>Operator-owned capability card. Provider secrets come from environment variables, never from the client or save files.</summary>
public sealed record ModelRoute(string Name, string Api, string Endpoint, string Model, string[] Roles, int Window =
    4096,
    int TimeoutMs = 1500, string? SecretEnv = null, string Cache = "implicit", string? CachedContent = null,
        string? CachedHash = null, string PrefixProfile = "auto", int PrefixMinimumTokens = 4096)
{
    public bool Matches(StoryTurn turn) => this.Roles.Contains(turn.Speaker, StringComparer.Ordinal)
        || this.Roles.Contains(turn.Role, StringComparer.Ordinal) || this.Roles.Contains("*", StringComparer.Ordinal);

    public bool IsValid() => this.Name is { Length: > 0 and <= 80 } && this.Model is { Length: > 0 and <= 120 }
        && this.Api is "openai" or "anthropic" or "gemini" && this.Window is >= 1024 and <= 1048576
        && this.PrefixProfile is "auto" or "compact" or "extended" or "shared"
        && this.PrefixMinimumTokens is >= 1 and <= SharedWritingReference.MaxVerifiedMinimum
        && this.Cache is "implicit" or "openai" or "anthropic" or "gemini" or "vllm"
        && this.TimeoutMs is >= 50 and <= 5000 && this.Roles is { Length: > 0 and <= 128 }
        && Uri.TryCreate(this.Endpoint, UriKind.Absolute, out var uri) && string.IsNullOrEmpty(uri.UserInfo)
        && string.IsNullOrEmpty(uri.Fragment) && !this.Name.Any(char.IsControl)
        && this.Roles.All(r => r is { Length: > 0 and <= 110 } && !r.Any(char.IsControl))
        && (uri.Scheme == "https" || (uri.Scheme == "http" && uri.IsLoopback));

    public static ModelRoute[] Load(string? path)
    {
        if (string.IsNullOrEmpty(path)) return [];
        if (new FileInfo(path).Length > 65536) throw new InvalidDataException("Model registry is too large.");
        var routes = JsonSerializer.Deserialize<ModelRoute[]>(File.ReadAllText(path),
            new JsonSerializerOptions { PropertyNameCaseInsensitive = true });
        if (routes is null || routes.Length > 32 || routes.Any(r => r is null || !r.IsValid()) || routes.Select(r
            => r.Name).Distinct(StringComparer.Ordinal).Count() != routes.Length)
            throw new InvalidDataException("Invalid model capability registry.");
        return routes;
    }
}
