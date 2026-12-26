// <copyright file="JsonObjectDeserializerTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.IO;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Json;
using MUnique.OpenMU.Persistence.Json;
using MUnique.OpenMU.PlugIns;
using EfJsonObjectDeserializer = MUnique.OpenMU.Persistence.EntityFramework.Json.JsonObjectDeserializer;

/// <summary>
/// Tests for <see cref="MUnique.OpenMU.Persistence.Json.JsonObjectDeserializer"/>,
/// <see cref="EfJsonObjectDeserializer"/>, and <see cref="JsonObjectLoader"/>.
/// </summary>
[TestFixture]
[NonParallelizable]
internal class JsonObjectDeserializerTests
{
    /// <summary>
    /// Verifies that <see cref="MUnique.OpenMU.Persistence.Json.JsonObjectDeserializer.DeserializeAsync{T}"/>
    /// throws when given an already-cancelled <see cref="CancellationToken"/>.
    /// </summary>
    [Test]
    public void DeserializeAsyncRespectsPreCancelledToken()
    {
        var deserializer = new EfJsonObjectDeserializer();
        using var stream = new MemoryStream(Encoding.UTF8.GetBytes("{\"Name\":\"Lorencia\"}"));
        using var cts = new CancellationTokenSource();
        cts.Cancel();

        Assert.CatchAsync<OperationCanceledException>(async () =>
            await deserializer.DeserializeAsync<SamplePayload>(stream, new IdReferenceHandler(), cts.Token)
                .ConfigureAwait(false));
    }

    /// <summary>
    /// Verifies that <see cref="MUnique.OpenMU.Persistence.Json.JsonObjectDeserializer.DeserializeAsync{T}"/>
    /// forwards the <see cref="CancellationToken"/> to asynchronous stream reads.
    /// </summary>
    [Test]
    public void DeserializeAsyncRespectsCancellationDuringStreamRead()
    {
        var deserializer = new EfJsonObjectDeserializer();
        using var cts = new CancellationTokenSource();
        using var stream = new CancellingReadStream(cts);

        Assert.CatchAsync<OperationCanceledException>(async () =>
            await deserializer.DeserializeAsync<SamplePayload>(stream, new IdReferenceHandler(), cts.Token)
                .ConfigureAwait(false));
        Assert.That(stream.ReadAsyncCalled, Is.True);
        Assert.That(stream.ReceivedCanBeCanceledToken, Is.True);
    }

    /// <summary>
    /// Verifies that <see cref="EfJsonObjectDeserializer"/> caches <see cref="JsonSerializerOptions"/>
    /// per <see cref="ReferenceHandler"/> without invoking <c>BeforeDeserialize</c> repeatedly or
    /// mutating converter registration order.
    /// </summary>
    [Test]
    public async Task EntityFrameworkDeserializerReusesCachedOptionsWithoutMutatingConverterOrderAsync()
    {
        var existingConverters = JsonConverterRegistry.Converters.ToList();
        var firstMarker = new MarkerConverterA();
        var secondMarker = new MarkerConverterB();
        JsonConverterRegistry.ClearConverters();
        JsonConverterRegistry.RegisterConverter(firstMarker);
        JsonConverterRegistry.RegisterConverter(secondMarker);

        try
        {
            var deserializer = new InspectableEfDeserializer();
            var handler = new IdReferenceHandler();
            var payloadBytes = Encoding.UTF8.GetBytes("{\"Name\":\"Noria\"}");

            await using var firstStream = new MemoryStream(payloadBytes);
            var first = await deserializer.DeserializeAsync<SamplePayload>(firstStream, handler).ConfigureAwait(false);

            await using var secondStream = new MemoryStream(payloadBytes);
            var second = await deserializer.DeserializeAsync<SamplePayload>(secondStream, handler).ConfigureAwait(false);

            using var thirdStream = new MemoryStream(payloadBytes);
            var third = deserializer.Deserialize<SamplePayload>(thirdStream, handler);

            Assert.That(first?.Name, Is.EqualTo("Noria"));
            Assert.That(second?.Name, Is.EqualTo("Noria"));
            Assert.That(third?.Name, Is.EqualTo("Noria"));
            Assert.That(deserializer.BeforeDeserializeCallCount, Is.EqualTo(1));
            Assert.That(deserializer.CapturedOptions, Has.Count.EqualTo(1));

            var cachedOptions = deserializer.CapturedOptions[0];
            Assert.That(cachedOptions.IsReadOnly, Is.True);
            Assert.That(cachedOptions.Converters, Has.Count.EqualTo(3));
            Assert.That(cachedOptions.Converters[0], Is.InstanceOf<ReferenceResolvingConverterFactory>());
            Assert.That(cachedOptions.Converters[1], Is.SameAs(firstMarker));
            Assert.That(cachedOptions.Converters[2], Is.SameAs(secondMarker));

            await using var fourthStream = new MemoryStream(payloadBytes);
            var distinctHandler = new IdReferenceHandler();
            var fourth = await deserializer
                .DeserializeAsync<SamplePayload>(fourthStream, distinctHandler)
                .ConfigureAwait(false);

            Assert.That(fourth?.Name, Is.EqualTo("Noria"));
            Assert.That(deserializer.BeforeDeserializeCallCount, Is.EqualTo(2));
            Assert.That(deserializer.CapturedOptions[1], Is.Not.SameAs(cachedOptions));
            Assert.That(deserializer.CapturedOptions[1].Converters[0], Is.SameAs(cachedOptions.Converters[0]));
        }
        finally
        {
            JsonConverterRegistry.ClearConverters();
            foreach (var converter in existingConverters)
            {
                JsonConverterRegistry.RegisterConverter(converter);
            }
        }
    }

