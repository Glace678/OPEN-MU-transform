// <copyright file="AdminPanelAuthExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Web.AdminPanel.Auth;

using System.IO;
using Microsoft.AspNetCore.Authentication;
using Microsoft.AspNetCore.Authentication.Cookies;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Components.Authorization;
using Microsoft.AspNetCore.DataProtection;
using Microsoft.AspNetCore.Http;
using Microsoft.AspNetCore.Identity;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.DependencyInjection.Extensions;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Persistence.AdminAuth;
using MUnique.OpenMU.Web.AdminPanel.Services;

/// <summary>
/// Extensions which add the authentication of the admin panel.
/// </summary>
public static class AdminPanelAuthExtensions
{
    /// <summary>
    /// Gets the environment variable which defines the login name of the bootstrap user.
    /// </summary>
    public static string BootstrapUserVariableName => "OPENMU_ADMIN_USER";

    /// <summary>
    /// Gets the environment variable which defines the password of the bootstrap user.
    /// </summary>
    public static string BootstrapPasswordVariableName => "OPENMU_ADMIN_PASSWORD";

    /// <summary>
    /// Gets the environment variable which defines the base32 authenticator key of the bootstrap user.
    /// </summary>
    public static string BootstrapAuthenticatorKeyVariableName => "OPENMU_ADMIN_TOTP_SECRET";

