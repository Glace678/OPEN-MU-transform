// <copyright file="RecordedDropRandomizer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Tests;

using System.IO;
using MUnique.OpenMU.GameLogic;

internal sealed class RecordedDropRandomizer(int seed, BinaryWriter trace) : IRandomizer
{
    private readonly Random _source = new(seed);

    public bool NextRandomBool()
    {
        trace.Write((byte)1);
        return this._source.Next(0, 2) == 1;
    }

    public bool NextRandomBool(int percent)
    {
        trace.Write((byte)2);
        trace.Write(percent);
        return (percent != 0 && percent == 100) || (percent != 0 && this._source.Next(0, 100) < percent);
    }

    public bool NextRandomBool(int chance, int basis)
    {
        trace.Write((byte)3);
        trace.Write(chance);
        trace.Write(basis);
        return this._source.Next(0, basis) < chance;
    }

    public bool NextRandomBool(double chance)
    {
        trace.Write((byte)4);
        trace.Write(chance);
        return chance != 0 && this._source.NextDouble() <= chance;
    }

    public int NextInt(int min, int max)
    {
        trace.Write((byte)5);
        trace.Write(min);
        trace.Write(max);
        return this._source.Next(min, max);
    }

    public int NextInt(uint min, uint max)
    {
        trace.Write((byte)6);
        trace.Write(min);
        trace.Write(max);
        return (int)this._source.NextInt64(min, max);
    }

    public uint NextUInt(uint min, uint max)
    {
        trace.Write((byte)7);
        trace.Write(min);
        trace.Write(max);
        return (uint)this._source.NextInt64(min, max);
    }

    public double NextDouble()
    {
        trace.Write((byte)8);
        return this._source.NextDouble();
    }
}

internal sealed class MinimumDropRandomizer : IRandomizer
{
    public bool NextRandomBool() => true;

    public bool NextRandomBool(int percent) => percent > 0;

    public bool NextRandomBool(int chance, int basis) => chance > 0;

    public bool NextRandomBool(double chance) => chance > 0;

    public int NextInt(int min, int max) => min;

    public int NextInt(uint min, uint max) => (int)min;

    public uint NextUInt(uint min, uint max) => min;

    public double NextDouble() => 0;
}
