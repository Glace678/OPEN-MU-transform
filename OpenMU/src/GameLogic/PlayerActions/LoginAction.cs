// <copyright file="LoginAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions;

using System.Threading;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.Views.Login;

/// <summary>
/// Action to log in a player to the game.
/// </summary>
public class LoginAction
{
    private const int MaxFailedAttemptsPerAccountIp = 5;
    private const int MaxFailedAttemptsPerIp = 20;
    private static readonly TimeSpan LoginLockoutDuration = TimeSpan.FromSeconds(60);

    private static int _templateCounter;

    /// <summary>
    /// Logins the specified player.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="username">The username.</param>
    /// <param name="password">The password.</param>
    public async ValueTask LoginAsync(Player player, string username, string password)
    {
        using var loggerScope = player.Logger.BeginScope(this.GetType());

        if (player.Account is not null || player.SelectedCharacter is not null)
        {
            await ShowLoginResultAsync(player, LoginResult.ConnectionError).ConfigureAwait(false);
            return;
        }

        var state = await this.AuthenticateAsync(player, username, password).ConfigureAwait(false);
        if (state is null || !await ValidateAccountStateAsync(player, state.Value).ConfigureAwait(false))
        {
            return;
        }

        await this.TryEstablishSessionAsync(player, username).ConfigureAwait(false);
    }

    private static ValueTask ShowLoginResultAsync(Player player, LoginResult result)
        => player.InvokeViewPlugInAsync<IShowLoginResultPlugIn>(p => p.ShowLoginResultAsync(result));

    private static async ValueTask<bool> ValidateAccountStateAsync(Player player, AccountState state)
    {
        if (state == AccountState.Banned)
        {
            await ShowLoginResultAsync(player, LoginResult.AccountBlocked).ConfigureAwait(false);
            return false;
        }

        if (state == AccountState.TemporarilyBanned)
        {
            await ShowLoginResultAsync(player, LoginResult.TemporaryBlocked).ConfigureAwait(false);
            return false;
        }

        return true;
    }

    private static async ValueTask FinishLoginAsync(Player player, string username, Account account)
    {
        player.Account = account;
        player.Logger.LogDebug("Login successful, username: [{Username}].", username);

        if (player.IsTemplatePlayer)
        {
            foreach (var character in account.Characters)
            {
                var counter = Interlocked.Increment(ref _templateCounter);
                character.Name = $"_{counter}";
            }
        }

        await ShowLoginResultAsync(player, LoginResult.Ok).ConfigureAwait(false);
    }

    private static bool TryBuildThrottleKeys(
        Player player,
        string username,
        out string? accountIpKey,
        out string? ipKey)
    {
        if (player is IHasIpAddress { IpAddress: { Length: > 0 } ipAddress })
        {
            var normalizedUsername = username.Trim().ToLowerInvariant();
            accountIpKey = $"login:{normalizedUsername}@{ipAddress}";
            ipKey = $"login-ip:{ipAddress}";
            return true;
        }

        accountIpKey = null;
        ipKey = null;
        return false;
    }

