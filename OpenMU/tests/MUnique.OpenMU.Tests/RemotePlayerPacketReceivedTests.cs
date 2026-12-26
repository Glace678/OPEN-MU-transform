// <copyright file="RemotePlayerPacketReceivedTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Buffers;
using System.IO;
using System.IO.Pipelines;
using System.Net;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using Microsoft.Extensions.Logging;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.MessageHandler;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// Regression tests for <see cref="RemotePlayer"/> incoming packet dispatch,
/// pooled buffer lifetime, length slicing, and error/cancellation logging.
/// </summary>
[TestFixture]
public class RemotePlayerPacketReceivedTests
{
    private const byte ThrowingHandlerKey = 0xF1;
    private const byte CancelingHandlerKey = 0xF2;
    private const byte CapturingHandlerKey = 0xF3;

    /// <summary>
    /// Verifies that when a handler throws for a packet larger than 255 bytes,
    /// error logging reads the rented buffer BEFORE it is returned to the pool,
    /// and the rented owner is still disposed afterward.
    /// </summary>
    [Test]
    public async Task LargePacketHandlerExceptionLogsBeforePoolReturnAsync()
    {
        var timeline = new List<string>();
        using var pool = new TrackingMemoryPool(timeline);
        var loggerFactory = new RecordingLoggerFactory(LogLevel.Error, () => pool.LastOwner?.IsDisposed ?? false, timeline);
        var (player, connection) = CreateRemotePlayer(loggerFactory, pool);
        await using var _ = player.ConfigureAwait(false);

        var packet = new byte[300];
        packet[0] = 0xC2;
        packet[1] = (byte)(packet.Length >> 8);
        packet[2] = (byte)(packet.Length & 0xFF);
        packet[3] = ThrowingHandlerKey;
        for (int i = 4; i < packet.Length; i++)
        {
            packet[i] = (byte)(i & 0xFF);
        }

        await connection.RaisePacketReceivedAsync(new ReadOnlySequence<byte>(packet)).ConfigureAwait(false);

        Assert.That(pool.RentCount, Is.EqualTo(1));
        Assert.That(pool.LastOwner, Is.Not.Null);
        Assert.That(pool.LastOwner!.IsDisposed, Is.True);

        var errorLogs = loggerFactory.Entries.Where(e => e.Level == LogLevel.Error).ToList();
        Assert.That(errorLogs, Has.Count.EqualTo(1));
        Assert.That(errorLogs[0].OwnerDisposedAtLogTime, Is.False);
        Assert.That(errorLogs[0].Exception, Is.TypeOf<InvalidOperationException>());
        Assert.That(errorLogs[0].Message, Does.Contain(packet.AsString()));
        Assert.That(timeline, Is.EqualTo(new[] { "Rent", "Log:Error", "Dispose" }));
    }

    /// <summary>
    /// Verifies that small packets (&lt;= 255 bytes) are sliced by <see cref="ReadOnlySequence{T}.Length"/>
    /// rather than the header's declared size, so length-mismatched small buffers never throw
    /// <see cref="ArgumentOutOfRangeException"/> or leak stale bytes.
    /// </summary>
    [Test]
    public async Task LengthMismatchedSmallBuffersDoNotThrowArgumentOutOfRangeAsync()
    {
        var timeline = new List<string>();
        using var pool = new TrackingMemoryPool(timeline);
        var loggerFactory = new RecordingLoggerFactory(LogLevel.Error, () => false, timeline);
        var (player, connection) = CreateRemotePlayer(loggerFactory, pool);
        await using var _ = player.ConfigureAwait(false);

        // C2 header declaring 0x0500 (1280) bytes, while actual sequence is only 10 bytes.
        var oversizedC2HeaderPacket = new byte[] { 0xC2, 0x05, 0x00, CapturingHandlerKey, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };

        // C1 header declaring 0x40 (64) bytes, while actual sequence is only 5 bytes.
        var mismatchedC1HeaderPacket = new byte[] { 0xC1, 0x40, CapturingHandlerKey, 0xAA, 0xBB };

        await connection.RaisePacketReceivedAsync(new ReadOnlySequence<byte>(oversizedC2HeaderPacket)).ConfigureAwait(false);
        await connection.RaisePacketReceivedAsync(new ReadOnlySequence<byte>(mismatchedC1HeaderPacket)).ConfigureAwait(false);

        Assert.That(pool.RentCount, Is.EqualTo(0));
        Assert.That(loggerFactory.Entries.Where(e => e.Level == LogLevel.Error), Is.Empty);

        var captured = CapturingPacketHandler.GetCaptured(player);
        Assert.That(captured, Has.Count.EqualTo(2));
        Assert.That(captured[0], Is.EqualTo(oversizedC2HeaderPacket));
        Assert.That(captured[1], Is.EqualTo(mismatchedC1HeaderPacket));
    }

