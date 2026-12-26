// <copyright file="CachingReferenceHandler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework.Json;

using System.Text.Json.Serialization;
using System.Threading;
using MUnique.OpenMU.Persistence.Json;

/// <summary>
/// A reference handler which considers cached configuration objects.
/// This is basically needed when loading account data. They can have references
/// to configuration.
/// </summary>
public class CachingReferenceHandler : ReferenceHandler, IIdReferenceHandler
{
    private readonly AsyncLocal<ResolverState?> _state = new();

    /// <inheritdoc />
    public ReferenceResolver? Current => this._state.Value?.Resolver;

    /// <inheritdoc />
    public override ReferenceResolver CreateResolver()
    {
        if (this._state.Value is { IsScoped: true } scopedState)
        {
            return scopedState.Resolver ??= CreatePerLoadResolver();
        }

        var resolver = CreatePerLoadResolver();
        this._state.Value = new ResolverState(isScoped: false) { Resolver = resolver };
        return resolver;
    }

    /// <inheritdoc />
    public IDisposable BeginScope()
    {
        if (this._state.Value is { IsScoped: true })
        {
            return NoOpDisposable.Instance;
        }

        var previousState = this._state.Value;
        this._state.Value = new ResolverState(isScoped: true);
        return new ResolverScope(this, previousState);
    }

    private static MultipleSourceReferenceResolver CreatePerLoadResolver()
    {
        return new MultipleSourceReferenceResolver(
            new IdReferenceResolver(),
            ConfigurationIdReferenceResolver.Instance);
    }

    private sealed class NoOpDisposable : IDisposable
    {
        public static readonly NoOpDisposable Instance = new();

        public void Dispose()
        {
        }
    }

    private sealed class ResolverState
    {
        public ResolverState(bool isScoped)
        {
            this.IsScoped = isScoped;
        }

        public bool IsScoped { get; }

        public ReferenceResolver? Resolver { get; set; }
    }

    private sealed class ResolverScope : IDisposable
    {
        private readonly CachingReferenceHandler _handler;
        private readonly ResolverState? _previousState;
        private bool _disposed;

        public ResolverScope(CachingReferenceHandler handler, ResolverState? previousState)
        {
            this._handler = handler;
            this._previousState = previousState;
        }

        public void Dispose()
        {
            if (this._disposed)
            {
                return;
            }

            this._disposed = true;
            this._handler._state.Value = this._previousState;
        }
    }
}