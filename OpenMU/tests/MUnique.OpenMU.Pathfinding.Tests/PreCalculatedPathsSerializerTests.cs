// <copyright file="PreCalculatedPathsSerializerTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.Tests;

using System.IO;
using System.IO.Compression;
using MUnique.OpenMU.Pathfinding.PreCalculation;

/// <summary>
/// Round-trip tests for the compact and normal pre-calculated path serializers.
/// </summary>
[TestFixture]
public class PreCalculatedPathsSerializerTests
{
    private const int FixedSeed = 20260303;

    private static readonly PathInfo[] SamplePaths =
    [
        new(new PointCombination(new Point(10, 20), new Point(12, 22)), new Point(11, 21)),
        new(new PointCombination(new Point(30, 40), new Point(33, 41)), new Point(31, 40)),
        new(new PointCombination(new Point(200, 200), new Point(202, 203)), new Point(201, 201)),
    ];

    /// <summary>The normal format must round-trip every record, including the last.</summary>
    [Test]
    public void NormalSerializerRoundTripsAllRecords()
    {
        var serializer = new NormalPathsSerializer();
        using var stream = new MemoryStream();
        serializer.Serialize(SamplePaths, stream);
        stream.Position = 0;

        var restored = serializer.Deserialize(stream).ToArray();

        Assert.That(restored, Has.Length.EqualTo(SamplePaths.Length));
        AssertPathEqual(restored[0], SamplePaths[0]);
        AssertPathEqual(restored[^1], SamplePaths[^1]);
    }

    /// <summary>The compact format must round-trip offsets within its bounded range.</summary>
    [Test]
    public void CompactSerializerRoundTripsAllRecords()
    {
        var compactPaths = new[]
        {
            new PathInfo(new PointCombination(new Point(10, 20), new Point(12, 22)), new Point(11, 21)),
            new PathInfo(new PointCombination(new Point(30, 40), new Point(33, 41)), new Point(31, 40)),
        };
        var serializer = new CompactPathsSerializer();
        using var stream = new MemoryStream();
        serializer.Serialize(compactPaths, stream);
        stream.Position = 0;

        var restored = serializer.Deserialize(stream).ToArray();

        Assert.That(restored, Has.Length.EqualTo(compactPaths.Length));
        AssertPathEqual(restored[0], compactPaths[0]);
        AssertPathEqual(restored[^1], compactPaths[^1]);
    }

    /// <summary>Deserializing from a null stream must throw ArgumentNullException.</summary>
    [Test]
    public void DeserializeFromStreamThrowsOnNullStream()
    {
        Stream? source = null;

        Assert.Throws<ArgumentNullException>(() => source!.DeserializeFromStream());
    }

    /// <summary>Deserializing from an empty stream must throw EndOfStreamException.</summary>
    [Test]
    public void DeserializeFromStreamThrowsOnEmptyStream()
    {
        using var emptyStream = new MemoryStream();

        Assert.Throws<EndOfStreamException>(() => emptyStream.DeserializeFromStream());
    }

    /// <summary>Deserializing an unknown format byte must throw InvalidDataException.</summary>
    [Test]
    public void DeserializeFromStreamThrowsOnUnknownFormatByte()
    {
        using var stream = new MemoryStream([0x99]);

        Assert.Throws<InvalidDataException>(() => stream.DeserializeFromStream());
    }

    /// <summary>Serializing with an undefined PathInfoFormat must throw ArgumentOutOfRangeException.</summary>
    [Test]
    public void SerializeToStreamThrowsOnInvalidFormat()
    {
        using var stream = new MemoryStream();
        var invalidFormat = (PathsSerializeExtensions.PathInfoFormat)0x99;

        Assert.Throws<ArgumentOutOfRangeException>(() => SamplePaths.SerializeToStream(stream, invalidFormat));
    }

    /// <summary>A stream containing only a valid format byte must deserialize cleanly to an empty sequence.</summary>
    /// <param name="format">The path info format.</param>
    [TestCase(PathsSerializeExtensions.PathInfoFormat.Compact)]
    [TestCase(PathsSerializeExtensions.PathInfoFormat.Normal)]
    public void DeserializeFromStreamAllowsEmptyRecordSet(PathsSerializeExtensions.PathInfoFormat format)
    {
        using var stream = new MemoryStream();
        Array.Empty<PathInfo>().SerializeToStream(stream, format);
        stream.Position = 0;

        var restored = stream.DeserializeFromStream().ToArray();

        Assert.That(restored, Is.Empty);
    }