    /// <summary>
    /// Verifies that <see cref="OperationCanceledException"/> during packet handling is not logged
    /// as an error and still returns the rented buffer to the pool.
    /// </summary>
    [Test]
    public async Task OperationCanceledExceptionIsNotLoggedAsErrorAndDisposesPoolOwnerAsync()
    {
        var timeline = new List<string>();
        using var pool = new TrackingMemoryPool(timeline);
        var loggerFactory = new RecordingLoggerFactory(LogLevel.Error, () => pool.LastOwner?.IsDisposed ?? false, timeline);
        var (player, connection) = CreateRemotePlayer(loggerFactory, pool);
        await using var _ = player.ConfigureAwait(false);

        var packet = new byte[300];
        packet[0] = 0xC2;
        packet[1] = (byte)(packet.Length >> 8);
        packet[2] = (byte)(packet.Length & 0xFF);
        packet[3] = CancelingHandlerKey;

        await connection.RaisePacketReceivedAsync(new ReadOnlySequence<byte>(packet)).ConfigureAwait(false);

        Assert.That(pool.RentCount, Is.EqualTo(1));
        Assert.That(pool.LastOwner, Is.Not.Null);
        Assert.That(pool.LastOwner!.IsDisposed, Is.True);
        Assert.That(loggerFactory.Entries.Where(e => e.Level == LogLevel.Error), Is.Empty);
        Assert.That(timeline, Is.EqualTo(new[] { "Rent", "Dispose" }));
    }

    /// <summary>
    /// Verifies that when <see cref="LogLevel.Error"/> is disabled, handler exceptions do not log
    /// and still dispose the rented pool owner.
    /// </summary>
    [Test]
    public async Task ErrorLoggingDisabledSkipsLoggingAndDisposesPoolOwnerAsync()
    {
        var timeline = new List<string>();
        using var pool = new TrackingMemoryPool(timeline);
        var loggerFactory = new RecordingLoggerFactory(LogLevel.None, () => pool.LastOwner?.IsDisposed ?? false, timeline);
        var (player, connection) = CreateRemotePlayer(loggerFactory, pool);
        await using var _ = player.ConfigureAwait(false);

        var packet = new byte[300];
        packet[0] = 0xC2;
        packet[1] = (byte)(packet.Length >> 8);
        packet[2] = (byte)(packet.Length & 0xFF);
        packet[3] = ThrowingHandlerKey;

        await connection.RaisePacketReceivedAsync(new ReadOnlySequence<byte>(packet)).ConfigureAwait(false);

        Assert.That(pool.RentCount, Is.EqualTo(1));
        Assert.That(pool.LastOwner!.IsDisposed, Is.True);
        Assert.That(loggerFactory.Entries, Is.Empty);
        Assert.That(timeline, Is.EqualTo(new[] { "Rent", "Dispose" }));
    }

