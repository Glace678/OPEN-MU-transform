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
public sealed class ModelRegistry(HttpClient client,TimeProvider? time = null)
{
    private readonly object _gate = new();
    private readonly TimeProvider _time = time ?? TimeProvider.System;
    private volatile Snapshot _value = new([],new ModelCluster([],client),0);
    private FileStamp? _stamp;
    private long _inspectAt;
    private bool _lastOk = true;

    public sealed record Snapshot(ModelRoute[] Routes,ModelCluster Cluster,long Generation);
    public Snapshot Current => this._value;

    public bool Check(string? configured,bool force=false)
    {
        lock (this._gate)
        {
            var now = this._time.GetUtcNow().ToUnixTimeMilliseconds();
            if (!force && now < this._inspectAt) return this._lastOk;
            this._inspectAt = now + 2000;
            try
            {
                var path = string.IsNullOrWhiteSpace(configured) ? null : Path.GetFullPath(configured);
                var f = path == null ? null : new FileInfo(path);
                var stamp = new FileStamp(path,f?.Length??0,f?.LastWriteTimeUtc.Ticks??0);
                if (!force && this._lastOk && this._stamp == stamp) return true;
                var routes = ModelRoute.Load(path); var old = this._value;
                this._value = new(routes,new(routes,client,this._time,old.Cluster),old.Generation+1);
                this._stamp = stamp;
                return this._lastOk = true;
            }
            catch (Exception ex) when (ex is IOException or InvalidDataException or JsonException
                or UnauthorizedAccessException or ArgumentException or NotSupportedException)
            { return this._lastOk = false; }
        }
    }

    private sealed record FileStamp(string? Path,long Size,long Modified);
}
