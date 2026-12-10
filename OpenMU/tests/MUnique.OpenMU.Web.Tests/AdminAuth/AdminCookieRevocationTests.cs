// <copyright file="AdminCookieRevocationTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Web.Tests.AdminAuth;

using System.IO;
using System.Security.Claims;
using Microsoft.AspNetCore.Authentication;
using Microsoft.AspNetCore.Authentication.Cookies;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Http;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using MUnique.OpenMU.Persistence.AdminAuth;
using MUnique.OpenMU.Web.AdminPanel.Auth;

/// <summary>Exercises real HTTP cookie handlers and the mobile API policy after revocation.</summary>
[TestFixture]
public class AdminCookieRevocationTests
{
    /// <summary>A previously issued ticket is checked against the current account on every request.</summary>
    [TestCase("unchanged", true)]
    [TestCase("disabled", false)]
    [TestCase("deleted", false)]
    [TestCase("stamp", false)]
    [TestCase("role", false)]
    public async Task CookieUsesCurrentAccountAsync(string change, bool expected)
    {
        var directory = Path.Combine(Path.GetTempPath(), $"openmu-cookie-{Guid.NewGuid():N}");
        try
        {
            var repository = new InMemoryAdminUserRepository();
            var services = new ServiceCollection();
            services.AddLogging();
            services.AddSingleton<IAdminUserRepository>(repository);
            services.AddAdminPanelAuth(new ConfigurationBuilder().AddInMemoryCollection(
                new Dictionary<string, string?> { ["AdminPanel:Auth:DataProtectionKeyPath"] = directory }).Build());
            await using var provider = services.BuildServiceProvider();
            var user = new AdminUser { Id = Guid.NewGuid(), LoginName = "local-test", SecurityStamp = "current",
                Roles = AdminRoles.Administrator };
            await repository.AddAsync(user).ConfigureAwait(false);
            var cookie = await IssueCookieAsync(provider, user).ConfigureAwait(false);
            await ChangeAccountAsync(repository, user, change).ConfigureAwait(false);
            await using var scope = provider.CreateAsyncScope();
            var request = new DefaultHttpContext { RequestServices = scope.ServiceProvider };
            request.Request.Path = "/api/mobile-gm/local-contract";
            request.Request.Headers.Cookie = cookie;
            var authentication = await request.AuthenticateAsync().ConfigureAwait(false);
            Assert.That(authentication.Succeeded, Is.EqualTo(expected));
            var policy = scope.ServiceProvider.GetRequiredService<IAuthorizationService>();
            var authorized = await policy.AuthorizeAsync(authentication.Principal ?? new ClaimsPrincipal(), null,
                MobileGmAuthenticationDefaults.Policy).ConfigureAwait(false);
            Assert.That(authorized.Succeeded, Is.EqualTo(expected));
            Assert.That(request.Response.Headers.SetCookie.Count > 0, Is.EqualTo(!expected));
        }
        finally
        {
            if (Directory.Exists(directory))
            {
                Directory.Delete(directory, recursive: true);
            }
        }
    }

    private static async Task<string> IssueCookieAsync(ServiceProvider provider, AdminUser user)
    {
        await using var scope = provider.CreateAsyncScope();
        var context = new DefaultHttpContext { RequestServices = scope.ServiceProvider };
        var identity = new ClaimsIdentity(AdminLoginService.CreateClaims(user, true),
            CookieAuthenticationDefaults.AuthenticationScheme);
        await context.SignInAsync(new ClaimsPrincipal(identity)).ConfigureAwait(false);
        return context.Response.Headers.SetCookie.ToString().Split(';')[0];
    }

    private static async Task ChangeAccountAsync(InMemoryAdminUserRepository repository, AdminUser user, string change)
    {
        switch (change)
        {
            case "disabled": user.IsDisabled = true; break;
            case "deleted": await repository.DeleteAsync(user).ConfigureAwait(false); return;
            case "stamp": user.SecurityStamp = "rotated"; break;
            case "role": user.Roles = AdminRoles.Viewer; break;
        }

        await repository.UpdateAsync(user).ConfigureAwait(false);
    }
}