    private static (RemotePlayer Player, TestConnection Connection) CreateRemotePlayer(
        ILoggerFactory loggerFactory,
        MemoryPool<byte> packetMemoryPool)
    {
        var connection = new TestConnection();
        var plugInManager = new PlugInManager(null, loggerFactory, null, null);
        plugInManager.RegisterPlugIn<IPacketHandlerPlugIn, ThrowingPacketHandler>();
        plugInManager.RegisterPlugIn<IPacketHandlerPlugIn, CancelingPacketHandler>();
        plugInManager.RegisterPlugIn<IPacketHandlerPlugIn, CapturingPacketHandler>();

        var gameContext = new Mock<IGameServerContext>();
        gameContext.Setup(c => c.PersistenceContextProvider)
            .Returns(new InMemoryPersistenceContextProvider());
        gameContext.Setup(c => c.Configuration).Returns(new GameConfiguration());
        gameContext.Setup(c => c.PlugInManager).Returns(plugInManager);
        gameContext.Setup(c => c.LoggerFactory).Returns(loggerFactory);

        var player = new RemotePlayer(gameContext.Object, connection, new ClientVersion(6, 3, ClientLanguage.Invariant))
        {
            PacketMemoryPool = packetMemoryPool,
        };
        return (player, connection);
    }

    [Guid("7F1B5164-9D08-4B18-A0A1-29F0E339A001")]
    [MinimumClient(6, 3, ClientLanguage.Invariant)]
    private sealed class ThrowingPacketHandler : IPacketHandlerPlugIn
    {
        public byte Key => ThrowingHandlerKey;

        public bool IsEncryptionExpected => false;

        public ValueTask HandlePacketAsync(Player player, Memory<byte> packet)
        {
            throw new InvalidOperationException("Simulated packet handler failure.");
        }
    }

    [Guid("7F1B5164-9D08-4B18-A0A1-29F0E339A002")]
    [MinimumClient(6, 3, ClientLanguage.Invariant)]
    private sealed class CancelingPacketHandler : IPacketHandlerPlugIn
    {
        public byte Key => CancelingHandlerKey;

        public bool IsEncryptionExpected => false;

        public ValueTask HandlePacketAsync(Player player, Memory<byte> packet)
        {
            throw new OperationCanceledException("Simulated disconnect cancellation.");
        }
    }

    [Guid("7F1B5164-9D08-4B18-A0A1-29F0E339A003")]
    [MinimumClient(6, 3, ClientLanguage.Invariant)]
    private sealed class CapturingPacketHandler : IPacketHandlerPlugIn
    {
        private static readonly ConditionalWeakTable<Player, List<byte[]>> CapturedPackets = new();

        public byte Key => CapturingHandlerKey;

        public bool IsEncryptionExpected => false;

        public static List<byte[]> GetCaptured(Player player)
        {
            return CapturedPackets.TryGetValue(player, out var list) ? list : new List<byte[]>();
        }

        public ValueTask HandlePacketAsync(Player player, Memory<byte> packet)
        {
            var list = CapturedPackets.GetOrCreateValue(player);
            list.Add(packet.ToArray());
            return ValueTask.CompletedTask;
        }
    }

    private sealed class TestConnection : IConnection
    {
        private readonly MemoryStream _outputStream = new();

        public TestConnection()
        {
            this.Output = PipeWriter.Create(this._outputStream, new StreamPipeWriterOptions(leaveOpen: true));
            this.OutputLock = new AsyncLock();
        }

        public event AsyncEventHandler<ReadOnlySequence<byte>>? PacketReceived;

        public event AsyncEventHandler? Disconnected;

        public Guid Id { get; } = Guid.NewGuid();

        public bool Connected { get; private set; } = true;

        public EndPoint? EndPoint => null;

        public EndPoint? LocalEndPoint => null;

        public PipeWriter Output { get; }

        public AsyncLock OutputLock { get; }

        public ValueTask RaisePacketReceivedAsync(ReadOnlySequence<byte> sequence)
        {
            return this.PacketReceived?.Invoke(sequence) ?? ValueTask.CompletedTask;
        }

        public Task BeginReceiveAsync() => Task.CompletedTask;

        public ValueTask DisconnectAsync()
        {
            this.Connected = false;
            return this.Disconnected?.Invoke() ?? ValueTask.CompletedTask;
        }

