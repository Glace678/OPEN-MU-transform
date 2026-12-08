// <copyright file="MonsterStatValues.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 怪物模板共用不可变的数值槽；重载整表替换，实例自己的限额与增益仍在模板之前判定。
namespace MUnique.OpenMU.GameLogic.Attributes;

using MUnique.OpenMU.AttributeSystem;

internal sealed class MonsterStatValues
{
    private const int PageBits = 6;
    private const int PageSize = 1 << PageBits;
    private const int PageMask = PageSize - 1;

    private readonly Dictionary<Guid, float> _fallback = new();
    private readonly float?[]?[] _pages;

    internal MonsterStatValues(MonsterDefinition monster)
    {
        float?[]?[] pages = [];
        foreach (var stat in monster.Attributes)
        {
            var definition = stat.AttributeDefinition ?? throw Error.NotInitializedProperty(
                stat, nameof(stat.AttributeDefinition));
            var identity = definition.Identity;
            var index = identity.Register();
            if (index < 0)
            {
                this._fallback.Add(identity.Id, stat.Value);
                continue;
            }

            var pageIndex = index >> PageBits;
            if (pageIndex >= pages.Length)
            {
                Array.Resize(ref pages, pageIndex + 1);
            }

            var page = pages[pageIndex] ??= new float?[PageSize];
            var offset = index & PageMask;
            if (page[offset].HasValue)
            {
                throw new ArgumentException($"Duplicate monster attribute {definition}.");
            }

            page[offset] = stat.Value;
        }

        this._pages = pages;
    }

    internal bool TryGet(AttributeDefinition definition, out float value)
    {
        var identity = definition.Identity;
        var slot = identity.Slot;
        if (slot < 0)
        {
            slot = identity.FindSlot();
        }

        if (slot >= 0)
        {
            var pageIndex = slot >> PageBits;
            var offset = slot & PageMask;
            if ((uint)pageIndex < (uint)this._pages.Length && this._pages[pageIndex]?[offset] is { } found)
            {
                value = found;
                return true;
            }

            value = default;
            return false;
        }

        return this._fallback.TryGetValue(identity.Id, out value);
    }
}