    private static async ValueTask<bool> StopActiveOfflineForHandoverAsync(
        Player player,
        string username,
        IAccountTransitionScope scope)
    {
        player.Logger.LogInformation(
            "Account {Username} has an active offline session. Stopping it and reloading account data.",
            username);

        try
        {
            await scope.StopActiveAsync().ConfigureAwait(false);
            return true;
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex, "Failed to stop offline session for account {Username}.", username);
            await ShowLoginResultAsync(player, LoginResult.ConnectionError).ConfigureAwait(false);
            return false;
        }
    }

    private static async ValueTask<Account?> ReloadAccountAfterHandoverAsync(Player player, string username)
    {
        try
        {
            var account = await player.PersistenceContext.GetAccountByLoginNameAsync(username).ConfigureAwait(false);
            if (account is null)
            {
                player.Logger.LogError(
                    "Failed to reload account {Username} after stopping offline session.",
                    username);
                await ShowLoginResultAsync(player, LoginResult.ConnectionError).ConfigureAwait(false);
            }

            return account;
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex, "Failed to reload account {Username} after stopping offline session.", username);
            await ShowLoginResultAsync(player, LoginResult.ConnectionError).ConfigureAwait(false);
            return null;
        }
    }

    private static async ValueTask NotifyAlreadyLoggedInAsync(
        Player player,
        IGameServerContext gameServerContext,
        string username)
    {
        await ShowLoginResultAsync(player, LoginResult.AccountAlreadyConnected).ConfigureAwait(false);
        await gameServerContext.EventPublisher
            .PlayerAlreadyLoggedInAsync(gameServerContext.Id, username)
            .ConfigureAwait(false);
    }

    private static async ValueTask HandleAlreadyConnectedAsync(Player player, string username)
    {
        var result = player.LoginResultOverride ?? LoginResult.AccountAlreadyConnected;
        player.LoginResultOverride = null;
        await ShowLoginResultAsync(player, result).ConfigureAwait(false);
        if (player.GameContext is IGameServerContext gameServerContext)
        {
            await gameServerContext.EventPublisher
                .PlayerAlreadyLoggedInAsync(gameServerContext.Id, username)
                .ConfigureAwait(false);
        }
    }

    private static async ValueTask<(bool Success, Account? Account)> HandoverActiveOfflineSessionAsync(
        Player player,
        IGameServerContext gameServerContext,
        string username,
        OfflinePlayer activeOffline,
        IAccountTransitionScope scope)
    {
        var isTemplateOffline = activeOffline.IsTemplatePlayer;
        var loginKey = string.IsNullOrEmpty(activeOffline.AccountLoginName) ? username : activeOffline.AccountLoginName;
        if (!await StopActiveOfflineForHandoverAsync(player, username, scope).ConfigureAwait(false))
        {
            return (false, null);
        }

        if (!isTemplateOffline
            && !await gameServerContext.LoginServer.TryLoginAsync(loginKey, gameServerContext.Id).ConfigureAwait(false))
        {
            await NotifyAlreadyLoggedInAsync(player, gameServerContext, username).ConfigureAwait(false);
            return (false, null);
        }

        var reloadedAccount = await ReloadAccountAfterHandoverAsync(player, username).ConfigureAwait(false);
        if (reloadedAccount is null)
        {
            if (!isTemplateOffline)
            {
                await gameServerContext.LoginServer.LogOffAsync(loginKey, gameServerContext.Id).ConfigureAwait(false);
            }

            return (false, null);
        }

        return (true, reloadedAccount);
    }

    private async ValueTask<AccountState?> AuthenticateAsync(Player player, string username, string password)
    {
        try
        {
            if (!TryBuildThrottleKeys(player, username, out var accountIpKey, out var ipKey))
            {
                return await this.VerifyCredentialsAsync(player, username, password, null, null).ConfigureAwait(false);
            }

            var now = player.UtcNow;
            if (LoginThrottle.IsLockedOut(accountIpKey!, now) || LoginThrottle.IsLockedOut(ipKey!, now))
            {
                var ipAddress = ((IHasIpAddress)player).IpAddress;
                player.Logger.LogWarning(
                    "Rejected throttled login attempt for username [{Username}] from {IpAddress}.",
                    username,
                    ipAddress);
                await ShowLoginResultAsync(player, LoginResult.InvalidPassword).ConfigureAwait(false);
                return null;
            }

            return await this.VerifyCredentialsAsync(player, username, password, accountIpKey, ipKey)
                .ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex, "Login Failed.");
            await ShowLoginResultAsync(player, LoginResult.ConnectionError).ConfigureAwait(false);
            return null;
        }
    }

    private async ValueTask<AccountState?> VerifyCredentialsAsync(
        Player player,
        string username,
        string password,
        string? accountIpKey,
        string? ipKey)
    {
        var state = await player.PersistenceContext.AuthenticateAsync(username, password).ConfigureAwait(false);
        if (state is null)
        {
            if (accountIpKey is not null && ipKey is not null)
            {
                var failureTime = player.UtcNow;
                LoginThrottle.RegisterFailure(
                    accountIpKey,
                    failureTime,
                    MaxFailedAttemptsPerAccountIp,
                    LoginLockoutDuration);
                LoginThrottle.RegisterFailure(ipKey, failureTime, MaxFailedAttemptsPerIp, LoginLockoutDuration);
            }

            player.Logger.LogInformation("Account not found or invalid password, username: [{Username}].", username);
            await ShowLoginResultAsync(player, LoginResult.InvalidPassword).ConfigureAwait(false);
            return null;
        }

        if (accountIpKey is not null)
        {
            LoginThrottle.Reset(accountIpKey);
        }

        return state;
    }

    private async ValueTask TryEstablishSessionAsync(Player player, string username)
    {
        try
        {
            await using var change = await player.PlayerState
                .TryBeginAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
            if (!change.Allowed)
            {
                await HandleAlreadyConnectedAsync(player, username).ConfigureAwait(false);
                return;
            }

            // Disconnect must not see Authenticated before the account is assigned, or log off a successor.
            change.Allowed = false;
            if (player.GameContext is IGameServerContext server)
            {
                change.Allowed = await server.OfflinePlayerManager.ExecuteAccountTransitionAsync(
                    username,
                    scope => this.ClaimAndAssignAsync(player, server, username, scope)).ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex, "Could not establish a session for {Username}.", username);
            await ShowLoginResultAsync(player, LoginResult.ConnectionError).ConfigureAwait(false);
        }
    }

    private async ValueTask<bool> ClaimAndAssignAsync(
        Player player,
        IGameServerContext server,
        string username,
        IAccountTransitionScope scope)
    {
        var (success, account) = await this.EstablishInsideAccountGateAsync(player, server, username, scope)
            .ConfigureAwait(false);
        if (!success || account is null)
        {
            return false;
        }

        try
        {
            await FinishLoginAsync(player, username, account).ConfigureAwait(false);
            return true;
        }
        catch
        {
            player.Account = null;
            if (!account.IsTemplate)
            {
                var loginKey = string.IsNullOrEmpty(account.LoginName) ? username : account.LoginName;
                await server.LoginServer.LogOffAsync(loginKey, server.Id).ConfigureAwait(false);
            }

            throw;
        }
    }

    private async ValueTask<(bool Success, Account? Account)> EstablishInsideAccountGateAsync(
        Player player,
        IGameServerContext gameServerContext,
        string username,
        IAccountTransitionScope scope)
    {
        if (scope.ActivePlayer is { } activeOffline)
        {
            return await HandoverActiveOfflineSessionAsync(
                    player,
                    gameServerContext,
                    username,
                    activeOffline,
                    scope)
                .ConfigureAwait(false);
        }

        var loadedAccount = await player.PersistenceContext
            .GetAccountByLoginNameAsync(username)
            .ConfigureAwait(false);
        if (loadedAccount is null)
        {
            player.Logger.LogError("Failed to load account {Username} after authentication.", username);
            await ShowLoginResultAsync(player, LoginResult.ConnectionError).ConfigureAwait(false);
            return (false, null);
        }

        var loginKey = string.IsNullOrEmpty(loadedAccount.LoginName) ? username : loadedAccount.LoginName;
        if (!loadedAccount.IsTemplate
            && !await gameServerContext.LoginServer.TryLoginAsync(loginKey, gameServerContext.Id).ConfigureAwait(false))
        {
            await NotifyAlreadyLoggedInAsync(player, gameServerContext, username).ConfigureAwait(false);
            return (false, null);
        }

        return (true, loadedAccount);
    }
}
