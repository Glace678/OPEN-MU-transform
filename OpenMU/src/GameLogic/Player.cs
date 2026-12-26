// <copyright file="Player.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 玩家对象及持久状态的组装与共有接口。
// 入口：Player(IGameContext)。
// 其余 Player.*.cs 按地图、战斗、结算、背包及生命周期分工。
// 字段和带初始化器的属性集中在这里，以保持初始化顺序。

namespace MUnique.OpenMU.GameLogic;

using System;
using System.Globalization;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.GameLogic.Views.Duel;
using MUnique.OpenMU.GameLogic.Views.Guild;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.MuHelper;
using MUnique.OpenMU.GameLogic.Views.Quest;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// The base implementation of a player.
/// </summary>
public partial class Player : AsyncDisposable, IBucketMapObserver, IAttackable, IAttacker, ITrader, IPartyMember,
    IRotatable, IHasBucketInformation, ISupportWalk, IMovable, ILoggerOwner<Player>
{
    private static readonly MagicEffectDefinition GMEffect = new GameMasterMagicEffectDefinition
    {
        InformObservers = true,
        Name = "GM MARK",
        Number = 28,
        StopByDeath = false,
    };

    private static readonly CultureInfo ZhCnCulture = CultureInfo.GetCultureInfo("zh-CN");

    private static readonly Dictionary<string, CultureInfo> CulturesByIsoCode = BuildCulturesByIsoCode();

    private readonly PlayerExperience _experience;

    /// <summary>
    /// Serializes context mutations done by this player's action handlers against the periodic and
    /// disconnect progress saves, which run on an independent timer flow. See
    /// <see cref="RunPersistenceExclusiveAsync{T}"/>.
    /// </summary>
    private readonly PlayerPersistence _persistence;

    private readonly PlayerMovement _movement;

    private readonly PlayerSummon _summon;

    private readonly PlayerMapTransitions _mapTransitions;

    private readonly PlayerStorages _storages;

    private readonly PlayerAppearanceData _appearanceData;

    private readonly ObserverToWorldViewAdapter _observerToWorldViewAdapter;

    private readonly Lazy<MuHelper.MuHelper> _muHelperLazy;

    private readonly PotionCooldownTracker _balanceV1PotionCooldownTracker;

    private readonly TimeProvider? _timeProvider;

    private readonly object _moneyLock = new();

    private readonly Dictionary<short, long> _skillCooldowns = new();

    private CancellationTokenSource? _respawnAfterDeathCts;

    private Character? _selectedCharacter;

    private ICustomPlugInContainer<IViewPlugIn>? _viewPlugIns;

    private DateTime _lastRegenerate;

    private GameMap? _currentMap;

    private IDisposable? _accountLoggingScope;

    private Account? _account;

    private SkillHitValidator? _skillHitValidator;

    private IPetCommandManager? _petCommandManager;

    private Lazy<ComboStateMachine>? _comboStateLazy;

    // Invalidated under ObserverLock writer lock; readers cache one immutable snapshot per membership revision.
    private IWorldObserver[]? _observerSnapshot = [];

    /// <summary>
    /// Initializes a new instance of the <see cref="Player" /> class.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    public Player(IGameContext gameContext)
        : this(gameContext, null)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="Player" /> class.
    /// </summary>
    /// <param name="gameContext">The game context.</param>
    /// <param name="timeProvider">The optional time provider override.</param>
    public Player(IGameContext gameContext, TimeProvider? timeProvider)
    {
        this.GameContext = gameContext;
        this._timeProvider = timeProvider;
        var initialUtc = this.UtcNow;
        this._lastRegenerate = initialUtc;
        this.PotionCooldownUntil = initialUtc;
        this.LastShieldRecoveryHiatusAccrual = initialUtc;
        this.Logger = gameContext.LoggerFactory.CreateLogger<Player>();
        this.PersistenceContext = this.GameContext.PersistenceContextProvider.CreateNewPlayerContext(
            gameContext.Configuration);
        this._persistence = new PlayerPersistence(this);
        this._experience = new PlayerExperience(this);
        this._movement = new PlayerMovement(this);
        this._summon = new PlayerSummon(this);
        this._storages = new PlayerStorages(this);
        this._mapTransitions = new PlayerMapTransitions(this, this._movement, this._summon);

        this.MagicEffectList = new MagicEffectsList(this);
        this._appearanceData = new PlayerAppearanceData(this);
        this.PlayerState.StateChanged += async args =>
        {
            if (args.PreviousState == GameLogic.PlayerState.NpcDialogOpened
                && args.CurrentState != GameLogic.PlayerState.NpcDialogOpened)
            {
                this.OpenedNpc = null;
                this.Vault = null;
            }

            await (this.GameContext.PlugInManager.GetPlugInPoint<IPlayerStateChangedPlugIn>()?.PlayerStateChangedAsync(
                this, args.PreviousState, args.CurrentState) ?? ValueTask.CompletedTask).ConfigureAwait(false);
        };
        this.PlayerState.StateChanges += async args
            => await (this.GameContext.PlugInManager.GetPlugInPoint<IPlayerStateChangingPlugIn>(
            )?.PlayerStateChangingAsync(this, args) ?? ValueTask.CompletedTask).ConfigureAwait(false);
        this._observerToWorldViewAdapter = new ObserverToWorldViewAdapter(this, this.InfoRange);
        this._muHelperLazy = new Lazy<MuHelper.MuHelper>(() => new MuHelper.MuHelper(this));
        this._balanceV1PotionCooldownTracker = new PotionCooldownTracker(() => this.SelectedCharacter?.Id);
        this.Culture = CultureInfo.CurrentCulture;
    }

    /// <summary>
    /// Occurs when the player has or got disconnected from the game.
    /// </summary>
    public event AsyncEventHandler<Player>? PlayerDisconnected;

    /// <summary>
    /// Occurs when the player entered the world with his selected character.
    /// </summary>
    public event AsyncEventHandler<Player>? PlayerEnteredWorld;

    /// <summary>
    /// Occurs when the player left the world with his selected character.
    /// </summary>
    public event AsyncEventHandler<Player>? PlayerLeftWorld;

    /// <summary>
    /// Occurs when the player entered the map with his selected character.
    /// </summary>
    public event EventHandler<(Player, GameMap)>? PlayerEnteredMap;

    /// <summary>
    /// Occurs when the player left the map with his selected character.
    /// </summary>
    public event EventHandler<(Player, GameMap)>? PlayerLeftMap;

    /// <summary>
    /// Occurs when the player picked up an item.
    /// </summary>
    public event AsyncEventHandler<(Player, ILocateable)>? PlayerPickedUpItem;

    /// <summary>
    /// Occurs when this instance died.
    /// </summary>
    public event EventHandler<DeathInformation>? Died;

    /// <inheritdoc />
    ILogger ILoggerOwner.Logger => this.Logger;

    /// <inheritdoc />
    public ILogger<Player> Logger { get; protected set; }

    /// <inheritdoc />
    public bool IsTemplatePlayer => this.Account?.IsTemplate is true;

    /// <summary>
    /// Gets the culture setting of the player.
    /// </summary>
    public CultureInfo Culture { get; internal set; }

    /// <summary>
    /// Gets the persistence context.
    /// </summary>
    public IPlayerContext PersistenceContext { get; }

    /// <inheritdoc/>
    public ushort Id { get; set; }

    /// <summary>
    /// Gets or sets a custom login result to override the default when login fails.
    /// </summary>
    public Views.Login.LoginResult? LoginResultOverride { get; set; }

    /// <inheritdoc cref="IPartyMember" />
    public string Name => this.SelectedCharacter?.Name ?? string.Empty;

    /// <inheritdoc/>
    public int Level => (int)(this.Attributes?[Stats.Level] ?? 0);

    /// <summary>
    /// Gets the selected character.
    /// </summary>
    public Character? SelectedCharacter => this._selectedCharacter;

    /// <summary>
    /// Gets or sets the pose of the currently selected character.
    /// </summary>
    public CharacterPose Pose
    {
        get => this._selectedCharacter?.Pose ?? default;

        set
        {
            if (this._selectedCharacter is not { } character || character.Pose == value)
            {
                return;
            }

            character.Pose = value;
            this._appearanceData.RaiseAppearanceChanged();
        }
    }

    /// <summary>
    /// Gets or sets the account.
    /// </summary>
    public Account? Account
    {
        get => this._account;
        set
        {
            if (this._account != value)
            {
                this._account = value;
                this._accountLoggingScope?.Dispose();
                if (this._account is { } account)
                {
                    this._accountLoggingScope = this.Logger.BeginScope("Account: {Name}", this._account.LoginName);
                    this.IsVaultLocked = !string.IsNullOrWhiteSpace(this._account.VaultPassword);
                    this.Culture = ResolveAccountCulture(account.LanguageIsoCode);
                    this.LogInvalidVaultItems();
                }
            }
        }
    }

    /// <inheritdoc/>
    public StateMachine PlayerState { get; } = new(GameLogic.PlayerState.Initial);

    // TODO: TradeContext-object?

    /// <inheritdoc/>
    public ISet<IWorldObserver> Observers { get; } = new HashSet<IWorldObserver>();

    /// <inheritdoc/>
    public AsyncReaderWriterLock ObserverLock { get; } = new();

    /// <inheritdoc/>
    public bool IsConnected => !this.PlayerState.CurrentState.IsDisconnectedOrFinished();

    /// <summary>
    /// Gets or sets a value indicating whether this player is online as a friend and shown as online in its friends friendlists.
    /// </summary>
    public bool OnlineAsFriend { get; set; } = true;

    /// <summary>
    /// Gets or sets the deserialized MU Helper player settings.
    /// </summary>
    public IMuHelperSettings? MuHelperSettings { get; set; }

    /// <summary>
    /// Gets the game context.
    /// </summary>
    public IGameContext GameContext { get; }

    /// <summary>
    /// Gets or sets the mini-game, which the player has currently entered.
    /// </summary>
    public MiniGameContext? CurrentMiniGame { get; set; }

    /// <summary>
    /// Gets the last attacked target.
    /// </summary>
    public WeakReference<IAttackable?> LastAttackedTarget { get; } = new(null);

    /// <summary>
    /// Gets the mu helper.
    /// </summary>
    public MuHelper.MuHelper MuHelper => this._muHelperLazy.Value;

    /// <summary>
    /// Gets the time provider used by this player instance.
    /// </summary>
    public TimeProvider TimeProvider => this._timeProvider ?? this.GameContext?.TimeProvider ?? TimeProvider.System;

    /// <summary>
    /// Gets or sets the cooldown timestamp until no further potion can be consumed.
    /// </summary>
    public DateTime PotionCooldownUntil { get; set; }

    /// <summary>
    /// Gets or sets the timestamp of when the shield hiatus was last accrued.
    /// </summary>
    public DateTime LastShieldRecoveryHiatusAccrual { get; set; }

    /// <summary>
    /// Gets the current UTC timestamp from <see cref="TimeProvider"/>.
    /// </summary>
    internal DateTime UtcNow => this.TimeProvider.GetUtcNow().UtcDateTime;

    /// <summary>
    /// Gets the cached scope mailbox for direct AOI delivery resolution.
    /// </summary>
    internal ScopeMailbox? ScopeMailbox => this._observerToWorldViewAdapter?.Mailbox;

    /// <inheritdoc/>
    public override string ToString()
    {
        string accountName = string.Empty;
        string characterName = string.Empty;
        if (this.Account != null)
        {
            accountName = this.Account.LoginName;
            if (this._selectedCharacter != null)
            {
                characterName = this._selectedCharacter.Name;
            }
        }

        return $"Account: [{accountName}], Character:[{characterName}]";
    }

    /// <summary>
    /// Resolves the effective player culture for an account ISO language code using the static culture cache
    /// and the zh-CN satellite fallback rule.
    /// </summary>
    /// <param name="languageIsoCode">The two- or three-letter ISO language code from the account.</param>
    /// <returns>The resolved <see cref="CultureInfo"/>.</returns>
    internal static CultureInfo ResolveAccountCulture(string? languageIsoCode)
    {
        var currentCulture = CultureInfo.CurrentCulture;
        var isBlankCode = string.IsNullOrWhiteSpace(languageIsoCode);
        var culture = !isBlankCode && CulturesByIsoCode.TryGetValue(languageIsoCode!, out var matchedCulture)
            ? matchedCulture
            : currentCulture;

        // A two-letter ISO code (e.g. "zh") resolves to the neutral language culture whose parent is
        // the invariant culture. No neutral-language resource satellite is shipped (only region-specific
        // ones such as zh-CN), so ResourceManager falls back to invariant English resources and the
        // player would see English even though a translated satellite exists. Map the neutral
        // simplified-Chinese culture to the zh-CN satellite that is actually shipped.
        if ((culture.IsNeutralCulture && culture.Name == "zh")
            || (currentCulture.TwoLetterISOLanguageName == "zh"
                && (isBlankCode || languageIsoCode is "en" or "uk" or "zh")))
        {
            return ZhCnCulture;
        }

        return culture;
    }

    private static Dictionary<string, CultureInfo> BuildCulturesByIsoCode()
    {
        var map = new Dictionary<string, CultureInfo>(StringComparer.Ordinal);
        foreach (var culture in CultureInfo.GetCultures(CultureTypes.AllCultures))
        {
            if (!string.IsNullOrEmpty(culture.TwoLetterISOLanguageName))
            {
                map.TryAdd(culture.TwoLetterISOLanguageName, culture);
            }

            if (!string.IsNullOrEmpty(culture.ThreeLetterISOLanguageName))
            {
                map.TryAdd(culture.ThreeLetterISOLanguageName, culture);
            }
        }

        return map;
    }
}
