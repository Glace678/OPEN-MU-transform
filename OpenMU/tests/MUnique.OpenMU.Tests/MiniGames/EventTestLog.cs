// <copyright file="EventTestLog.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Tests.MiniGames;

using System.Collections.Concurrent;
using Microsoft.Extensions.Logging;

/// <summary>Preserves failures from the production scheduler's log-and-continue exception boundaries.</summary>
internal sealed class EventTestLog : ILoggerFactory, ILogger
{
    internal ConcurrentQueue<string> Errors { get; } = new();

    public ILogger CreateLogger(string categoryName) => this;

    public void AddProvider(ILoggerProvider provider)
    {
    }

    public IDisposable? BeginScope<TState>(TState state)
        where TState : notnull => null;

    public void Dispose()
    {
    }

    public bool IsEnabled(LogLevel logLevel) => logLevel >= LogLevel.Error;

    public void Log<TState>(LogLevel level, EventId id, TState state, Exception? error,
        Func<TState, Exception?, string> format)
    {
        if (this.IsEnabled(level))
        {
            this.Errors.Enqueue(format(state, error) + ": " + error);
        }
    }
}
