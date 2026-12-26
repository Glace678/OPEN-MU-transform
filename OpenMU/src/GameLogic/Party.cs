// <copyright file="Party.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Diagnostics.Metrics;
using System.Threading;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Party;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

/// <summary>
/// A group of players who share chat, health visibility, and experience distribution.
/// </summary>
public sealed partial class Party : AsyncDisposable
{
    /// <summary>
    /// The default duration an offline party member slot is kept before expiry.
    /// </summary>
    public static readonly TimeSpan DefaultOfflineMemberTimeout = TimeSpan.FromMinutes(10);

    private static readonly Meter Meter = new(MeterName);
    private static readonly Counter<int> PartyCount = Meter.CreateCounter<int>("PartyCount");

    private readonly ILogger<Party> _logger;
    private readonly IPartyManager _partyManager;
    private readonly TimeProvider _timeProvider;
    private readonly byte _maxPartySize;

    private readonly object _writeLock = new();
    private readonly AsyncLock _distributionLock = new();
    private readonly List<Player> _distributionList;

    private readonly TimeSpan _healthUpdateInterval = TimeSpan.FromMilliseconds(500);
    private readonly Task? _healthUpdateTask;
    private CancellationTokenSource? _healthUpdateCts;

    private IPartyMember[] _partyMembers = [];
    private bool _disbanding;

    /// <summary>
    /// Initializes a new instance of the <see cref="Party"/> class.
    /// </summary>
    /// <param name="partyManager">The party manager for membership tracking.</param>
    /// <param name="maxPartySize">Maximum size of the party.</param>
    /// <param name="logger">Logger for party events.</param>
    public Party(IPartyManager partyManager, byte maxPartySize, ILogger<Party> logger)
        : this(partyManager, maxPartySize, logger, TimeProvider.System)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="Party"/> class with a specified clock.
    /// </summary>
    /// <param name="partyManager">The manager for membership tracking.</param>
    /// <param name="maxPartySize">The maximum party size.</param>
    /// <param name="logger">The party logger.</param>
    /// <param name="timeProvider">The health timer clock.</param>
    public Party(IPartyManager partyManager, byte maxPartySize, ILogger<Party> logger, TimeProvider timeProvider)
    {
        this._timeProvider = timeProvider;
        this._partyManager = partyManager;
        this._maxPartySize = maxPartySize;
        this._logger = logger;
        this._distributionList = new List<Player>(maxPartySize);

        this._healthUpdateCts = new CancellationTokenSource();
        this._healthUpdateTask = this.HealthUpdateLoopAsync(this._healthUpdateCts.Token);
        PartyCount.Add(1);
    }

    /// <summary>
    /// Gets the party members.
    /// </summary>
    public IReadOnlyList<IPartyMember> PartyList => Volatile.Read(ref this._partyMembers);

    /// <summary>
    /// Gets the maximum party size.
    /// </summary>
    public byte MaxPartySize => this._maxPartySize;

    /// <summary>
    /// Gets the party master.
    /// </summary>
    public IPartyMember? PartyMaster { get; private set; }

    private static string MeterName => typeof(Party).FullName ?? nameof(Party);

    /// <summary>
    /// Sends a chat message to all party members.
    /// </summary>
    /// <param name="message">The message to send.</param>
    /// <param name="senderCharacterName">The name of the sending character.</param>
    public async ValueTask SendChatMessageAsync(string message, string senderCharacterName)
    {
        foreach (var member in this._partyMembers)
        {
            try
            {
                await member.InvokeViewPlugInAsync<IChatViewPlugIn>(
                    p => p.ChatMessageAsync(message, senderCharacterName, ChatMessageType.Party)).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this._logger.LogDebug(ex, "Error sending chat message to {Name}", member.Name);
            }
        }
    }

    /// <inheritdoc/>
    protected override async ValueTask DisposeAsyncCore()
    {
        if (this._healthUpdateCts is { } cts)
        {
            await cts.CancelAsync().ConfigureAwait(false);
        }

        if (this._healthUpdateTask is { } task)
        {
            await task.ConfigureAwait(false);
        }

        IPartyMember[] members;
        lock (this._writeLock)
        {
            members = this._partyMembers;
            Volatile.Write(ref this._partyMembers, []);
        }

        for (byte i = 0; i < members.Length; i++)
        {
            var member = members[i];
            try
            {
                var index = i;
                await member.InvokeViewPlugInAsync<IPartyMemberRemovedPlugIn>(
                    p => p.PartyMemberRemovedAsync(index)).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this._logger.LogDebug(ex, "Error notifying {Name} of party dissolution", member.Name);
            }
            finally
            {
                this.CleanupMember(member);
            }
        }

        PartyCount.Add(-1);
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <inheritdoc/>
    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            this._healthUpdateCts?.Cancel();
            this._healthUpdateCts?.Dispose();
            this._healthUpdateCts = null;
        }

        base.Dispose(disposing);
    }

    private async Task HealthUpdateLoopAsync(CancellationToken cancellationToken)
    {
        using var timer = new PeriodicTimer(this._healthUpdateInterval, this._timeProvider);
        try
        {
            while (await timer.WaitForNextTickAsync(cancellationToken).ConfigureAwait(false))
            {
                try
                {
                    if (await this.EvictExpiredOfflineMembersAsync().ConfigureAwait(false))
                    {
                        _ = this.DisposeFromHealthLoopAsync();
                        return;
                    }

                    foreach (var member in Volatile.Read(ref this._partyMembers))
                    {
                        var plugIn = member.ViewPlugIns.GetPlugIn<IPartyHealthViewPlugIn>();
                        if (plugIn?.IsHealthUpdateNeeded() is true)
                        {
                            await plugIn.UpdatePartyHealthAsync().ConfigureAwait(false);
                        }
                    }
                }
                catch (Exception ex)
                {
                    this._logger.LogError(ex, "Unexpected error during health update");
                }
            }
        }
        catch (OperationCanceledException)
        {
            // Expected during shutdown.
        }
    }

    private Task DisposeFromHealthLoopAsync()
    {
        return Task.Run(async () =>
        {
            try
            {
                await this.DisposeAsync().ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this._logger.LogDebug(ex, "Error disposing expired party.");
            }
        });
    }
}