        public void AddCaptureSink(IPacketCaptureSink sink)
        {
        }

        public void RemoveCaptureSink(IPacketCaptureSink sink)
        {
        }

        public void Dispose()
        {
            this.Connected = false;
            this._outputStream.Dispose();
        }
    }

    private sealed class TrackingMemoryPool : MemoryPool<byte>
    {
        private readonly List<string> _timeline;

        public TrackingMemoryPool(List<string> timeline)
        {
            this._timeline = timeline;
        }

        public override int MaxBufferSize => int.MaxValue;

        public int RentCount { get; private set; }

        public TrackingMemoryOwner? LastOwner { get; private set; }

        public override IMemoryOwner<byte> Rent(int minBufferSize = -1)
        {
            this.RentCount++;
            this._timeline.Add("Rent");
            var owner = new TrackingMemoryOwner(Math.Max(minBufferSize, 1), this._timeline);
            this.LastOwner = owner;
            return owner;
        }

        protected override void Dispose(bool disposing)
        {
        }
    }

    private sealed class TrackingMemoryOwner : IMemoryOwner<byte>
    {
        private readonly byte[] _buffer;
        private readonly List<string> _timeline;

        public TrackingMemoryOwner(int size, List<string> timeline)
        {
            this._buffer = new byte[size];
            this._timeline = timeline;
        }

        public bool IsDisposed { get; private set; }

        public Memory<byte> Memory => this._buffer;

        public void Dispose()
        {
            if (this.IsDisposed)
            {
                return;
            }

            this.IsDisposed = true;
            // Poison returned buffer so any read-after-return immediately corrupts logged output.
            Array.Fill(this._buffer, (byte)0xDD);
            this._timeline.Add("Dispose");
        }
    }

    private sealed record LogEntry(
        LogLevel Level,
        Exception? Exception,
        string Message,
        bool OwnerDisposedAtLogTime);

    private sealed class RecordingLoggerFactory : ILoggerFactory
    {
        private readonly LogLevel _minLevel;
        private readonly Func<bool> _isOwnerDisposed;
        private readonly List<string> _timeline;

        public RecordingLoggerFactory(LogLevel minLevel, Func<bool> isOwnerDisposed, List<string> timeline)
        {
            this._minLevel = minLevel;
            this._isOwnerDisposed = isOwnerDisposed;
            this._timeline = timeline;
        }

        public List<LogEntry> Entries { get; } = new();

        public void AddProvider(ILoggerProvider provider)
        {
        }

        public ILogger CreateLogger(string categoryName)
        {
            return new RecordingLogger(this._minLevel, this._isOwnerDisposed, this.Entries, this._timeline);
        }

        public void Dispose()
        {
        }
    }

    private sealed class RecordingLogger : ILogger
    {
        private readonly LogLevel _minLevel;
        private readonly Func<bool> _isOwnerDisposed;
        private readonly List<LogEntry> _entries;
        private readonly List<string> _timeline;

        public RecordingLogger(
            LogLevel minLevel,
            Func<bool> isOwnerDisposed,
            List<LogEntry> entries,
            List<string> timeline)
        {
            this._minLevel = minLevel;
            this._isOwnerDisposed = isOwnerDisposed;
            this._entries = entries;
            this._timeline = timeline;
        }

        public IDisposable? BeginScope<TState>(TState state)
            where TState : notnull
        {
            return null;
        }

        public bool IsEnabled(LogLevel logLevel)
        {
            return this._minLevel != LogLevel.None && logLevel >= this._minLevel;
        }

        public void Log<TState>(
            LogLevel logLevel,
            EventId eventId,
            TState state,
            Exception? exception,
            Func<TState, Exception?, string> formatter)
        {
            if (!this.IsEnabled(logLevel))
            {
                return;
            }

            this._timeline.Add($"Log:{logLevel}");
            this._entries.Add(new LogEntry(logLevel, exception, formatter(state, exception), this._isOwnerDisposed()));
        }
    }
}
