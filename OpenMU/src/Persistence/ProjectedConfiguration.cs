// <copyright file="ProjectedConfiguration.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence;

using System.Collections;
using System.Reflection;
using System.Runtime.CompilerServices;
using MUnique.OpenMU.DataModel.Composition;

/// <summary>Identity-based write fence for detached, runtime-only configuration and its owned entities.
/// Player inventories reference stable stock IDs, but their newly created item/character instances are not owned by this graph.</summary>
public static class ProjectedConfiguration
{
    private static readonly ConditionalWeakTable<object, object> Frozen = new();
    private static readonly object Marker = new();
    private static volatile bool _hasProjections;

    public static bool HasProjections => _hasProjections;
    public static bool IsFrozen(object instance) => _hasProjections && Frozen.TryGetValue(instance, out _);

    public static void Freeze(object root)
    {
        var seen = new HashSet<object>(ReferenceEqualityComparer.Instance);
        var pending = new Stack<object>();
        pending.Push(root);
        while (pending.TryPop(out var node))
        {
            if (!seen.Add(node)) continue;
            Frozen.GetValue(node, _ => Marker);
            foreach (var member in node.GetType().GetProperties(BindingFlags.Public | BindingFlags.Instance))
            {
                if (member.GetIndexParameters().Length != 0 || member.GetMethod is null ||
                    (member.GetCustomAttribute<MemberOfAggregateAttribute>() is null
                        && !member.Name.StartsWith("Joined", StringComparison.Ordinal))) continue;
                var value = member.GetValue(node);
                if (value is IEnumerable children && value is not string)
                {
                    foreach (var child in children)
                        if (child is IIdentifiable) pending.Push(child);
                }
                else if (value is IIdentifiable) pending.Push(value);
            }
        }

        _hasProjections = true;
    }
}
