// <copyright file="Extensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Dapr.Common;

using System.Text.Json.Serialization;
using System.Threading;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Http;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Dapr.Common.HealthChecks;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx.Synchronous;
using OpenTelemetry.Exporter;
using OpenTelemetry.Metrics;
using Prometheus;
using Serilog;
using Serilog.Debugging;
using Serilog.Events;
using Serilog.Filters;
using Serilog.Sinks.Grafana.Loki;

/// <summary>
/// Common extensions for the building of daprized services.
/// </summary>
public static class Extensions
{
    /// <summary>
    /// Adds the <see cref="PersistenceContextProvider"/>.
    /// </summary>
    /// <param name="services">The service collection.</param>
    /// <param name="publishConfigChanges">If set to <c>true</c>, configuration changes are published to other Dapr services.</param>
    /// <returns>The modified service collection.</returns>
    [Obsolete("Use AddPersistenceProvider")]
    public static IServiceCollection AddPeristenceProvider(this IServiceCollection services, bool publishConfigChanges = false)
        => AddPersistenceProvider(services, publishConfigChanges);

    /// <summary>
    /// Adds the <see cref="PersistenceContextProvider"/>.
    /// </summary>
    /// <param name="services">The service collection.</param>
    /// <param name="publishConfigChanges">If set to <c>true</c>, configuration changes are published to other Dapr services.</param>
    /// <returns>The modified service collection.</returns>
    public static IServiceCollection AddPersistenceProvider(this IServiceCollection services, bool publishConfigChanges = false)
    {
        services.AddSingleton<IConfigurationChangeListener, ConfigurationChangeListener>();
        if (publishConfigChanges)
        {
            services.AddSingleton<IConfigurationChangePublisher, ConfigurationChangePublisher>();
        }
        else
        {
            services.AddSingleton(e => IConfigurationChangePublisher.None);
        }

        return services
            .AddSingleton<IMigratableDatabaseContextProvider, PersistenceContextProvider>()
            .AddSingleton(s => (PersistenceContextProvider)s.GetService<IMigratableDatabaseContextProvider>()!)
            .AddSingleton(s => (IPersistenceContextProvider)s.GetService<IMigratableDatabaseContextProvider>()!)
            .AddSingleton(s => new Lazy<IPersistenceContextProvider>(s.GetRequiredService<IPersistenceContextProvider>))
            .AddDatabaseHealthCheck();
    }

    /// <summary>
    /// Adds the plug in manager.
    /// </summary>
    /// <param name="services">The service collection.</param>
    /// <param name="plugInConfigurations">The plug in configurations.</param>
    /// <returns>The modified service collection.</returns>
    public static IServiceCollection AddPlugInManager(this IServiceCollection services,
        ICollection<PlugInConfiguration> plugInConfigurations)
    {
        return services
            .AddSingleton(plugInConfigurations)
            .AddSingleton<PlugInManager>()
            .AddTransient<ReferenceHandler, ByDataSourceReferenceHandler>(provider =>
            {
                var persistenceContextProvider = provider.GetService<IPersistenceContextProvider>();
                var logger = provider.GetService<ILogger<GameConfigurationDataSource>>()!;
                var dataSource = new GameConfigurationDataSource(logger, persistenceContextProvider!);

                // Before the installation through the admin panel, the database (or even its users)
                // and the game configuration may not exist yet. As the handler is transient,
                // the data source is loaded as soon as the configuration exists.
                try
                {
                    using var configurationContext = persistenceContextProvider!.CreateNewConfigurationContext();
                    var configId = configurationContext.GetDefaultGameConfigurationIdAsync(default).AsTask().WaitAndUnwrapException();
                    if (configId is { } gameConfigurationId)
                    {
                        dataSource.GetOwnerAsync(gameConfigurationId).AsTask().WaitAndUnwrapException();
                    }
                }
                catch (Exception ex)
                {
                    logger.LogDebug(ex, "The game configuration couldn't be loaded, probably because the database isn't installed yet.");
                }

                var referenceHandler = new ByDataSourceReferenceHandler(dataSource);
                return referenceHandler;
            });
    }

