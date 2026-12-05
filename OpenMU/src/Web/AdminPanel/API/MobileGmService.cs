// <copyright file="MobileGmService.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Web.AdminPanel.API;

using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Web.AdminPanel.Auth;

/// <summary>
/// Performs the restricted, online-only operations exposed to the packaged mobile GM application.
/// </summary>
public sealed class MobileGmService
{
    // Remembered idempotency keys are evicted once they have been completed for
    // this long, so long-lived servers cannot fill the cache permanently.
    private static readonly TimeSpan CompletedOperationRetention = TimeSpan.FromHours(24);

    private const int MaximumRememberedGrantOperations = 4096;

    // The MU inventory money field is a signed 32-bit value; the classic cap is 2 billion Zen.
    private const long MaximumMoney = 2_000_000_000L;

    private const int MaximumItemSearchResults = 100;

    private const int MaximumGrantQuantity = 10;

    private const int MaximumAdditionalOptionLevel = 4;

    // Excellent options are addressed by their 1-based Number through a signed
    // 32-bit mask, so only Numbers 1..31 have a corresponding bit.
    private const int FirstExcellentOptionNumber = 1;

    private const int LastExcellentOptionNumber = 31;

    private const string TemporaryLedgerSuffix = ".tmp";

    private const string CorruptLedgerSuffixPrefix = ".corrupt-";

    private const string LedgerFullMessage = "幂等请求记录已满，请重启本地服务器后重试。";

    private const string LedgerFileEnvironmentVariable = "OPENMU_MOBILE_GM_LEDGER_FILE";

    private static readonly string DefaultOperationLedgerPath = Path.Combine(
        AppContext.BaseDirectory,
        "Data",
        "Keys",
        "mobile-gm-operations.json");

    private readonly IServiceProvider _services;
    private readonly ILogger<MobileGmService> _logger;
    private readonly Dictionary<Guid, GrantOperation> _grantOperations = new();
    private readonly Dictionary<Guid, ZenOperation> _zenOperations = new();
    private readonly object _grantOperationsLock = new();
    private readonly Dictionary<Guid, PersistedOperation> _persistedOperations;
    private readonly string _operationLedgerPath;

    // The item lookup is a pure function of the (immutable) game configuration;
    // caching it keeps repeated searches from regrouping every definition.
    private ItemCache? _itemCache;

    /// <summary>Initializes a new instance of the <see cref="MobileGmService"/> class.</summary>
    /// <param name="services">The application service provider.</param>
    /// <param name="logger">The logger.</param>
    /// <param name="operationLedgerPath">
    /// The path of the durable operation ledger; when <c>null</c>, a default path
    /// below the application base directory is used.
    /// </param>
    public MobileGmService(IServiceProvider services, ILogger<MobileGmService> logger, string? operationLedgerPath = null)
    {
        this._services = services;
        this._logger = logger;
        var configuredLedgerPath = Environment.GetEnvironmentVariable(LedgerFileEnvironmentVariable);
        this._operationLedgerPath = operationLedgerPath
            ?? (!string.IsNullOrWhiteSpace(configuredLedgerPath) ? Path.GetFullPath(configuredLedgerPath) : DefaultOperationLedgerPath);
        this._persistedOperations = LoadOperationLedger(this._operationLedgerPath, this._logger);
    }

    /// <summary>Gets the local account and its currently selected online characters.</summary>
    /// <returns>The mobile status response.</returns>
    public async ValueTask<MobileGmStatusResponse> GetStatusAsync()
    {
        var accountName = this.GetAccountName();
        var servers = this.GetServers();
        var serverReady = servers.Any(server => server.ServerState == ServerState.Started);
        var characters = new Dictionary<Guid, MobileGmCharacter>();
        if (accountName.Length > 0)
        {
            foreach (var context in GetStartedContexts(servers))
            {
                foreach (var player in await context.GetPlayersAsync().ConfigureAwait(false))
                {
                    if (IsAccountPlayer(player, accountName) && player.SelectedCharacter is { } character)
                    {
                        characters[character.Id] = new MobileGmCharacter(character.Id, character.Name, player.Level, player.Money);
                    }
                }
            }
        }

        return new MobileGmStatusResponse(accountName, serverReady, characters.Values.OrderBy(character => character.Name).ToArray());
    }