    /// <summary>
    /// Adds the authentication of the admin panel to the service collection.
    /// </summary>
    /// <param name="services">The service collection.</param>
    /// <param name="configuration">The configuration.</param>
    /// <returns>The same instance, to allow chaining of further calls.</returns>
    public static IServiceCollection AddAdminPanelAuth(this IServiceCollection services, IConfiguration configuration)
    {
        var authOptions = new AdminPanelAuthOptions();
        configuration.GetSection(AdminPanelAuthOptions.SectionName).Bind(authOptions);
        ApplyEnvironmentVariables(authOptions);
        services.Configure<AdminPanelAuthOptions>(options =>
        {
            options.RequireTwoFactor = authOptions.RequireTwoFactor;
            options.CookieSecurePolicy = authOptions.CookieSecurePolicy;
            options.SessionTimeout = authOptions.SessionTimeout;
            options.MaxFailedAccessAttempts = authOptions.MaxFailedAccessAttempts;
            options.LockoutDuration = authOptions.LockoutDuration;
            options.BootstrapUser = authOptions.BootstrapUser;
            options.AnonymousSetupWindow = authOptions.AnonymousSetupWindow;
        });

        services.AddRateLimiter(options =>
        {
            options.RejectionStatusCode = StatusCodes.Status429TooManyRequests;
            options.AddPolicy(MobileGmAuthenticationDefaults.LoginRateLimitPolicy, context =>
            {
                var remoteIp = context.Connection.RemoteIpAddress;
                if (remoteIp is { IsIPv4MappedToIPv6: true })
                {
                    remoteIp = remoteIp.MapToIPv4();
                }

                var partitionKey = remoteIp?.ToString() ?? "unknown";
                return System.Threading.RateLimiting.RateLimitPartition.GetFixedWindowLimiter(
                    partitionKey,
                    _ => new System.Threading.RateLimiting.FixedWindowRateLimiterOptions
                    {
                        PermitLimit = 10,
                        Window = TimeSpan.FromMinutes(5),
                        QueueLimit = 0,
                    });
            });
        });

        services.AddSingleton<ApiKeyRegistry>();
        services.AddScoped<ApiKeyManagementService>();

        services.AddSingleton(ConfigureDataProtection(services, configuration));

        // The hosting application registers the real storage; this is just a fallback which lets
        // the panel start in its initial setup mode instead of failing to resolve its services.
        services.TryAddSingleton<IAdminUserRepository, UnavailableAdminUserRepository>();
        services.TryAddSingleton<IApiKeyRepository, UnavailableApiKeyRepository>();

        services.AddSingleton<AdminUserSecretProtector>();
        services.AddSingleton<IPasswordHasher<AdminUser>, BCryptPasswordHasher>();
        services.AddSingleton<BootstrapAdminUserProvider>();
        services.AddSingleton<SignInTicketService>();
        services.AddSingleton(sp => new AdminUserAvailabilityService(
            sp.GetRequiredService<IAdminUserRepository>(),
            sp.GetRequiredService<BootstrapAdminUserProvider>(),
            sp.GetRequiredService<Microsoft.Extensions.Options.IOptions<AdminPanelAuthOptions>>().Value.AnonymousSetupWindow));
        services.AddScoped<IUserStore<AdminUser>, AdminUserStore>();
        services.AddScoped<AdminLoginService>();
        services.AddScoped<AuthenticatorSetupService>();
        services.AddScoped<CurrentAdminUserService>();

        services.AddIdentityCore<AdminUser>(options =>
            {
                options.User.RequireUniqueEmail = false;
                // Strong admin passwords: at least 12 characters containing all four classes.
                options.Password.RequiredLength = 12;
                options.Password.RequireDigit = true;
                options.Password.RequireLowercase = true;
                options.Password.RequireUppercase = true;
                options.Password.RequireNonAlphanumeric = true;
                options.Lockout.AllowedForNewUsers = true;
                options.Lockout.MaxFailedAccessAttempts = authOptions.MaxFailedAccessAttempts;
                options.Lockout.DefaultLockoutTimeSpan = authOptions.LockoutDuration;
            })
            .AddDefaultTokenProviders();

        services.AddAuthentication(CookieAuthenticationDefaults.AuthenticationScheme)
            .AddCookie(options =>
            {
                options.Cookie.Name = AdminAuthenticationDefaults.CookieName;
                options.Cookie.HttpOnly = true;
                options.Cookie.SameSite = SameSiteMode.Lax;

                // Emit Secure on every HTTPS request (including behind a reverse proxy sending
                // X-Forwarded-Proto: https), while allowing local loopback/LAN HTTP sessions when
                // CookieSecurePolicy is SameAsRequest.
                options.Cookie.SecurePolicy = authOptions.CookieSecurePolicy;
                options.ExpireTimeSpan = authOptions.SessionTimeout;
                options.SlidingExpiration = true;
                options.Events.OnValidatePrincipal = AdminCookieValidation.ValidateAsync;
                options.LoginPath = AdminAuthenticationDefaults.LoginPath;
                options.LogoutPath = AdminAuthenticationDefaults.SignOutEndpointPath;
                options.AccessDeniedPath = AdminAuthenticationDefaults.AccessDeniedPath;

                // An API client can't do anything with the login page, so it gets a status code
                // instead of a redirect to it.
                options.Events.OnRedirectToLogin = context => RespondWithStatusCodeOnApiPath(context, StatusCodes.Status401Unauthorized);
                options.Events.OnRedirectToAccessDenied = context => RespondWithStatusCodeOnApiPath(context,
                    StatusCodes.Status403Forbidden);
            })
            .AddScheme<AuthenticationSchemeOptions, ApiKeyAuthenticationHandler>(
                ApiKeyAuthenticationDefaults.AuthenticationScheme,
                configureOptions: null);
        // F1 (M1-01 / M2-H1): the mobile GM write API is no longer guarded by a
        // static, APK-distributed bearer (X-OpenMU-Mobile-Key). That key was baked
        // into every distributed package and could be read back with Jadx/apktool,
        // which let any LAN player call /grant-item|grant-zen. The MobileGm* scheme
        // registration is intentionally removed; the policy below now requires an
        // admin-panel cookie session (issued by POST /api/mobile-gm/login after
        // username + password + optional TOTP) and the Administrator role.

        services.AddSingleton<IAuthorizationHandler, AdminAccessRequirementHandler>();
        services.AddSingleton<IAuthorizationHandler, AdminSetupRequirementHandler>();
        services.AddSingleton<IAuthorizationHandler, AdminMfaSetupRequirementHandler>();
        services.AddAuthorizationBuilder()
            .SetDefaultPolicy(new AuthorizationPolicyBuilder().AddRequirements(new AdminAccessRequirement()).Build())
            .AddPolicy(AdminPolicies.Viewer, policy => policy.AddRequirements(new AdminAccessRequirement(AdminRoles.Viewer)))
            .AddPolicy(AdminPolicies.Operator, policy => policy.AddRequirements(new AdminAccessRequirement(AdminRoles.Operator)))
            .AddPolicy(AdminPolicies.Administrator, policy => policy.AddRequirements(new AdminAccessRequirement(AdminRoles.Administrator)))
            .AddPolicy(AdminPolicies.Setup, policy => policy.AddRequirements(new AdminSetupRequirement()))
            .AddPolicy(AdminPolicies.MfaSetup, policy => policy.AddRequirements(new AdminMfaSetupRequirement()))
            .AddPolicy(MobileGmAuthenticationDefaults.Policy, policy =>
            {
                // F1: reuse the admin-panel cookie session (same scheme as the web
                // panel) and require the Administrator role. The old static
                // package-key marker claim is gone.
                policy.AddAuthenticationSchemes(CookieAuthenticationDefaults.AuthenticationScheme);
                policy.RequireAuthenticatedUser();
                policy.RequireRole(AdminRoles.Administrator);
                if (authOptions.RequireTwoFactor)
                {
                    // A password-only session is not allowed to use the mobile GM write API either;
                    // it has to complete the second factor first.
                    policy.RequireAssertion(context => context.User.FindFirst(
                        AdminAuthenticationDefaults.AuthenticationMethodClaimType)?.Value
                        == AdminAuthenticationDefaults.MultiFactorAuthenticationMethod);
                }
            });
        services.AddCascadingAuthenticationState();
        services.AddScoped<AdminAuthenticationStateProvider>();
        services.AddScoped<AuthenticationStateProvider>(sp => sp.GetRequiredService<AdminAuthenticationStateProvider>());
        services.AddScoped<IHostEnvironmentAuthenticationStateProvider>(sp => sp.GetRequiredService<AdminAuthenticationStateProvider>());

        return services;
    }

