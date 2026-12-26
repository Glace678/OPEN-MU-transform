// <copyright file="AccountRepository.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework;

using System.Linq;
using System.Threading;
using BCrypt.Net;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Persistence.EntityFramework.Json;
using MUnique.OpenMU.Persistence.EntityFramework.Model;

/// <summary>
/// Repository for accounts.
/// </summary>
internal class AccountRepository : CachingGenericRepository<Account>
{
    private static readonly string DummyPasswordHash = BCrypt.HashPassword("openmu-dummy-password-timing-guard");
    private static readonly JsonQueryBuilder AccountQueryBuilder = new();
    private static readonly JsonObjectDeserializer AccountDeserializer = new();
    private static readonly CachingReferenceHandler AccountReferenceHandler = new();
    private static readonly JsonObjectLoader AccountObjectLoader = new(
        AccountQueryBuilder,
        AccountDeserializer,
        AccountReferenceHandler);

    /// <summary>
    /// Initializes a new instance of the <see cref="AccountRepository" /> class.
    /// </summary>
    /// <param name="repositoryProvider">The repository provider.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    public AccountRepository(IContextAwareRepositoryProvider repositoryProvider, ILoggerFactory loggerFactory)
        : base(repositoryProvider, loggerFactory)
    {
    }

    /// <inheritdoc />
    public override ValueTask<Account?> GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
    {
        return this.GetByIdInternalAsync(id, null, cancellationToken);
    }

    /// <inheritdoc />
    public override async ValueTask<IReadOnlyDictionary<Guid, object>> GetByIdsAsync(
        IReadOnlyCollection<Guid> ids,
        CancellationToken cancellationToken = default)
    {
        var results = new Dictionary<Guid, object>();
        foreach (var id in ids.Distinct())
        {
            if (id == Guid.Empty)
            {
                continue;
            }

            if (await this.GetByIdAsync(id, cancellationToken).ConfigureAwait(false) is { } account)
            {
                results[id] = account;
            }
        }

        return results;
    }

    /// <summary>
    /// Gets the account by character name.
    /// </summary>
    /// <param name="characterName">The character name.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>
    /// The account; otherwise, null.
    /// </returns>
    internal async ValueTask<DataModel.Entities.Account?> GetAccountByCharacterNameAsync(string characterName,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();

        using var context = this.GetContext();
        var accountId = await context.Context.Set<Character>()
            .AsNoTracking()
            .Where(c => c.Name == characterName)
            .Select(c => EF.Property<Guid?>(c, "AccountId"))
            .FirstOrDefaultAsync(cancellationToken)
            .ConfigureAwait(false);

        if (accountId is { } id)
        {
            return await this.GetByIdAsync(id, cancellationToken).ConfigureAwait(false);
        }

        return null;
    }

    /// <summary>
    /// Gets the account by login name if the password is correct.
    /// </summary>
    /// <param name="loginName">The login name.</param>
    /// <param name="password">The password.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>
    /// The account, if the password is correct. Otherwise, null.
    /// </returns>
    internal async ValueTask<DataModel.Entities.Account?> GetAccountByLoginNameAsync(string loginName, string password,
        CancellationToken cancellationToken = default)
    {
        using var context = this.GetContext();
        return await this.LoadAccountByLoginNameByJsonQueryAsync(loginName, password, context, cancellationToken).ConfigureAwait(false);
    }

    /// <summary>
    /// Authenticates the account by login name and password, returning minimal state data without loading the full account.
    /// </summary>
    /// <param name="loginName">The login name.</param>
    /// <param name="password">The password.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The <see cref="DataModel.Entities.AccountState"/> if credentials are valid; otherwise, null.</returns>
    internal async ValueTask<DataModel.Entities.AccountState?> AuthenticateAsync(string loginName, string password,
        CancellationToken cancellationToken = default)
    {
        using var context = this.GetContext();
        cancellationToken.ThrowIfCancellationRequested();

        var normalizedLoginName = loginName.ToLowerInvariant();
        var accountInfo = await context.Context.Set<Account>()
            .Where(a => a.LoginName.ToLower() == normalizedLoginName)
            .Select(a => new { a.PasswordHash, a.State })
            .AsNoTracking()
            .FirstOrDefaultAsync(cancellationToken).ConfigureAwait(false);

        if (accountInfo is null)
        {
            _ = BCrypt.Verify(password, DummyPasswordHash);
            return null;
        }

        if (BCrypt.Verify(password, accountInfo.PasswordHash))
        {
            return accountInfo.State;
        }

        return null;
    }

