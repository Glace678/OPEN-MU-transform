// <copyright file="CompactPathsSerializer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.PreCalculation;

using System.IO;

/// <summary>
/// Serializes the path infos into a more compact format.
/// This format uses just 1 byte for end and 1 byte for next step.
/// It can only be used for maximumRange lower than 8, because of the space limitation.
/// </summary>
internal class CompactPathsSerializer : IPathsSerializer
{
    private const int ElementSize = 4;
    private const int CompactOffsetBias = 8;

    /// <inheritdoc/>
    public IEnumerable<PathInfo> Deserialize(Stream source)
    {
        ArgumentNullException.ThrowIfNull(source);
        return DeserializeCore(source);
    }

    /// <inheritdoc/>
    public void Serialize(IEnumerable<PathInfo> pathInfos, Stream targetStream)
    {
        foreach (var info in pathInfos)
        {
            targetStream.WriteByte(info.Combination.Start.X);
            targetStream.WriteByte(info.Combination.Start.Y);
            targetStream.WriteByte(CalcDiff(info.Combination.Start, info.Combination.End));
            targetStream.WriteByte(CalcDiff(info.Combination.Start, info.NextStep));
        }
    }

    private static IEnumerable<PathInfo> DeserializeCore(Stream source)
    {
        var buffer = new byte[ElementSize];
        while (PathsSerializeExtensions.TryReadRecord(source, buffer))
        {
            var startX = buffer[0];
            var startY = buffer[1];
            var start = new Point(startX, startY);
            var end = DecodePoint(startX, startY, buffer[2], "end");
            var nextStep = DecodePoint(startX, startY, buffer[3], "nextStep");
            yield return new PathInfo(new PointCombination(start, end), nextStep);
        }
    }

    private static Point DecodePoint(byte startX, byte startY, byte diffByte, string pointName)
    {
        var xOffset = (diffByte >> 4) & 0x0F;
        var yOffset = diffByte & 0x0F;
        var decodedX = startX + xOffset - CompactOffsetBias;
        var decodedY = startY + yOffset - CompactOffsetBias;
        if (decodedX is < byte.MinValue or > byte.MaxValue || decodedY is < byte.MinValue or > byte.MaxValue)
        {
            throw new InvalidDataException(
                $"Decoded compact {pointName} ({decodedX}, {decodedY}) from ({startX}, {startY}) is out of range.");
        }

        return new Point((byte)decodedX, (byte)decodedY);
    }

    private static byte CalcDiff(Point start, Point end)
    {
        int diffX = end.X - start.X + CompactOffsetBias;
        int diffY = end.Y - start.Y + CompactOffsetBias;
        if (diffX is < 0 or > 15)
        {
            throw new ArgumentException(
                $"The biased difference between start and end in the x value must be between 0 and 15. start: {start}, end: {end}");
        }

        if (diffY is < 0 or > 15)
        {
            throw new ArgumentException(
                $"The biased difference between start and end in the y value must be between 0 and 15. start: {start}, end: {end}");
        }

        return (byte)(((diffX << 4) & 0xF0) | (diffY & 0x0F));
    }
}
