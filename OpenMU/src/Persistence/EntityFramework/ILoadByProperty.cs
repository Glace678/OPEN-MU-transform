// <copyright file="ILoadByProperty.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework;

using System.Collections;
using System.Threading;
using Microsoft.EntityFrameworkCore.Metadata;

/// <summary>
/// Interface to load data by property.
/// </summary>
internal interface ILoadByProperty
{
    /// <summary>
    /// Loads objects by property.
    /// </summary>
    /// <param name="property">The property of the object which should be compared.</param>
    /// <param name="propertyValue">The value of the property.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>
    /// The enumeration of the loaded objects.
    /// </returns>
    ValueTask<IEnumerable> LoadByPropertyAsync(IProperty property, object propertyValue, CancellationToken cancellationToken = default);

    /// <summary>
    /// Loads objects matching any of the specified primary key identifiers in a batched query.
    /// </summary>
    /// <param name="ids">The primary key identifiers to load.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>
    /// A dictionary mapping each found identifier to its hydrated entity.
    /// </returns>
    ValueTask<IReadOnlyDictionary<Guid, object>> GetByIdsAsync(
        IReadOnlyCollection<Guid> ids,
        CancellationToken cancellationToken = default);

    /// <summary>
    /// Loads objects matching any of the specified foreign-key property values in a batched query.
    /// </summary>
    /// <param name="property">The foreign-key property to match.</param>
    /// <param name="propertyValues">The foreign-key values to load.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>
    /// A dictionary grouping loaded entities by their matching foreign-key value.
    /// </returns>
    ValueTask<IReadOnlyDictionary<Guid, IReadOnlyList<object>>> LoadByPropertyValuesAsync(
        IProperty property,
        IReadOnlyCollection<Guid> propertyValues,
        CancellationToken cancellationToken = default);
}
