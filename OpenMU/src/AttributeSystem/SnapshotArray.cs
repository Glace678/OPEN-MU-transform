// <copyright file="SnapshotArray.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 复制删除位置以外的两段，保留原顺序。旧数组始终属于已经取得它的读者。
namespace MUnique.OpenMU.AttributeSystem;

internal static class SnapshotArray
{
    internal static T[] Without<T>(T[] source, int index)
    {
        var result = new T[source.Length - 1];
        Array.Copy(source, result, index);
        Array.Copy(source, index + 1, result, index, result.Length - index);
        return result;
    }
}
