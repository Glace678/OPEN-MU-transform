// <copyright file="FloatCache.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 非负字保存完整 float 位；每次失效用独一负戳。计算不持锁，重入或并发失效后旧结果无法回填。
namespace MUnique.OpenMU.AttributeSystem;

using System.Runtime.CompilerServices;
using System.Threading;

internal sealed class FloatCache
{
    private long _generation;
    private long _entry = long.MinValue;

    [MethodImpl(MethodImplOptions.AggressiveInlining)]
    internal float Read(IAttributeCalculation source)
    {
        var entry = Volatile.Read(ref this._entry);
        return entry >= 0 ? BitConverter.UInt32BitsToSingle((uint)entry) : this.Refresh(source, entry);
    }

    internal void Invalidate()
    {
        var stamp = Interlocked.Decrement(ref this._generation);
        Interlocked.Exchange(ref this._entry, stamp);
    }

    private float Refresh(IAttributeCalculation source, long stamp)
    {
        var value = source.Calculate();
        Interlocked.CompareExchange(ref this._entry, BitConverter.SingleToUInt32Bits(value), stamp);
        return value;
    }
}