    /// <summary>
    /// Verifies that <see cref="JsonObjectLoader.LoadObjectAsync{T}"/> throws <see cref="ArgumentException"/>
    /// when the requested entity type is not part of <see cref="DbContext.Model"/>.
    /// </summary>
    [Test]
    public void LoadObjectAsyncThrowsArgumentExceptionForUnmappedEntityType()
    {
        if (!ConnectionConfigurator.IsInitialized)
        {
            ConnectionConfigurator.Initialize(new ConfigFileDatabaseConnectionStringProvider());
        }

        using var context = new EmptyDbContext();
        var loader = new JsonObjectLoader(
            new JsonQueryBuilder(),
            new EfJsonObjectDeserializer(),
            new IdReferenceHandler());

        Assert.ThrowsAsync<ArgumentException>(async () =>
            await loader.LoadObjectAsync<UnmappedEntity>(Guid.NewGuid(), context).ConfigureAwait(false));
        Assert.ThrowsAsync<ArgumentException>(async () =>
            await loader.LoadObjectAsync<UnmappedEntity>(Guid.NewGuid(), context).ConfigureAwait(false));
    }

    private sealed class SamplePayload
    {
        public string? Name { get; set; }
    }

    private sealed class UnmappedEntity : IIdentifiable
    {
        public Guid Id { get; set; }
    }

    private sealed class EmptyDbContext : DbContext
    {
    }

    private sealed class InspectableEfDeserializer : EfJsonObjectDeserializer
    {
        public int BeforeDeserializeCallCount { get; private set; }

        public List<JsonSerializerOptions> CapturedOptions { get; } = [];

        protected override void BeforeDeserialize(JsonSerializerOptions options)
        {
            this.BeforeDeserializeCallCount++;
            this.CapturedOptions.Add(options);
            base.BeforeDeserialize(options);
        }
    }

    private sealed class MarkerConverterA : JsonConverter<MarkerTypeA>
    {
        public override MarkerTypeA? Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options) =>
            new();

        public override void Write(Utf8JsonWriter writer, MarkerTypeA value, JsonSerializerOptions options) =>
            writer.WriteNullValue();
    }

    private sealed class MarkerConverterB : JsonConverter<MarkerTypeB>
    {
        public override MarkerTypeB? Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options) =>
            new();

        public override void Write(Utf8JsonWriter writer, MarkerTypeB value, JsonSerializerOptions options) =>
            writer.WriteNullValue();
    }

    private sealed class MarkerTypeA
    {
    }

    private sealed class MarkerTypeB
    {
    }

    private sealed class CancellingReadStream : Stream
    {
        private readonly CancellationTokenSource _cts;

        public CancellingReadStream(CancellationTokenSource cts)
        {
            this._cts = cts;
        }

        public bool ReadAsyncCalled { get; private set; }

        public bool ReceivedCanBeCanceledToken { get; private set; }

        public override bool CanRead => true;

        public override bool CanSeek => false;

        public override bool CanWrite => false;

        public override long Length => throw new NotSupportedException();

        public override long Position
        {
            get => throw new NotSupportedException();
            set => throw new NotSupportedException();
        }

        public override ValueTask<int> ReadAsync(Memory<byte> buffer, CancellationToken cancellationToken = default)
        {
            this.ReadAsyncCalled = true;
            this.ReceivedCanBeCanceledToken = cancellationToken.CanBeCanceled;
            this._cts.Cancel();
            cancellationToken.ThrowIfCancellationRequested();
            return ValueTask.FromResult(0);
        }

        public override void Flush()
        {
        }

        public override int Read(byte[] buffer, int offset, int count) => throw new NotSupportedException();

        public override long Seek(long offset, SeekOrigin origin) => throw new NotSupportedException();

        public override void SetLength(long value) => throw new NotSupportedException();

        public override void Write(byte[] buffer, int offset, int count) => throw new NotSupportedException();
    }
}