    /// <summary>
    /// Tries to load the plug in configurations.
    /// </summary>
    /// <param name="serviceProvider">The service provider.</param>
    /// <param name="plugInConfigurations">The list of plug in configurations, where the loaded configurations will be added.</param>
    public static async ValueTask TryLoadPlugInConfigurationsAsync(this IServiceProvider serviceProvider,
        List<PlugInConfiguration> plugInConfigurations)
    {
        if (serviceProvider.GetService<IMigratableDatabaseContextProvider>() is not { } persistenceContextProvider)
        {
            throw new Exception($"{nameof(IPersistenceContextProvider)} not registered.");
        }

        try
        {
            using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(10));
            if (!await persistenceContextProvider.CanConnectToDatabaseAsync(cts.Token).ConfigureAwait(false)
                || !await persistenceContextProvider.DatabaseExistsAsync(cts.Token).ConfigureAwait(false))
            {
                return;
            }

            using var context = persistenceContextProvider.CreateNewTypedContext(typeof(PlugInConfiguration), false);
            var configs = await context.GetAsync<PlugInConfiguration>().ConfigureAwait(false);
            plugInConfigurations.AddRange(configs);
        }
        catch
        {
            // If we can't load it yet, because the database is not initialized, we just return
        }
    }

    /// <summary>
    /// Adds a persistent object as singleton to the services.
    /// </summary>
    /// <typeparam name="T">The base type of the persistent object.</typeparam>
    /// <param name="services">The service collection.</param>
    /// <param name="predicate">The predicate to select actual object.</param>
    /// <returns>The modified service collection.</returns>
    public static IServiceCollection AddPersistentSingleton<T>(this IServiceCollection services, Func<T, bool>? predicate = null)
        where T : class
    {
        return services.AddPersistentSingleton<T, T>(predicate);
    }

    /// <summary>
    /// Adds the persistent object as singleton to the services.
    /// </summary>
    /// <typeparam name="TTarget">The target, exposed type of the persistent object, usually an interface.</typeparam>
    /// <typeparam name="TActual">The actual base type of the persistent object.</typeparam>
    /// <param name="services">The service collection.</param>
    /// <param name="predicate">The predicate to select the actual object.</param>
    /// <returns>The modified service collection.</returns>
    public static IServiceCollection AddPersistentSingleton<TTarget, TActual>(this IServiceCollection services,
        Func<TActual, bool>? predicate = null)
        where TActual : class, TTarget
        where TTarget : class
    {
        return services.AddSingleton(s =>
        {
            if (s.GetService<IPersistenceContextProvider>() is not { } persistenceContextProvider)
            {
                throw new Exception($"{nameof(IPersistenceContextProvider)} not registered.");
            }

            using var context = persistenceContextProvider.CreateNewConfigurationContext();
            var objects = context.GetAsync<TActual>().AsTask().WaitAndUnwrapException();
            return (TTarget)objects.First(predicate ?? (_ => true))!;
        });
    }

    /// <summary>
    /// Adds the <see cref="ManagableServerRegistry"/> to the services.
    /// </summary>
    /// <param name="services">The service collection.</param>
    /// <returns>The modified service collection.</returns>
    public static IServiceCollection AddManageableServerRegistry(this IServiceCollection services)
    {
        services.AddSingleton<ManagableServerRegistry>()
            .AddSingleton<IServerProvider>(s => s.GetService<ManagableServerRegistry>()!);
        return services;
    }

    /// <summary>
    /// Publishes the server to other daprized services by registering a <see cref="ManagableServerStatePublisher"/>.
    /// </summary>
    /// <typeparam name="TServer">The type of the server.</typeparam>
    /// <param name="services">The service collection.</param>
    /// <returns>The modified service collection.</returns>
    public static IServiceCollection PublishManageableServer<TServer>(this IServiceCollection services)
        where TServer : IManageableServer
    {
        services.AddSingleton<IManageableServer>(s => s.GetService<TServer>()!)
            .AddHostedService<ManagableServerStatePublisher>()
            .AddControllers().AddApplicationPart(typeof(ManageableServerController).Assembly);

        return services;
    }

    /// <summary>
    /// Configures the usage of logging to loki.
    /// </summary>
    /// <param name="builder">The web application builder.</param>
    /// <param name="serviceName">Name of the service.</param>
    /// <returns>The configured web application builder.</returns>
    public static WebApplicationBuilder UseLoki(this WebApplicationBuilder builder, string serviceName)
    {
        // We just want to transmit some static labels, as suggested in the best practice in the Loki documentation
        var includeLabels = new[] { "Account", "Character", "Connection", "ServiceName", "SourceContext" };

        var logger = new LoggerConfiguration()
            .MinimumLevel.Debug()
            .Enrich.WithProperty("ServiceName", serviceName)
            .Enrich.FromLogContext()
            .WriteTo
            .GrafanaLoki(
                uri: "http://loki:3100",
                propertiesAsLabels: includeLabels)
            .WriteTo
            .Console(LogEventLevel.Information)
            .Filter.ByExcluding(Matching.FromSource("Microsoft")) // We don't want all of the ASP.NET logging, because that really keeps loki and the console pretty busy
            .CreateLogger();

        SelfLog.Enable(Console.Error);

        builder.Host.ConfigureLogging((_, loggingBuilder) => loggingBuilder.ClearProviders());
        builder.Host.UseSerilog(logger);
        return builder;
    }

    /// <summary>
    /// Adds the open telemetry metrics.
    /// </summary>
    /// <param name="builder">The web application builder.</param>
    /// <param name="registry">The registry.</param>
    /// <returns>The configured web application builder.</returns>
    public static WebApplicationBuilder AddOpenTelemetryMetrics(this WebApplicationBuilder builder, MetricsRegistry registry)
    {
        builder.Services.AddOpenTelemetry()
            .WithMetrics(x =>
            {
                x.AddMeter(registry.Meters.ToArray());
                x.AddPrometheusExporter();
                x.AddOtlpExporter();
            });
        builder.Services.AddHealthChecks().ForwardToPrometheus();
        builder.Services.AddDaprServiceHealthChecks();

        return builder;
    }

    /// <summary>
    /// Builds and configures the web application.
    /// </summary>
    /// <param name="builder">The builder.</param>
    /// <param name="addBlazor">If set to <c>true</c>, it configures the application to provide a blazor server app.</param>
    /// <returns>The built and configured web application.</returns>
    public static WebApplication BuildAndConfigure(this WebApplicationBuilder builder, bool addBlazor = false,
        bool internalTokenGate = true, IReadOnlyCollection<string>? internalTokenPaths = null)
    {
        var pathBase = Environment.GetEnvironmentVariable("PATH_BASE");
        var useReverseProxy = !string.IsNullOrWhiteSpace(pathBase);

        if (useReverseProxy)
        {
            // Trust scheme/host from private ranges so reverse-proxied URLs render accurately,
            // while X-Forwarded-For is only trusted from explicitly configured OPENMU_TRUSTED_PROXIES
            // (never arbitrary RFC1918 peers, preventing loopback spoofing).
            var trustedProxiesRaw = Environment.GetEnvironmentVariable("OPENMU_TRUSTED_PROXIES");
            builder.Services.Configure<Microsoft.AspNetCore.Builder.ForwardedHeadersOptions>(options =>
            {
                options.ForwardedHeaders = Microsoft.AspNetCore.HttpOverrides.ForwardedHeaders.XForwardedProto
                    | Microsoft.AspNetCore.HttpOverrides.ForwardedHeaders.XForwardedHost;

                if (!string.IsNullOrWhiteSpace(trustedProxiesRaw))
                {
                    options.ForwardedHeaders |= Microsoft.AspNetCore.HttpOverrides.ForwardedHeaders.XForwardedFor;
                    foreach (var token in trustedProxiesRaw.Split([',', ';'],
                        StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
                    {
                        var slashIndex = token.IndexOf('/', StringComparison.Ordinal);
                        if (slashIndex > 0
                            && System.Net.IPAddress.TryParse(token.AsSpan(0, slashIndex), out var networkIp)
                            && int.TryParse(token.AsSpan(slashIndex + 1), out var prefixLength))
                        {
                            options.KnownNetworks.Add(new Microsoft.AspNetCore.HttpOverrides.IPNetwork(networkIp, prefixLength));
                        }
                        else if (System.Net.IPAddress.TryParse(token, out var proxyIp))
                        {
                            options.KnownProxies.Add(proxyIp);
                        }
                    }
                }
                else
                {
                    options.KnownNetworks.Add(new Microsoft.AspNetCore.HttpOverrides.IPNetwork(System.Net.IPAddress.Parse("10.0.0.0"), 8));
                    options.KnownNetworks.Add(new Microsoft.AspNetCore.HttpOverrides.IPNetwork(
                        System.Net.IPAddress.Parse("172.16.0.0"), 12));
                    options.KnownNetworks.Add(new Microsoft.AspNetCore.HttpOverrides.IPNetwork(
                        System.Net.IPAddress.Parse("192.168.0.0"), 16));
                }
            });
        }

        var app = builder.Build();

        app.Use(async (context, next) =>
        {
            if (context.Connection.RemoteIpAddress is { } rawPeerIp)
            {
                context.Items[DaprEndpointSecurity.RawPeerIpItemKey] = rawPeerIp;
            }

            await next().ConfigureAwait(false);
        });

        if (useReverseProxy)
        {
            app.UsePathBase(pathBase!.TrimEnd('/'));
            app.UseForwardedHeaders();
        }

        app.ConfigureDaprService(addBlazor, internalTokenGate, internalTokenPaths);
        app.MapPrometheusScrapingEndpoint();

        return app;
    }

    /// <summary>
    /// Configures the web application as dapr service.
    /// </summary>
    /// <param name="app">The application.</param>
    /// <param name="addBlazor">If set to <c>true</c>, it configures the application to provide a blazor server app.</param>
    /// <returns>The configured web application.</returns>
    public static WebApplication ConfigureDaprService(this WebApplication app, bool addBlazor = false,
        bool internalTokenGate = true, IReadOnlyCollection<string>? internalTokenPaths = null)
    {
        if (app.Environment.IsDevelopment())
        {
            app.UseSwagger();
            app.UseSwaggerUI();
        }

        app.UseRouting();

        var appApiToken = Environment.GetEnvironmentVariable(DaprEndpointSecurity.TokenEnvironmentVariable);
        if (string.IsNullOrEmpty(appApiToken))
        {
            if (!DaprEndpointSecurity.AllowLoopbackWithoutToken())
            {
                // Fail-closed: production deployments must configure APP_API_TOKEN and start daprd
                // with the matching --app-api-token. Trusting "loopback only" is too weak once the
                // 8080 port is reachable on the container bridge.
                throw new InvalidOperationException(
                    "Dapr 服务缺少 APP_API_TOKEN。生产环境下必须为每个服务配置 APP_API_TOKEN，并让 daprd 使用相同的 --app-api-token 启动；" +
                    "若确为本地开发，可设置环境变量 OPENMU_DAPR_ALLOW_NO_TOKEN=1 显式放行 loopback（仅限开发）。");
            }

            app.Logger.LogWarning("Dapr 服务未配置 APP_API_TOKEN，当前仅在显式开发模式下放行 loopback 调用；生产部署必须配置 APP_API_TOKEN。");
        }

        if (!internalTokenGate)
        {
            // Browser-facing hosts (the admin panel) are protected by the cookie session and the
            // role policies instead. The internal token gate would reject every request which
            // arrives through the reverse proxy before the cookie authentication ever runs.
            app.UseCloudEvents();
            app.MapControllers();
            app.MapSubscribeHandler();
            app.MapDaprServiceHealthChecks();
            return app;
        }

        app.Use(async (context, next) =>
        {
            // Health probes and the metrics scrape endpoint are infrastructure concerns reachable
            // from the local container orchestrator; they never carry admin/game data.
            var path = context.Request.Path;
            var isInfrastructure = path.StartsWithSegments("/health") || path.StartsWithSegments("/metrics");

            // Gate every non-[AllowAnonymous] endpoint — MVC controllers AND Razor component
            // endpoints (Blazor pages / interactive circuits) — on loopback or a valid app API
            // token. Previously only MVC controller actions were checked, which left the Razor
            // live-map pages reachable through the reverse proxy without authorization. Endpoints
            // which must be public (e.g. server info) opt out with [AllowAnonymous].
            var isGatedInternalPath = internalTokenPaths is null
                || internalTokenPaths.Any(gatedPath => path.StartsWithSegments(gatedPath));
            if (!isInfrastructure
                && isGatedInternalPath
                && DaprEndpointSecurity.RequiresAuthorization(context)
                && !DaprEndpointSecurity.IsAuthorized(context, appApiToken))
            {
                context.Response.StatusCode = StatusCodes.Status401Unauthorized;
                return;
            }

            await next().ConfigureAwait(false);
        });

        app.UseCloudEvents();
        app.MapControllers();
        app.MapSubscribeHandler();
        app.MapDaprServiceHealthChecks();

        return app;
    }

    /// <summary>
    /// Waits for the completion of outstanding database updates.
    /// </summary>
    /// <param name="app">The application.</param>
    public static async Task WaitForUpdatedDatabaseAsync(this WebApplication app)
    {
        await app.WaitForDatabaseConnectionInitializationAsync().ConfigureAwait(false);
        await app.Services.GetService<PersistenceContextProvider>()!
            .WaitForUpdatedDatabaseAsync()
            .ConfigureAwait(false);
    }

    /// <summary>
    /// Waits for database connection (settings) initialization.
    /// </summary>
    /// <param name="app">The application.</param>
    public static async Task WaitForDatabaseConnectionInitializationAsync(this WebApplication app)
    {
        await app.Services.GetService<IDatabaseConnectionSettingProvider>()!
            .InitializeAsync(default)
            .ConfigureAwait(false);
    }

    /// <summary>
    /// Waits for the database secrets to be loaded and then for the database to be up-to-date.
    /// This is intended to be called from <see cref="Microsoft.Extensions.Hosting.IHostedLifecycleService.StartedAsync"/>
    /// which is called after the web server has already started, breaking the circular dependency where:
    /// the Dapr sidecar needs the app HTTP API to be up before it initializes its secret store,
    /// but the app needs Dapr secrets to connect to the database.
    /// </summary>
    /// <param name="serviceProvider">The service provider.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    public static async Task WaitForDatabaseInitializationAsync(this IServiceProvider serviceProvider,
        CancellationToken cancellationToken = default)
    {
        var dbConnectionProvider = serviceProvider.GetRequiredService<IDatabaseConnectionSettingProvider>();
        var initTask = dbConnectionProvider.Initialization ?? dbConnectionProvider.InitializeAsync(cancellationToken);
        await initTask.WaitAsync(cancellationToken).ConfigureAwait(false);

        await serviceProvider.GetRequiredService<PersistenceContextProvider>()
            .WaitForUpdatedDatabaseAsync(cancellationToken)
            .ConfigureAwait(false);
    }

    /// <summary>
    /// Adds the ip resolver to the collection, depending on the command line arguments
    /// and the <see cref="SystemConfiguration"/> in the database.
    /// </summary>
    /// <param name="serviceCollection">The service collection.</param>
    /// <param name="args">The arguments.</param>
    /// <returns>The <paramref name="serviceCollection"/>.</returns>
    public static IServiceCollection AddIpResolver(this IServiceCollection serviceCollection, string[] args)
    {
        return serviceCollection.AddSingleton(serviceProvider =>
        {
            (IpResolverType IpResolver, string? IpResolverParameter)? settings = default;
            try
            {
                var persistenceContextProvider = serviceProvider.GetService<IPersistenceContextProvider>()
                    ?? throw new Exception($"{nameof(IPersistenceContextProvider)} not registered.");
                using var context = persistenceContextProvider.CreateNewTypedContext(typeof(SystemConfiguration), false);

                // TODO: this may lead to a deadlock?
                var configuration = context.GetAsync<SystemConfiguration>().AsTask().WaitAndUnwrapException().FirstOrDefault();
                if (configuration is not null)
                {
                    settings = (configuration.IpResolver, configuration.IpResolverParameter);
                }
            }
            catch (Exception ex)
            {
                serviceProvider.GetService<ILogger<IIpAddressResolver>>()?.LogError(ex,
                    "Unexpected error when trying to load the system configuration during ip resolver creation.");
            }

            return IpAddressResolverFactory.CreateIpResolver(args, settings, serviceProvider.GetService<ILoggerFactory>()!);
        });
    }
}
