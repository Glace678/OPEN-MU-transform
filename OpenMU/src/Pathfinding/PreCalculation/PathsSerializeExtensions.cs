// <copyright file="PathsSerializeExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.PreCalculation;

using System.IO;

/// <summary>
/// Extension methods for paths serialization.
/// </summary>
public static class PathsSerializeExtensions
{
    /// <summary>
    /// The format in which the path infos will be serialized.
    /// </summary>
    public enum PathInfoFormat
    {
        /// <summary>
        /// The compact format.
        /// This format uses just 1 byte for end and 1 byte for next step.
        /// It can only be used for maximumRange lower than 8, because of the space limitation.
        /// </summary>
        Compact,

        /// <summary>
        /// The normal format. Every point uses exactly 2 bytes.
        /// </summary>
        Normal,
    }

    /// <summary>
    /// Serializes the path infos to the target stream.
    /// </summary>
    /// <param name="pathInfos">The path infos.</param>
    /// <param name="target">The target stream.</param>
    /// <param name="format">The format.</param>
    public static void SerializeToStream(this IEnumerable<PathInfo> pathInfos, Stream target, PathInfoFormat format)
    {
        ArgumentNullException.ThrowIfNull(pathInfos);
        ArgumentNullException.ThrowIfNull(target);

        IPathsSerializer serializer = format switch
        {
            PathInfoFormat.Compact => new CompactPathsSerializer(),
            PathInfoFormat.Normal => new NormalPathsSerializer(),
            _ => throw new ArgumentOutOfRangeException(nameof(format), format, "Unsupported path info format."),
        };

        target.WriteByte((byte)format);
        serializer.Serialize(pathInfos, target);
    }

    /// <summary>
    /// Deserializes the path infos from the source stream.
    /// </summary>
    /// <param name="source">The source stream.</param>
    /// <returns>The path infos.</returns>
    public static IEnumerable<PathInfo> DeserializeFromStream(this Stream source)
    {
        ArgumentNullException.ThrowIfNull(source);

        var formatByte = source.ReadByte();
        if (formatByte < 0)
        {
            throw new EndOfStreamException("The source stream ended before a path info format header could be read.");
        }

        IPathsSerializer serializer = (PathInfoFormat)formatByte switch
        {
            PathInfoFormat.Compact => new CompactPathsSerializer(),
            PathInfoFormat.Normal => new NormalPathsSerializer(),
            _ => throw new InvalidDataException($"Unknown path info format byte: 0x{formatByte:X2}."),
        };

        return serializer.Deserialize(source);
    }

    /// <summary>
    /// Reads a complete serialized record into <paramref name="buffer"/> sequentially without seeking.
    /// </summary>
    /// <param name="source">The source stream.</param>
    /// <param name="buffer">The destination buffer sized to one serialized record.</param>
    /// <returns><see langword="true"/> when a full record was read; <see langword="false"/> on clean EOF.</returns>
    /// <exception cref="EndOfStreamException">Thrown when EOF occurs mid-record.</exception>
    internal static bool TryReadRecord(Stream source, byte[] buffer)
    {
        var totalRead = 0;
        while (totalRead < buffer.Length)
        {
            var bytesRead = source.Read(buffer, totalRead, buffer.Length - totalRead);
            if (bytesRead == 0 && totalRead == 0)
            {
                return false;
            }

            if (bytesRead == 0)
            {
                throw new EndOfStreamException(
                    $"Unexpected end of stream after reading {totalRead} of {buffer.Length} record bytes.");
            }

            totalRead += bytesRead;
        }

        return true;
    }
}