    /// <summary>Searches safe item definitions of the running game configuration.</summary>
    /// <param name="query">The optional name or group/number query.</param>
    /// <returns>The item search response, limited to <see cref="MaximumItemSearchResults"/> entries.</returns>
    public MobileGmItemsResponse SearchItems(string? query)
    {
        var normalizedQuery = query?.Trim() ?? string.Empty;
        var items = GetCachedItems(GetStartedContexts(this.GetServers()));
        var matches = items
            .Where(item => normalizedQuery.Length == 0
                           || item.Name.Contains(normalizedQuery, StringComparison.OrdinalIgnoreCase)
                           || $"{item.Group}:{item.Number}".Contains(normalizedQuery, StringComparison.OrdinalIgnoreCase))
            .OrderBy(item => item.Group)
            .ThenBy(item => item.Number)
            .Take(MaximumItemSearchResults)
            .ToArray();
        return new MobileGmItemsResponse(matches);
    }

    /// <summary>Grants an item to an eligible online character, idempotently per request identifier.</summary>
    /// <param name="request">The grant request.</param>
    /// <returns>The result.</returns>
    public Task<MobileGmGrantResponse> GrantItemAsync(MobileGmGrantRequest request)
    {
        var validationError = ValidateRequest(request, out var requestId, out var characterId);
        if (validationError is not null)
        {
            return Task.FromResult(new MobileGmGrantResponse(false, validationError));
        }

        lock (this._grantOperationsLock)
        {
            var replayed = this.FindReplayedOperation(this._grantOperations, requestId, request);
            if (replayed is not null)
            {
                return replayed;
            }

            if (!this.TryEvictCompletedOperations())
            {
                return Task.FromResult(new MobileGmGrantResponse(false, LedgerFullMessage));
            }

            var fingerprint = ComputeRequestFingerprint(request);
            var task = Task.Run(async () =>
            {
                var result = await this.GrantItemCoreAsync(request, characterId).ConfigureAwait(false);
                return this.PersistOperation(requestId, result, fingerprint)
                    ? result
                    : BuildLedgerWriteFailureResponse(result);
            });
            var operation = new GrantOperation(request, task);
            this._grantOperations[requestId] = operation;
            this.MarkCompletion(operation);
            return operation.Task;
        }
    }

    /// <summary>Adds Zen (money) to an eligible online character, idempotently per request identifier.</summary>
    /// <param name="request">The Zen grant request.</param>
    /// <returns>The result.</returns>
    public Task<MobileGmGrantResponse> GrantZenAsync(MobileGmZenRequest request)
    {
        var validationError = ValidateZenRequest(request, out var requestId, out var characterId, out var amount);
        if (validationError is not null)
        {
            return Task.FromResult(new MobileGmGrantResponse(false, validationError));
        }

        lock (this._grantOperationsLock)
        {
            var replayed = this.FindReplayedOperation(this._zenOperations, requestId, request);
            if (replayed is not null)
            {
                return replayed;
            }

            if (!this.TryEvictCompletedOperations())
            {
                return Task.FromResult(new MobileGmGrantResponse(false, LedgerFullMessage));
            }

            var fingerprint = ComputeRequestFingerprint(request);
            var task = Task.Run(async () =>
            {
                var result = await this.GrantZenCoreAsync(characterId, amount).ConfigureAwait(false);
                return this.PersistOperation(requestId, result, fingerprint)
                    ? result
                    : BuildLedgerWriteFailureResponse(result);
            });
            var operation = new ZenOperation(request, task);
            this._zenOperations[requestId] = operation;
            this.MarkCompletion(operation);
            return operation.Task;
        }
    }

