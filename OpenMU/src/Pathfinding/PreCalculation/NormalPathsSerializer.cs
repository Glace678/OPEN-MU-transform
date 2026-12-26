// <copyright file="NormalPathsSerializer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.PreCalculation;

using System.IO;

/// <summary>
/// Serializes the path infos into the normal format. Every point uses exactly 2 bytes.
/// </summary>
/// <seealso cref="OpenMU.Pathfinding.PreCalculation.IPathsSerializer" />
internal class NormalPathsSerializer : IPathsSerializer
{
    private const int ElementSize = 6;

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
            targetStream.WriteByte(info.Combination.End.X);
            targetStream.WriteByte(info.Combination.End.Y);
            targetStream.WriteByte(info.NextStep.X);
            targetStream.WriteByte(info.NextStep.Y);
        }
    }

    private static IEnumerable<PathInfo> DeserializeCore(Stream source)
    {
        var buffer = new byte[ElementSize];
        while (PathsSerializeExtensions.TryReadRecord(source, buffer))
        {
            var start = new Point(buffer[0], buffer[1]);
            var end = new Point(buffer[2], buffer[3]);
            var nextStep = new Point(buffer[4], buffer[5]);
            yield return new PathInfo(new PointCombination(start, end), nextStep);
        }
    }
}