    /// <summary>Both formats must round-trip fixed-seed records through a non-seekable GZipStream.</summary>
    /// <param name="format">The path info format.</param>
    [TestCase(PathsSerializeExtensions.PathInfoFormat.Compact)]
    [TestCase(PathsSerializeExtensions.PathInfoFormat.Normal)]
    public void RoundTripsFixedSeedPathsThroughNonSeekableGZipStream(PathsSerializeExtensions.PathInfoFormat format)
    {
        var expected = CreateFixedSeedPaths(FixedSeed, count: 64);
        using var compressed = new MemoryStream();
        using (var gzipWriter = new GZipStream(compressed, CompressionLevel.Fastest, leaveOpen: true))
        {
            expected.SerializeToStream(gzipWriter, format);
        }

        compressed.Position = 0;
        using var gzipReader = new GZipStream(compressed, CompressionMode.Decompress, leaveOpen: true);

        Assert.That(gzipReader.CanSeek, Is.False);
        var restored = gzipReader.DeserializeFromStream().ToArray();

        Assert.That(restored, Has.Length.EqualTo(expected.Length));
        for (var i = 0; i < expected.Length; i++)
        {
            AssertPathEqual(restored[i], expected[i]);
        }
    }

    /// <summary>Both formats must handle partial Stream.Read calls on non-seekable streams.</summary>
    /// <param name="format">The path info format.</param>
    [TestCase(PathsSerializeExtensions.PathInfoFormat.Compact)]
    [TestCase(PathsSerializeExtensions.PathInfoFormat.Normal)]
    public void RoundTripsFixedSeedPathsThroughSingleByteChunkedStream(PathsSerializeExtensions.PathInfoFormat format)
    {
        var expected = CreateFixedSeedPaths(FixedSeed, count: 16);
        using var raw = new MemoryStream();
        expected.SerializeToStream(raw, format);

        using var chunked = new ChunkedNonSeekableStream(raw.ToArray(), maxBytesPerRead: 1);
        var restored = chunked.DeserializeFromStream().ToArray();

        Assert.That(restored, Has.Length.EqualTo(expected.Length));
        for (var i = 0; i < expected.Length; i++)
        {
            AssertPathEqual(restored[i], expected[i]);
        }
    }

    /// <summary>Normal format deserialization must throw EndOfStreamException on truncated trailing bytes.</summary>
    /// <param name="trailingBytes">The number of trailing partial record bytes.</param>
    [TestCase(1)]
    [TestCase(2)]
    [TestCase(3)]
    [TestCase(4)]
    [TestCase(5)]
    public void NormalSerializerThrowsOnTruncatedTrailingBytes(int trailingBytes)
    {
        using var stream = new MemoryStream();
        SamplePaths.SerializeToStream(stream, PathsSerializeExtensions.PathInfoFormat.Normal);
        for (var i = 0; i < trailingBytes; i++)
        {
            stream.WriteByte(0x01);
        }

        stream.Position = 0;

        Assert.Throws<EndOfStreamException>(() => _ = stream.DeserializeFromStream().ToArray());
    }

    /// <summary>Compact format deserialization must throw EndOfStreamException on truncated trailing bytes.</summary>
    /// <param name="trailingBytes">The number of trailing partial record bytes.</param>
    [TestCase(1)]
    [TestCase(2)]
    [TestCase(3)]
    public void CompactSerializerThrowsOnTruncatedTrailingBytes(int trailingBytes)
    {
        using var stream = new MemoryStream();
        SamplePaths.SerializeToStream(stream, PathsSerializeExtensions.PathInfoFormat.Compact);
        for (var i = 0; i < trailingBytes; i++)
        {
            stream.WriteByte(0x01);
        }

        stream.Position = 0;

        Assert.Throws<EndOfStreamException>(() => _ = stream.DeserializeFromStream().ToArray());
    }

    /// <summary>Compact deserialization must reject underflowing offsets at (2, 2) instead of wrapping to 250.</summary>
    /// <param name="endDiff">The encoded end diff byte.</param>
    /// <param name="nextStepDiff">The encoded nextStep diff byte.</param>
    [TestCase((byte)0x00, (byte)0x88)]
    [TestCase((byte)0x88, (byte)0x00)]
    public void CompactSerializerThrowsOnCoordinateUnderflowAtTwoTwo(byte endDiff, byte nextStepDiff)
    {
        byte[] payload = [(byte)PathsSerializeExtensions.PathInfoFormat.Compact, 2, 2, endDiff, nextStepDiff];
        using var stream = new MemoryStream(payload);

        Assert.Throws<InvalidDataException>(() => _ = stream.DeserializeFromStream().ToArray());
    }

