// <copyright file="CachingReferenceHandler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework.Json;

using System.Text.Json.Serialization;
using MUnique.OpenMU.Persistence.Json;

/// <summary>
/// A reference handler which considers cached configuration objects.
/// This is basically needed when loading account data. They can have references
/// to configuration.
/// </summary>
public class CachingReferenceHandler : IdReferenceHandler
{
    /// <inheritdoc />
    protected override ReferenceResolver CreateScopedResolver()
    {
        return new MultipleSourceReferenceResolver(
            new IdReferenceResolver(),
            ConfigurationIdReferenceResolver.Instance);
    }
}