    /// <summary>Validates the pure, context-independent portion of a grant request.</summary>
    /// <param name="request">The request.</param>
    /// <param name="requestId">The parsed request identifier.</param>
    /// <param name="characterId">The parsed character identifier.</param>
    /// <returns>An error message, or <c>null</c> when valid.</returns>
    internal static string? ValidateRequest(MobileGmGrantRequest? request, out Guid requestId, out Guid characterId)
    {
        requestId = Guid.Empty;
        characterId = Guid.Empty;
        if (request is null)
        {
            return "请求内容不能为空。";
        }

        if (!Guid.TryParse(request.RequestId, out requestId) || requestId == Guid.Empty)
        {
            return "requestId 必须是非空 UUID。";
        }

        if (!Guid.TryParse(request.CharacterId, out characterId) || characterId == Guid.Empty)
        {
            return "characterId 必须是非空 UUID。";
        }

        if (request.Group is < 0 or > byte.MaxValue || request.Number is < 0 or > short.MaxValue)
        {
            return "物品编号无效。";
        }

        if (request.Level is < 0 or > byte.MaxValue)
        {
            return "物品等级无效。";
        }

        if (request.AdditionalOptionLevel is < 0 or > MaximumAdditionalOptionLevel)
        {
            return $"追加选项等级必须在 0 到 {MaximumAdditionalOptionLevel} 之间。";
        }

        if (request.ExcellentMask < 0)
        {
            return "卓越属性掩码无效。";
        }

        return request.Quantity is < 1 or > MaximumGrantQuantity
            ? $"发放数量必须在 1 到 {MaximumGrantQuantity} 之间。"
            : null;
    }

    /// <summary>Validates the pure, context-independent portion of a Zen grant request.</summary>
    /// <param name="request">The request.</param>
    /// <param name="requestId">The parsed request identifier.</param>
    /// <param name="characterId">The parsed character identifier.</param>
    /// <param name="amount">The validated positive Zen amount.</param>
    /// <returns>An error message, or <c>null</c> when valid.</returns>
    internal static string? ValidateZenRequest(MobileGmZenRequest? request, out Guid requestId, out Guid characterId, out long amount)
    {
        requestId = Guid.Empty;
        characterId = Guid.Empty;
        amount = 0;
        if (request is null)
        {
            return "请求内容不能为空。";
        }

        if (!Guid.TryParse(request.RequestId, out requestId) || requestId == Guid.Empty)
        {
            return "requestId 必须是非空 UUID。";
        }

        if (!Guid.TryParse(request.CharacterId, out characterId) || characterId == Guid.Empty)
        {
            return "characterId 必须是非空 UUID。";
        }

        if (request.Amount is <= 0 or > MaximumMoney)
        {
            return $"金币数量必须在 1 到 {MaximumMoney:N0} 之间。";
        }

        amount = request.Amount;
        return null;
    }

    // Returns the replay response for a requestId that is already known: the
    // in-memory task when the same request comes back, an immediate rejection
    // when the id was claimed by another request, or the result recorded in the
    // durable ledger. Returns null for unknown ids. The caller must hold the lock.
    private Task<MobileGmGrantResponse>? FindReplayedOperation<T>(
        Dictionary<Guid, T> operations,
        Guid requestId,
        object request)
        where T : RememberedOperation
    {
        if (operations.TryGetValue(requestId, out var existing))
        {
            return existing.RequestEquals(request)
                ? existing.Task
                : Task.FromResult(new MobileGmGrantResponse(false, "requestId 已被其他请求使用。"));
        }

        if (this._persistedOperations.TryGetValue(requestId, out var persisted))
        {
            if (!string.IsNullOrEmpty(persisted.RequestFingerprint)
                && !string.Equals(persisted.RequestFingerprint, ComputeRequestFingerprint(request), StringComparison.Ordinal))
            {
                return Task.FromResult(new MobileGmGrantResponse(false, "requestId 已被其他请求使用。"));
            }

            return Task.FromResult(new MobileGmGrantResponse(persisted.Success, persisted.Message));
        }

        return null;
    }

    // XC-11: builds the response for an operation that executed in-game but
    // could not be recorded durably, telling the caller plainly not to replay
    // the requestId (same-process replays remain blocked by the in-memory ledger).
    private static MobileGmGrantResponse BuildLedgerWriteFailureResponse(MobileGmGrantResponse original) =>
        new(false, $"操作已执行，但幂等记录无法写入磁盘，服务器重启前请勿重试该 requestId。原始结果：{original.Message}");

    // Drops finished operations that outlived their retention window so the
    // dictionaries cannot fill up and lock out every future grant. The caller
    // must hold the lock; nothing here awaits.
    private bool TryEvictCompletedOperations()
    {
        if (this._grantOperations.Count + this._zenOperations.Count < MaximumRememberedGrantOperations)
        {
            return true;
        }

        var now = DateTimeOffset.UtcNow;
        PruneCompleted(this._grantOperations, now);
        PruneCompleted(this._zenOperations, now);
        return this._grantOperations.Count + this._zenOperations.Count < MaximumRememberedGrantOperations;
    }