    /// <summary>
    /// Adds the authentication middlewares to the request pipeline.
    /// </summary>
    /// <param name="app">The application builder.</param>
    /// <returns>The same instance, to allow chaining of further calls.</returns>
    public static IApplicationBuilder UseAdminPanelAuth(this IApplicationBuilder app)
    {
        if (app.ApplicationServices.GetService<DataProtectionKeyStorageStatus>() is { Error: { } error } status)
        {
            app.ApplicationServices.GetRequiredService<ILoggerFactory>()
                .CreateLogger(typeof(AdminPanelAuthExtensions))
                .LogWarning(
                    error,
                    "The data protection keys can't be stored at '{Path}', so they are only kept in memory: "
                    + "everybody is signed out when the application restarts, and stored authenticator keys "
                    + "become unreadable. Make sure the directory exists and is writable by the user which runs the application.",
                    status.Path);
        }

        app.UseAuthentication();
        app.UseAuthorization();
        return app;
    }

    /// <summary>
    /// Requires the default authorization policy for all requests below the specified path.
    /// </summary>
    /// <param name="app">The application builder.</param>
    /// <param name="path">The path, e.g. <c>/logs</c>.</param>
    /// <returns>The same instance, to allow chaining of further calls.</returns>
    /// <remarks>
    /// Static files are served by a middleware and not by an endpoint, so they are not covered by
    /// the authorization of the endpoint routing. The log files must not be readable by anyone.
    /// </remarks>
    public static IApplicationBuilder UseAuthorizedPath(this IApplicationBuilder app, string path)
    {
        return app.Use(async (context, next) =>
        {
            if (!context.Request.Path.StartsWithSegments(path, StringComparison.OrdinalIgnoreCase))
            {
                await next(context).ConfigureAwait(false);
                return;
            }

            var authorizationService = context.RequestServices.GetRequiredService<IAuthorizationService>();
            var result = await authorizationService.AuthorizeAsync(context.User, null, AdminPolicies.Administrator).ConfigureAwait(false);
            if (!result.Succeeded)
            {
                if (context.User.Identity?.IsAuthenticated is true)
                {
                    await context.ForbidAsync().ConfigureAwait(false);
                }
                else
                {
                    await context.ChallengeAsync().ConfigureAwait(false);
                }

                return;
            }

            await next(context).ConfigureAwait(false);
        });
    }

