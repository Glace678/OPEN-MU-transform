// <copyright file="ElementSnapshot.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 快照对外只读，对内部计算保留原数组，以免每次读都需要复制或分配枚举器。
namespace MUnique.OpenMU.AttributeSystem;

using System.Collections.ObjectModel;

internal sealed class ElementSnapshot(IElement[] values) : ReadOnlyCollection<IElement>(values)
{
    internal static readonly ElementSnapshot Initial = new([]);

    internal IElement[] Values { get; } = values;
}