    private static void PruneCompleted<T>(Dictionary<Guid, T> operations, DateTimeOffset now)
        where T : RememberedOperation
    {
        if (operations.Count == 0)
        {
            return;
        }

        List<Guid>? expired = null;
        foreach (var pair in operations)
        {
            if (pair.Value.CompletedAt is { } completedAt && now - completedAt > CompletedOperationRetention)
            {
                (expired ??= new List<Guid>()).Add(pair.Key);
            }
        }

        if (expired is null)
        {
            return;
        }

        foreach (var requestId in expired)
        {
            operations.Remove(requestId);
        }
    }

    // Stamps the completion time of a remembered operation so it becomes
    // evictable after the retention window. Continuation, never awaited here.
    private void MarkCompletion(RememberedOperation operation)
    {
        _ = operation.Task.ContinueWith(
            _ =>
            {
                lock (this._grantOperationsLock)
                {
                    operation.CompletedAt = DateTimeOffset.UtcNow;
                }
            },
            CancellationToken.None,
            TaskContinuationOptions.ExecuteSynchronously,
            TaskScheduler.Default);
    }

    private MobileGmItem[] GetCachedItems(IEnumerable<IGameContext> contexts)
    {
        var materialized = contexts as IGameContext[] ?? contexts.ToArray();

        // Only the common single-context case is cached: with several started
        // servers the merged set is not attributable to one configuration.
        if (materialized.Length == 1
            && this._itemCache is { } cache
            && ReferenceEquals(cache.Configuration, materialized[0].Configuration))
        {
            return cache.Items;
        }

        var items = materialized
            .SelectMany(context => context.Configuration.Items)
            .Where(definition => !definition.IsQuestItem && !definition.IsBoundToCharacter)
            .GroupBy(definition => (definition.Group, definition.Number))
            .Select(group => group.First())
            .Select(CreateItemSummary)
            .ToArray();

        if (materialized.Length == 1)
        {
            this._itemCache = new ItemCache(materialized[0].Configuration, items);
        }

        return items;
    }

    private static bool IsAccountPlayer(Player player, string accountName) =>
        player.IsConnected
        && player.Account is { } account
        && string.Equals(account.LoginName, accountName, StringComparison.OrdinalIgnoreCase);

    private static bool CanGrantToPlayer(Player player, string accountName, Guid characterId) =>
        IsAccountPlayer(player, accountName)
        && player.SelectedCharacter is { } character
        && character.Id == characterId
        && player.Inventory is not null
        && player.PlayerState.CurrentState == PlayerState.EnteredWorld;

    private static IEnumerable<IGameContext> GetStartedContexts(IEnumerable<IGameServer> servers) =>
        servers
            .Where(server => server.ServerState == ServerState.Started)
            .OfType<IGameServerContextProvider>()
            .Select(provider => provider.Context);

    private static MobileGmItem CreateItemSummary(ItemDefinition definition)
    {
        var excellentNumbers = OptionsOfType(definition, ItemOptionTypes.Excellent)
            .Select(option => option.Number)
            .Where(number => number is >= FirstExcellentOptionNumber and <= LastExcellentOptionNumber)
            .Distinct()
            .OrderBy(number => number)
            .ToArray();
        return new(
            definition.Group,
            definition.Number,
            definition.Name.ToString() ?? string.Empty,
            definition.MaximumItemLevel,
            CanHaveSkill(definition),
            CanHaveLuck(definition),
            CanHaveAdditionalOption(definition),
            excellentNumbers.Length,
            excellentNumbers);
    }

    private static bool CanHaveSkill(ItemDefinition definition) =>
        definition.ItemSlot is not null && definition.Skill is not null && definition.QualifiedCharacters.Any();

    private static IEnumerable<IncreasableItemOption> OptionsOfType(ItemDefinition definition, ItemOptionType optionType) =>
        definition.PossibleItemOptions
            .SelectMany(optionDefinition => optionDefinition.PossibleOptions)
            .Where(option => option.OptionType == optionType);

    private static bool CanHaveLuck(ItemDefinition definition) =>
        OptionsOfType(definition, ItemOptionTypes.Luck).Any();

    private static bool CanHaveAdditionalOption(ItemDefinition definition) =>
        OptionsOfType(definition, ItemOptionTypes.Option).Any();