    /// <summary>Compact deserialization must reject overflowing offsets at (254, 254) instead of wrapping to 5.</summary>
    /// <param name="endDiff">The encoded end diff byte.</param>
    /// <param name="nextStepDiff">The encoded nextStep diff byte.</param>
    [TestCase((byte)0xFF, (byte)0x88)]
    [TestCase((byte)0x88, (byte)0xFF)]
    public void CompactSerializerThrowsOnCoordinateOverflowAtTwoFiveFour(byte endDiff, byte nextStepDiff)
    {
        byte[] payload = [(byte)PathsSerializeExtensions.PathInfoFormat.Compact, 254, 254, endDiff, nextStepDiff];
        using var stream = new MemoryStream(payload);

        Assert.Throws<InvalidDataException>(() => _ = stream.DeserializeFromStream().ToArray());
    }

    /// <summary>Compact serialization must round-trip valid boundary coordinates (0, 0) and (255, 255).</summary>
    [Test]
    public void CompactSerializerRoundTripsValidBoundaryCoordinates()
    {
        var boundaryPaths = new[]
        {
            new PathInfo(new PointCombination(new Point(0, 0), new Point(0, 0)), new Point(0, 0)),
            new PathInfo(new PointCombination(new Point(2, 2), new Point(0, 0)), new Point(1, 1)),
            new PathInfo(new PointCombination(new Point(255, 255), new Point(255, 255)), new Point(255, 255)),
            new PathInfo(new PointCombination(new Point(254, 254), new Point(255, 255)), new Point(255, 254)),
        };

        using var stream = new MemoryStream();
        boundaryPaths.SerializeToStream(stream, PathsSerializeExtensions.PathInfoFormat.Compact);
        stream.Position = 0;

        var restored = stream.DeserializeFromStream().ToArray();

        Assert.That(restored, Has.Length.EqualTo(boundaryPaths.Length));
        for (var i = 0; i < boundaryPaths.Length; i++)
        {
            AssertPathEqual(restored[i], boundaryPaths[i]);
        }
    }

    private static PathInfo[] CreateFixedSeedPaths(int seed, int count)
    {
        var random = new Random(seed);
        var result = new PathInfo[count];
        for (var i = 0; i < count; i++)
        {
            var startX = random.Next(8, 248);
            var startY = random.Next(8, 248);
            var endX = startX + random.Next(-7, 8);
            var endY = startY + random.Next(-7, 8);
            var nextX = startX + Math.Sign(endX - startX);
            var nextY = startY + Math.Sign(endY - startY);
            result[i] = new PathInfo(
                new PointCombination(new Point((byte)startX, (byte)startY), new Point((byte)endX, (byte)endY)),
                new Point((byte)nextX, (byte)nextY));
        }

        return result;
    }

    private static void AssertPathEqual(PathInfo actual, PathInfo expected)
    {
        Assert.Multiple(() =>
        {
            Assert.That(actual.Combination.Start, Is.EqualTo(expected.Combination.Start));
            Assert.That(actual.Combination.End, Is.EqualTo(expected.Combination.End));
            Assert.That(actual.NextStep, Is.EqualTo(expected.NextStep));
        });
    }

    private sealed class ChunkedNonSeekableStream : Stream
    {
        private readonly byte[] data;
        private readonly int maxBytesPerRead;
        private int offset;

        public ChunkedNonSeekableStream(byte[] data, int maxBytesPerRead)
        {
            this.data = data;
            this.maxBytesPerRead = maxBytesPerRead;
        }

        public override bool CanRead => true;

        public override bool CanSeek => false;

        public override bool CanWrite => false;

        public override long Length => throw new NotSupportedException();

        public override long Position
        {
            get => throw new NotSupportedException();
            set => throw new NotSupportedException();
        }

        public override void Flush()
        {
        }

        public override int Read(byte[] buffer, int offset, int count)
        {
            var remaining = this.data.Length - this.offset;
            if (remaining <= 0)
            {
                return 0;
            }

            var toCopy = Math.Min(Math.Min(count, this.maxBytesPerRead), remaining);
            Buffer.BlockCopy(this.data, this.offset, buffer, offset, toCopy);
            this.offset += toCopy;
            return toCopy;
        }

        public override long Seek(long offset, SeekOrigin origin) => throw new NotSupportedException();

        public override void SetLength(long value) => throw new NotSupportedException();

        public override void Write(byte[] buffer, int offset, int count) => throw new NotSupportedException();
    }
}
