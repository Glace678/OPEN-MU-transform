// <copyright file="IIdReferenceHandler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Json;

using System.Text.Json.Serialization;

/// <summary>
/// Interface for a <see cref="ReferenceHandler"/> which provides the created resolver.
/// </summary>
public interface IIdReferenceHandler
{
    /// <summary>
    /// Gets the created resolver for the current async execution flow.
    /// </summary>
    ReferenceResolver? Current { get; }

    /// <summary>
    /// Begins an async-local resolver scope for a single serialization or deserialization operation.
    /// Disposing the returned scope clears or restores the previous resolver state.
    /// </summary>
    /// <returns>A disposable scope that restores the previous resolver state when disposed.</returns>
    IDisposable BeginScope();
}