    /// <summary>Checks that every requested bit names an available excellent option.</summary>
    /// <param name="mask">The requested option mask.</param>
    /// <param name="options">The definition's available excellent options.</param>
    /// <returns>Whether all requested options exist.</returns>
    internal static bool HasValidExcellentOptions(int mask, IEnumerable<IncreasableItemOption> options)
    {
        if (mask < 0)
        {
            return false;
        }

        var allowedMask = 0;
        foreach (var option in options)
        {
            // The request uses a nonnegative signed 32-bit mask. Invalid option
            // numbers must not wrap around C#'s masked shift count.
            if (option.Number is >= FirstExcellentOptionNumber and <= LastExcellentOptionNumber)
            {
                allowedMask |= 1 << (option.Number - FirstExcellentOptionNumber);
            }
        }

        return (mask & ~allowedMask) == 0;
    }

    private static bool IsExcellentOptionRequested(IncreasableItemOption option, int mask) =>
        ((1 << (option.Number - FirstExcellentOptionNumber)) & mask) > 0;

    private static void AddOptionLink(Player player, Item item, IncreasableItemOption option, int level)
    {
        var link = player.PersistenceContext.CreateNew<ItemOptionLink>();
        link.ItemOption = option;
        link.Level = level;
        item.ItemOptions.Add(link);
    }

    private static void ApplyItemOptions(
        Player player,
        Item item,
        ItemDefinition definition,
        MobileGmGrantRequest request,
        IReadOnlyList<IncreasableItemOption> excellentOptions)
    {
        if (request.HasLuck)
        {
            var luckOption = OptionsOfType(definition, ItemOptionTypes.Luck).FirstOrDefault();
            if (luckOption is not null)
            {
                AddOptionLink(player, item, luckOption, 0);
            }
        }

        if (request.AdditionalOptionLevel > 0)
        {
            var additionalOption = OptionsOfType(definition, ItemOptionTypes.Option).FirstOrDefault();
            if (additionalOption is not null)
            {
                AddOptionLink(player, item, additionalOption, request.AdditionalOptionLevel);
            }
        }

        foreach (var excellentOption in excellentOptions)
        {
            if (IsExcellentOptionRequested(excellentOption, request.ExcellentMask))
            {
                AddOptionLink(player, item, excellentOption, 0);
            }
        }

        // Excellent items always carry their skill when the definition supports one.
        if (request.ExcellentMask > 0 && definition.Skill is not null)
        {
            item.HasSkill = true;
        }
    }

    private static async ValueTask RollBackAsync(Player player, IEnumerable<Item> addedItems, Item? unattachedItem = null)
    {
        if (unattachedItem is not null)
        {
            player.PersistenceContext.Detach(unattachedItem);
        }

        foreach (var item in addedItems.Reverse())
        {
            await player.Inventory!.RemoveItemAsync(item).ConfigureAwait(false);
            player.PersistenceContext.Detach(item);
        }
    }

    private bool PersistOperation(Guid requestId, MobileGmGrantResponse result, string requestFingerprint)
    {
        lock (this._grantOperationsLock)
        {
            var now = DateTimeOffset.UtcNow;
            PrunePersistedOperationsLocked(this._persistedOperations, now);

            // Keep the in-memory entry regardless of disk outcome: it protects
            // against same-process replays (XC-11).
            this._persistedOperations[requestId] = new PersistedOperation(result.Success, result.Message, requestFingerprint, now);
            var tempPath = $"{this._operationLedgerPath}.{Guid.NewGuid():N}{TemporaryLedgerSuffix}";
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(this._operationLedgerPath)!);

                // Serialize into a temp file and atomically replace the ledger
                // so a crash mid-write cannot leave a half-written JSON file.
                using (var file = new FileStream(tempPath, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                {
                    JsonSerializer.Serialize(file, this._persistedOperations);
                }

                File.Move(tempPath, this._operationLedgerPath, overwrite: true);
                return true;
            }
            catch (Exception ex)
            {
                try
                {
                    if (File.Exists(tempPath))
                    {
                        File.Delete(tempPath);
                    }
                }
                catch
                {
                    // Best-effort cleanup of failed temp ledger file.
                }

                // XC-11: this is a data-integrity event, not a warning: after a
                // process restart the missing entry would let the same requestId
                // be replayed and grant twice. The in-memory entry still covers
                // replays until then.
                this._logger.LogError(
                    ex,
                    "Could not persist the mobile GM operation ledger for request {RequestId}; idempotency protection is lost after a server restart.",
                    requestId);
                return false;
            }
        }
    }

