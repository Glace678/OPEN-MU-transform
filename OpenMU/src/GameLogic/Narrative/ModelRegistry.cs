// Licensed under the MIT License. See LICENSE in the project root.
// 模块导读
// 加载模型配置并发布可替换路由快照。
// Check
// StoryHost 读取 Current；ModelCluster 执行有界调用。
// 错误配置不替代最后一次有效快照。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Net.Http;
using System.Text.Json;

/// <summary>Entire registry generations swap atomically; invalid writes leave the last good routes in place.</summary>
public sealed class ModelRegistry(HttpClient client, TimeProvider? time = null)
{
    private const long InspectIntervalMs = 2000;

    private readonly object _gate = new();
    private readonly TimeProvider _time = time ?? TimeProvider.System;
    private volatile Snapshot _value = new([], new ModelCluster([], client), 0);
    private ContentStamp? _stamp;
    private string? _lastPath;
    private bool _hasInspected;
    private long _inspectAt;
    private bool _lastOk = true;

    public sealed record Snapshot(ModelRoute[] Routes, ModelCluster Cluster, long Generation);
    public Snapshot Current => this._value;

    public bool Check(string? configured, bool force = false)
    {
        lock (this._gate)
        {
            var nowMs = this._time.GetUtcNow().ToUnixTimeMilliseconds();
            try
            {
                var path = string.IsNullOrWhiteSpace(configured) ? null : Path.GetFullPath(configured);
                var samePath = this._hasInspected && string.Equals(this._lastPath, path, StringComparison.Ordinal);
                if (!force && samePath && nowMs < this._inspectAt)
                {
                    return this._lastOk;
                }

                this._hasInspected = true;
                this._lastPath = path;
                this._inspectAt = nowMs + InspectIntervalMs;

                byte[]? contentBytes = path is null ? null : ModelRoute.ReadBoundedBytes(path);
                var contentHash = contentBytes is null ? null : ModelRoute.ComputeContentHash(contentBytes);
                var stamp = new ContentStamp(path, contentHash);
                if (!force && this._lastOk && this._stamp == stamp)
                {
                    return true;
                }

                var routes = contentBytes is null ? [] : ModelRoute.Parse(contentBytes);
                var old = this._value;
                this._value = new(routes, new(routes, client, this._time, old.Cluster), old.Generation + 1);
                this._stamp = stamp;
                return this._lastOk = true;
            }
            catch (Exception ex) when (ex is IOException or InvalidDataException or JsonException
                or UnauthorizedAccessException or ArgumentException or NotSupportedException)
            {
                return this._lastOk = false;
            }
        }
    }

    private sealed record ContentStamp(string? Path, string? ContentHash);
}
