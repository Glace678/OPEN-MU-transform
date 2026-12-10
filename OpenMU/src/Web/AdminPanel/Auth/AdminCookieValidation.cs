// <copyright file="AdminCookieValidation.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Web.AdminPanel.Auth;

using System.Security.Claims;
using Microsoft.AspNetCore.Authentication;
using Microsoft.AspNetCore.Authentication.Cookies;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Persistence.AdminAuth;

/// <summary>Revalidates the account behind each HTTP cookie, including non-Blazor requests.</summary>
internal static class AdminCookieValidation
{
    internal static async Task ValidateAsync(CookieValidatePrincipalContext context)
    {
        var services = context.HttpContext.RequestServices;
        var valid = false;
        try
        {
            valid = await IsCurrentAsync(context).ConfigureAwait(false);
        }
        catch (Exception error)
        {
            services.GetRequiredService<ILoggerFactory>().CreateLogger(typeof(AdminCookieValidation))
                .LogWarning(error, "Could not revalidate an admin HTTP session; rejecting the ticket.");
        }

        if (!valid)
        {
            context.RejectPrincipal();
            await context.HttpContext.SignOutAsync(context.Scheme.Name).ConfigureAwait(false);
        }
    }

    private static async ValueTask<bool> IsCurrentAsync(CookieValidatePrincipalContext context)
    {
        var principal = context.Principal;
        var stamp = principal?.FindFirstValue(AdminAuthenticationDefaults.SecurityStampClaimType);
        if (!Guid.TryParse(principal?.FindFirstValue(ClaimTypes.NameIdentifier), out var id)
            || string.IsNullOrEmpty(stamp))
        {
            return false;
        }

        var services = context.HttpContext.RequestServices;
        var bootstrap = services.GetRequiredService<BootstrapAdminUserProvider>().User;
        var user = bootstrap?.Id == id ? bootstrap
            : await services.GetRequiredService<IAdminUserRepository>()
                .GetByIdAsync(id, context.HttpContext.RequestAborted).ConfigureAwait(false);
        if (user is not { IsDisabled: false }
            || !string.Equals(user.SecurityStamp, stamp, StringComparison.Ordinal))
        {
            return false;
        }

        var expectedRoles = AdminLoginService.CreateClaims(user, usedSecondFactor: false)
            .Where(claim => claim.Type == ClaimTypes.Role).Select(claim => claim.Value)
            .ToHashSet(StringComparer.OrdinalIgnoreCase);
        return expectedRoles.SetEquals(principal!.FindAll(ClaimTypes.Role).Select(claim => claim.Value));
    }
}