    /// <summary>
    /// Gets the account by login name.
    /// </summary>
    /// <param name="loginName">The login name.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>
    /// The account, if exists. Otherwise, null.
    /// </returns>
    internal async ValueTask<DataModel.Entities.Account?> GetAccountByLoginNameAsync(string loginName,
        CancellationToken cancellationToken = default)
    {
        using var context = this.GetContext();

        var normalizedLoginName = loginName.ToLowerInvariant();
        var accountInfo = await context.Context.Set<Account>()
           .Select(a => new { a.Id, a.LoginName })
           .AsNoTracking()
           .FirstOrDefaultAsync(a => a.LoginName.ToLower() == normalizedLoginName, cancellationToken).ConfigureAwait(false);

        if (accountInfo != null)
        {
            return await this.GetByIdAsync(accountInfo.Id, cancellationToken).ConfigureAwait(false);
        }

        return null;
    }

    private static async Task<AccountCredentials?> LoadCredentialsAsync(
        DbContext dbContext,
        Guid id,
        CancellationToken cancellationToken)
    {
        // These fields are excluded from account JSON exports and must be loaded separately.
        var row = await dbContext.Set<Account>()
            .Where(a => a.Id == id)
            .Select(a => new
            {
                a.PasswordHash,
                a.RecoveryCodeHash,
                a.SecurityCode,
                a.VaultPassword,
            })
            .AsNoTracking()
            .SingleOrDefaultAsync(cancellationToken)
            .ConfigureAwait(false);

        return row is null
            ? null
            : new AccountCredentials(row.PasswordHash, row.RecoveryCodeHash, row.SecurityCode, row.VaultPassword);
    }

    private static void ApplyCredentials(Account account, AccountCredentials credentials)
    {
        account.PasswordHash = credentials.PasswordHash;
        account.RecoveryCodeHash = credentials.RecoveryCodeHash;
        account.SecurityCode = credentials.SecurityCode;
        account.VaultPassword = credentials.VaultPassword;
    }

    private async ValueTask<Account?> GetByIdInternalAsync(
        Guid id,
        AccountCredentials? prefetchedCredentials,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();

        (this.RepositoryProvider as ICacheAwareRepositoryProvider)?.EnsureCachesForCurrentGameConfiguration();

        using var context = this.GetContext();
        await context.Context.Database.OpenConnectionAsync(cancellationToken).ConfigureAwait(false);
        try
        {
            var accountEntry = context.Context.ChangeTracker.Entries<Account>().FirstOrDefault(a => a.Entity.Id == id);
            var account = accountEntry?.Entity;
            if (account is not null && accountEntry?.References.Any(reference => !reference.IsLoaded) is not true)
            {
                return account;
            }

            if (account is not null)
            {
                context.Detach(account);
            }

            // CachingReferenceHandler scopes its resolver per async load (BeginScope), so sharing a
            // single loader/handler lets JsonObjectDeserializer reuse cached JsonSerializerOptions.
            account = await AccountObjectLoader
                .LoadObjectAsync<Account>(id, context.Context, cancellationToken)
                .ConfigureAwait(false);
            if (account is null || (context.Context.Entry(account) is { } entry && entry.State != EntityState.Detached))
            {
                return account;
            }

            var credentials = prefetchedCredentials
                ?? await LoadCredentialsAsync(context.Context, id, cancellationToken).ConfigureAwait(false);
            if (credentials is null)
            {
                return null;
            }

            ApplyCredentials(account, credentials.Value);
            context.Context.Attach(account);
            return account;
        }
        finally
        {
            await context.Context.Database.CloseConnectionAsync().ConfigureAwait(false);
        }
    }

    private async ValueTask<Account?> LoadAccountByLoginNameByJsonQueryAsync(string loginName, string password,
        EntityFrameworkContextBase context, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();

        var normalizedLoginName = loginName.ToLowerInvariant();
        var accountInfo = await context.Context.Set<Account>()
            .Where(a => a.LoginName.ToLower() == normalizedLoginName)
            .Select(a => new
            {
                a.Id,
                a.PasswordHash,
                a.RecoveryCodeHash,
                a.SecurityCode,
                a.VaultPassword,
            })
            .AsNoTracking()
            .FirstOrDefaultAsync(cancellationToken)
            .ConfigureAwait(false);

        if (accountInfo is null)
        {
            _ = BCrypt.Verify(password, DummyPasswordHash);
            return null;
        }

        if (BCrypt.Verify(password, accountInfo.PasswordHash))
        {
            var credentials = new AccountCredentials(
                accountInfo.PasswordHash,
                accountInfo.RecoveryCodeHash,
                accountInfo.SecurityCode,
                accountInfo.VaultPassword);
            return await this
                .GetByIdInternalAsync(accountInfo.Id, credentials, cancellationToken)
                .ConfigureAwait(false);
        }

        return null;
    }

    private readonly record struct AccountCredentials(
        string PasswordHash,
        string? RecoveryCodeHash,
        string SecurityCode,
        string VaultPassword);
}
