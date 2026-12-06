// Optional CLR allocation sampling; never use instrumentation runs to report performance thresholds.
namespace MUnique.OpenMU.Tests;

using System.Collections.Concurrent;
using System.Diagnostics.Tracing;

internal sealed class ScopeAllocationTrace : EventListener
{
    private readonly ConcurrentDictionary<string, long> _samples = new();

    protected override void OnEventSourceCreated(EventSource source)
    {
        if (source.Name == "Microsoft-Windows-DotNETRuntime")
        {
            this.EnableEvents(source, EventLevel.Verbose, (EventKeywords)1);
        }
    }

    protected override void OnEventWritten(EventWrittenEventArgs args)
    {
        if (args.EventId != 10 || args.PayloadNames is not { } names || args.Payload is not { } values)
        {
            return;
        }

        int name = names.IndexOf("TypeName");
        int amount = names.IndexOf("AllocationAmount64");
        if (name < 0 || amount < 0 || values[name] is not string type)
        {
            return;
        }

        long bytes = Convert.ToInt64(values[amount]);
        this._samples.AddOrUpdate(type, static (_, n) => n, static (_, old, n) => old + n, bytes);
    }

    internal void Report()
    {
        foreach (var pair in this._samples.OrderByDescending(p => p.Value).Take(12))
        {
            TestContext.Progress.WriteLine($"GC_SAMPLE {pair.Value} {pair.Key}");
        }
    }
}