    private static Task RespondWithStatusCodeOnApiPath(RedirectContext<CookieAuthenticationOptions> context, int statusCode)
    {
        if (context.Request.Path.StartsWithSegments(ApiKeyAuthenticationDefaults.ApiPathPrefix, StringComparison.OrdinalIgnoreCase))
        {
            context.Response.StatusCode = statusCode;
            return Task.CompletedTask;
        }

        context.Response.Redirect(context.RedirectUri);
        return Task.CompletedTask;
    }

    /// <summary>
    /// Sets the storage of the data protection key ring up.
    /// </summary>
    /// <param name="services">The service collection.</param>
    /// <param name="configuration">The configuration.</param>
    /// <returns>The result, which is logged when the request pipeline is built.</returns>
    /// <remarks>
    /// The key ring protects the authentication cookies and the authenticator keys, so it has to be
    /// persisted - otherwise a restart invalidates all sessions and makes all stored authenticator
    /// keys unreadable. In docker, the directory should be a mounted volume.
    /// It's deliberately not fatal when the directory can't be used: the containers run as a
    /// non-root user, so a directory which wasn't prepared in the image would otherwise make every
    /// page of the panel fail with an error as soon as a key is needed.
    /// </remarks>
    private static DataProtectionKeyStorageStatus ConfigureDataProtection(IServiceCollection services, IConfiguration configuration)
    {
        var keyPath = configuration["AdminPanel:Auth:DataProtectionKeyPath"] ?? "data-protection-keys";
        var directory = new DirectoryInfo(Path.Combine(Directory.GetCurrentDirectory(), keyPath));
        var dataProtection = services.AddDataProtection().SetApplicationName("MUnique.OpenMU.AdminPanel");

        try
        {
            directory.Create();

            // Creating an existing directory succeeds even without write access to it, so the
            // access is checked explicitly - a mounted volume may belong to another user.
            var probeFilePath = Path.Combine(directory.FullName, ".write-probe");
            File.WriteAllBytes(probeFilePath, Array.Empty<byte>());
            File.Delete(probeFilePath);

            dataProtection.PersistKeysToFileSystem(directory);
            return new DataProtectionKeyStorageStatus(directory.FullName, null);
        }
        catch (Exception ex)
        {
            return new DataProtectionKeyStorageStatus(directory.FullName, ex);
        }
    }

    private static void ApplyEnvironmentVariables(AdminPanelAuthOptions options)
    {
        var loginName = Environment.GetEnvironmentVariable(BootstrapUserVariableName);
        var password = Environment.GetEnvironmentVariable(BootstrapPasswordVariableName);
        if (string.IsNullOrWhiteSpace(loginName) || string.IsNullOrWhiteSpace(password))
        {
            return;
        }

        options.BootstrapUser = new BootstrapAdminUserOptions
        {
            LoginName = loginName,
            Password = password,
            AuthenticatorKey = Environment.GetEnvironmentVariable(BootstrapAuthenticatorKeyVariableName),
        };
    }
}
