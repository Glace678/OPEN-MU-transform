// <copyright file="IdReferenceHandler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Json;

using System.Text.Json.Serialization;
using System.Threading;

/// <summary>
/// <see cref="ReferenceHandler"/> which creates a <see cref="IdReferenceResolver"/>
/// scoped to the current async execution flow.
/// </summary>
public class IdReferenceHandler : ReferenceHandler, IIdReferenceHandler
{
    private readonly AsyncLocal<ResolverState?> _state = new();

    /// <inheritdoc />
    public ReferenceResolver? Current => this._state.Value?.Resolver;

    /// <inheritdoc />
    public override ReferenceResolver CreateResolver()
    {
        if (this._state.Value is { IsScoped: true } scopedState)
        {
            return scopedState.Resolver ??= this.CreateScopedResolver();
        }

        var resolver = this.CreateScopedResolver();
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

    /// <summary>
    /// Creates a new <see cref="ReferenceResolver"/> instance for the active scope or fallback call.
    /// </summary>
    /// <returns>The created <see cref="ReferenceResolver"/>.</returns>
    protected virtual ReferenceResolver CreateScopedResolver() => new IdReferenceResolver();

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
        private readonly IdReferenceHandler _handler;
        private readonly ResolverState? _previousState;
        private bool _disposed;

        public ResolverScope(IdReferenceHandler handler, ResolverState? previousState)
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