    private static string ComputeRequestFingerprint(object request)
    {
        var canonical = request switch
        {
            MobileGmGrantRequest g => $"item|{Guid.Parse(g.RequestId!):D}|{Guid.Parse(g.CharacterId!):D}|{g.Group}|{g.Number}|{g.Level}|{g.Quantity}|{g.HasSkill}|{g.HasLuck}|{g.AdditionalOptionLevel}|{g.ExcellentMask}",
            MobileGmZenRequest z => $"zen|{Guid.Parse(z.RequestId!):D}|{Guid.Parse(z.CharacterId!):D}|{z.Amount}",
            _ => JsonSerializer.Serialize(request),
        };
        return Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(canonical)));
    }

    private static void PrunePersistedOperationsLocked(Dictionary<Guid, PersistedOperation> operations, DateTimeOffset now)
    {
        if (operations.Count == 0)
        {
            return;
        }

        List<Guid>? expired = null;
        foreach (var (key, entry) in operations)
        {
            if (entry.CompletedAt is { } completedAt && now - completedAt > CompletedOperationRetention)
            {
                (expired ??= new List<Guid>()).Add(key);
            }
        }

        if (expired is not null)
        {
            foreach (var key in expired)
            {
                operations.Remove(key);
            }
        }

        while (operations.Count >= MaximumRememberedGrantOperations)
        {
            Guid? oldestKey = null;
            var oldestTime = DateTimeOffset.MaxValue;
            foreach (var (key, entry) in operations)
            {
                var completed = entry.CompletedAt ?? DateTimeOffset.MinValue;
                if (completed < oldestTime)
                {
                    oldestTime = completed;
                    oldestKey = key;
                }
            }

            if (oldestKey is null)
            {
                break;
            }

            operations.Remove(oldestKey.Value);
        }
    }

    private static Dictionary<Guid, PersistedOperation> LoadOperationLedger(string ledgerPath, ILogger logger)
    {
        try
        {
            if (!File.Exists(ledgerPath))
            {
                return new Dictionary<Guid, PersistedOperation>();
            }

            using var file = File.OpenRead(ledgerPath);
            var loaded = JsonSerializer.Deserialize<Dictionary<Guid, PersistedOperation>>(file)
                         ?? new Dictionary<Guid, PersistedOperation>();
            PrunePersistedOperationsLocked(loaded, DateTimeOffset.UtcNow);
            return loaded;
        }
        catch (Exception ex)
        {
            // XC-11: silently returning an empty table would void all recorded
            // idempotency keys. Back the corrupt file up (so it can be
            // inspected), then rebuild with an alert rather than pretending it
            // was never there.
            try
            {
                var backupPath = $"{ledgerPath}{CorruptLedgerSuffixPrefix}{DateTime.UtcNow:yyyyMMddHHmmssfff}";
                File.Move(ledgerPath, backupPath);
                logger.LogError(
                    ex,
                    "The mobile GM operation ledger at {LedgerPath} was corrupt; it was backed up to {BackupPath} and the ledger was rebuilt empty. Idempotency history before the failure is lost.",
                    ledgerPath,
                    backupPath);
            }
            catch (Exception backupException)
            {
                logger.LogError(
                    backupException,
                    "The mobile GM operation ledger at {LedgerPath} was corrupt and backing it up also failed.",
                    ledgerPath);
            }

            return new Dictionary<Guid, PersistedOperation>();
        }
    }

    private sealed record PersistedOperation(
        bool Success,
        string Message,
        string? RequestFingerprint = null,
        DateTimeOffset? CompletedAt = null);

    private string GetAccountName() =>
        Environment.GetEnvironmentVariable(MobileGmAuthenticationDefaults.AccountNameEnvironmentVariable) ?? string.Empty;

    private IGameServer[] GetServers() =>
        this._services.GetService<IDictionary<int, IGameServer>>()?.Values.ToArray() ?? [];

    private async Task<MobileGmGrantResponse> GrantItemCoreAsync(MobileGmGrantRequest request, Guid characterId)
    {
        var accountName = this.GetAccountName();
        if (accountName.Length == 0)
        {
            return new MobileGmGrantResponse(false, "本地游戏账号尚未配置。");
        }

        var player = await this.FindPlayerAsync(accountName, characterId).ConfigureAwait(false);
        if (player is null)
        {
            return new MobileGmGrantResponse(false, "角色当前不在线。");
        }

        return await player.RunPersistenceExclusiveAsync(async () =>
        {
            if (!CanGrantToPlayer(player, accountName, characterId))
            {
                return new MobileGmGrantResponse(false, "角色当前状态无法接收物品，请进入游戏世界后重试。");
            }

            var definition = player.GameContext.Configuration.Items.FirstOrDefault(
                item => item.Group == request.Group && item.Number == request.Number);
            if (definition is null)
            {
                return new MobileGmGrantResponse(false, "未找到该物品。");
            }

            if (definition.IsQuestItem || definition.IsBoundToCharacter)
            {
                return new MobileGmGrantResponse(false, "任务物品或角色绑定物品不能通过手机 GM 发放。");
            }

            if (request.Level > definition.MaximumItemLevel)
            {
                return new MobileGmGrantResponse(false, $"该物品最高只能设置为 +{definition.MaximumItemLevel}。");
            }

            if (request.HasSkill && !CanHaveSkill(definition))
            {
                return new MobileGmGrantResponse(false, "该物品不能附带技能。");
            }

            if (request.HasLuck && !CanHaveLuck(definition))
            {
                return new MobileGmGrantResponse(false, "该物品不能附带幸运属性。");
            }

            if (request.AdditionalOptionLevel > 0 && !CanHaveAdditionalOption(definition))
            {
                return new MobileGmGrantResponse(false, "该物品不能追加属性。");
            }

            var excellentOptions = OptionsOfType(definition, ItemOptionTypes.Excellent).ToList();
            if (request.ExcellentMask > 0)
            {
                if (excellentOptions.Count == 0)
                {
                    return new MobileGmGrantResponse(false, "该物品没有卓越属性。");
                }

                if (!HasValidExcellentOptions(request.ExcellentMask, excellentOptions))
                {
                    return new MobileGmGrantResponse(false, "所选卓越属性超出该物品可用范围。");
                }
            }

            if (definition.StorageLimitPerCharacter > 0
                && player.Inventory!.Items.Count(item => item.Definition == definition)
                    + request.Quantity > definition.StorageLimitPerCharacter)
            {
                return new MobileGmGrantResponse(false, $"该物品每个角色最多持有 {definition.StorageLimitPerCharacter} 件。");
            }

            var addedItems = new List<Item>(request.Quantity);
            try
            {
                for (var index = 0; index < request.Quantity; index++)
                {
                    var item = player.PersistenceContext.CreateNew<Item>();
                    item.Definition = definition;
                    item.Level = (byte)request.Level;
                    item.Durability = item.GetMaximumDurabilityOfOnePiece();
                    item.HasSkill = request.HasSkill;
                    ApplyItemOptions(player, item, definition, request, excellentOptions);
                    if (!await player.Inventory!.AddItemAsync(item).ConfigureAwait(false))
                    {
                        await RollBackAsync(player, addedItems, item).ConfigureAwait(false);
                        return new MobileGmGrantResponse(false, "背包空间不足，未发放任何物品。");
                    }

                    addedItems.Add(item);
                }

                if (!await player.SaveProgressAsync().ConfigureAwait(false))
                {
                    await RollBackAsync(player, addedItems).ConfigureAwait(false);
                    return new MobileGmGrantResponse(false, "保存角色进度失败，未发放任何物品。");
                }
            }
            catch (Exception exception)
            {
                this._logger.LogError(exception, "Mobile GM item grant failed before commit for character {CharacterId}.", characterId);
                await RollBackAsync(player, addedItems).ConfigureAwait(false);
                return new MobileGmGrantResponse(false, "发放失败，未发放任何物品。");
            }

            foreach (var item in addedItems)
            {
                try
                {
                    await player.InvokeViewPlugInAsync<IItemAppearPlugIn>(plugIn => plugIn.ItemAppearAsync(item)).ConfigureAwait(false);
                }
                catch (Exception exception)
                {
                    this._logger.LogWarning(
                        exception,
                        "The client could not be notified about mobile GM item {ItemGroup}:{ItemNumber} in slot {ItemSlot}.",
                        item.Definition?.Group,
                        item.Definition?.Number,
                        item.ItemSlot);
                }
            }

            return new MobileGmGrantResponse(true, $"已向 {player.SelectedCharacter!.Name} 发放 {request.Quantity} 件物品。");
        }).ConfigureAwait(false);
    }

    private async Task<MobileGmGrantResponse> GrantZenCoreAsync(Guid characterId, long amount)
    {
        var accountName = this.GetAccountName();
        if (accountName.Length == 0)
        {
            return new MobileGmGrantResponse(false, "本地游戏账号尚未配置。");
        }

        var player = await this.FindPlayerAsync(accountName, characterId).ConfigureAwait(false);
        if (player is null)
        {
            return new MobileGmGrantResponse(false, "角色当前不在线。");
        }

        return await player.RunPersistenceExclusiveAsync(async () =>
        {
            if (player.SelectedCharacter?.Inventory is null
                || player.PlayerState.CurrentState != PlayerState.EnteredWorld)
            {
                return new MobileGmGrantResponse(false, "角色当前状态无法接收金币，请进入游戏世界后重试。");
            }

            var currentMoney = player.Money;
            var target = Math.Min(MaximumMoney, currentMoney + amount);
            var added = target - currentMoney;
            if (added <= 0)
            {
                return new MobileGmGrantResponse(false, "角色金币已达上限，无法继续增加。");
            }

            try
            {
                player.Money = (int)target;
                if (!await player.SaveProgressAsync().ConfigureAwait(false))
                {
                    player.Money = currentMoney;
                    return new MobileGmGrantResponse(false, "保存角色进度失败，未发放金币。");
                }
            }
            catch (Exception exception)
            {
                this._logger.LogError(exception, "Mobile GM Zen grant failed before commit for character {CharacterId}.", characterId);
                try
                {
                    player.Money = currentMoney;
                }
                catch (Exception rollbackException)
                {
                    this._logger.LogWarning(rollbackException, "Could not roll back Zen for character {CharacterId}.", characterId);
                }

                return new MobileGmGrantResponse(false, "发放失败，未发放金币。");
            }

            return new MobileGmGrantResponse(
                true,
                $"已向 {player.SelectedCharacter!.Name} 发放 {added:N0} 金币，当前余额 {target:N0}。");
        }).ConfigureAwait(false);
    }

    private async ValueTask<Player?> FindPlayerAsync(string accountName, Guid characterId)
    {
        foreach (var context in GetStartedContexts(this.GetServers()))
        {
            var player = (await context.GetPlayersAsync().ConfigureAwait(false)).FirstOrDefault(
                candidate => IsAccountPlayer(candidate, accountName) && candidate.SelectedCharacter?.Id == characterId);
            if (player is not null)
            {
                return player;
            }
        }

        return null;
    }

    private abstract class RememberedOperation
    {
        protected RememberedOperation(Task<MobileGmGrantResponse> task)
        {
            this.Task = task;
        }

        public Task<MobileGmGrantResponse> Task { get; }

        /// <summary>When the remembered operation finished; <c>null</c> while it is still running.</summary>
        public DateTimeOffset? CompletedAt { get; set; }

        /// <summary>Determines whether this entry belongs to the supplied request.</summary>
        /// <param name="request">The request to compare against.</param>
        /// <returns><c>true</c> when it is the same request; otherwise, <c>false</c>.</returns>
        public abstract bool RequestEquals(object request);
    }

    private sealed class GrantOperation : RememberedOperation
    {
        public GrantOperation(MobileGmGrantRequest request, Task<MobileGmGrantResponse> task)
            : base(task)
        {
            this.Request = request;
        }

        public MobileGmGrantRequest Request { get; }

        /// <inheritdoc />
        public override bool RequestEquals(object request) =>
            request is MobileGmGrantRequest other && this.Request == other;
    }

    private sealed class ZenOperation : RememberedOperation
    {
        public ZenOperation(MobileGmZenRequest request, Task<MobileGmGrantResponse> task)
            : base(task)
        {
            this.Request = request;
        }

        public MobileGmZenRequest Request { get; }

        /// <inheritdoc />
        public override bool RequestEquals(object request) =>
            request is MobileGmZenRequest other && this.Request == other;
    }

    private sealed record ItemCache(object Configuration, MobileGmItem[] Items);
}
