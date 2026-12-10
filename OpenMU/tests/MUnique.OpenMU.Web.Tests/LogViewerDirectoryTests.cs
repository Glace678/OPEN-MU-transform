// <copyright file="LogViewerDirectoryTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Web.Tests;

using System.IO;
using System.Security.Claims;
using Bunit;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Components.Web;
using Microsoft.AspNetCore.Http;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.FileProviders;
using Microsoft.Extensions.Hosting;
using MUnique.OpenMU.Persistence.AdminAuth;
using MUnique.OpenMU.Web.AdminPanel;
using MUnique.OpenMU.Web.AdminPanel.Pages;
using MUnique.OpenMU.Web.Shared.Services;

/// <summary>Exercises the log viewer and authorized static file middleware on private test directories.</summary>
[TestFixture]
[NonParallelizable]
public class LogViewerDirectoryTests
{
    private const string LogDirectoryVariable = "OPENMU_LOG_DIRECTORY";
    private const string LogFileName = "server-log.txt";
    private const string LogContents = "test log line from the configured root";
    private DirectoryInfo _sandbox = null!;
    private string _previousWorkingDirectory = null!;
    private string? _previousLogDirectory;

    /// <summary>Isolates the environment and working directory used by each host.</summary>
    [SetUp]
    public void SetUp()
    {
        this._previousWorkingDirectory = Directory.GetCurrentDirectory();
        this._previousLogDirectory = Environment.GetEnvironmentVariable(LogDirectoryVariable);
        this._sandbox = Directory.CreateTempSubdirectory("openmu-log-viewer-");
        Directory.SetCurrentDirectory(this._sandbox.FullName);
    }

    /// <summary>Restores process settings, then deletes only the test-owned directory.</summary>
    [TearDown]
    public void TearDown()
    {
        Directory.SetCurrentDirectory(this._previousWorkingDirectory);
        Environment.SetEnvironmentVariable(LogDirectoryVariable, this._previousLogDirectory);
        this._sandbox.Delete(recursive: true);
    }

    /// <summary>Both registrations share one root for viewing and downloading logs.</summary>
    /// <param name="standalone">Whether to register the standalone Startup services instead of AddAdminPanel.</param>
    /// <param name="directoryMode">The kind of configured directory to exercise.</param>
    [TestCase(false, "default")]
    [TestCase(false, "whitespace")]
    [TestCase(false, "relative")]
    [TestCase(false, "absolute")]
    [TestCase(true, "default")]
    [TestCase(true, "whitespace")]
    [TestCase(true, "relative")]
    [TestCase(true, "absolute")]
    public async Task ViewerAndAuthorizedDownloadShareStartupDirectoryAsync(bool standalone, string directoryMode)
    {
        var expectedDirectory = this.ConfigureLogDirectory(directoryMode);
        await using var host = this.CreateHost(standalone);
        var pipeline = BuildLogPipeline(host);
        var provider = GetProvider(host);
        Assert.That(Path.TrimEndingDirectorySeparator(provider.Root), Is.EqualTo(expectedDirectory));
        Assert.That(Directory.Exists(expectedDirectory), Is.True, "The existing host contract creates the directory.");
        this.WriteLogFixtures(expectedDirectory);

        // Environment changes after mounting the HTTP provider require a host restart, not a page refresh.
        var otherRoot = Directory.CreateDirectory(Path.Combine(this._sandbox.FullName, "not-mounted")).FullName;
        File.WriteAllText(Path.Combine(otherRoot, "not-mounted.txt"), "never served by this host");
        Environment.SetEnvironmentVariable(LogDirectoryVariable, otherRoot);

        using var context = CreateViewer(provider);
        var page = context.Render<LogFiles>();
        var link = page.Find("a[download]");
        Assert.That(link.GetAttribute("href"), Is.EqualTo($"logs/{LogFileName}"));
        Assert.That(page.FindAll("tbody tr"), Has.Count.EqualTo(1));
        await page.Find("tbody button").ClickAsync(new MouseEventArgs()).ConfigureAwait(false);
        Assert.That(page.Find("#log-terminal").TextContent, Does.Contain(LogContents));

        var path = "/" + link.GetAttribute("href");
        var download = await DownloadAsync(host, pipeline, path, AdminRoles.Administrator).ConfigureAwait(false);
        Assert.That(download, Is.EqualTo((StatusCodes.Status200OK, LogContents)));
        var other = await DownloadAsync(host, pipeline, "/logs/not-mounted.txt", AdminRoles.Administrator)
            .ConfigureAwait(false);
        Assert.That(other, Is.EqualTo((StatusCodes.Status404NotFound, string.Empty)));
        await AssertProtectedAsync(host, pipeline, path).ConfigureAwait(false);
        Assert.That(GetProvider(host), Is.SameAs(provider));
    }

    /// <summary>The launcher's .log file is visible without changing the HTTP content-type policy.</summary>
    [Test]
    public async Task PackagedLogCanBeViewedWithoutWideningDownloadsAsync()
    {
        const string launcherFileName = "openmu.log";
        var expectedDirectory = this.ConfigureLogDirectory("absolute");
        await using var host = this.CreateHost(false);
        var pipeline = BuildLogPipeline(host);
        File.WriteAllText(Path.Combine(expectedDirectory, launcherFileName), LogContents);
        using var context = CreateViewer(GetProvider(host));
        var page = context.Render<LogFiles>();
        var path = "/" + page.Find("a[download]").GetAttribute("href");
        Assert.That(path, Is.EqualTo($"/logs/{launcherFileName}"));
        await page.Find("tbody button").ClickAsync(new MouseEventArgs()).ConfigureAwait(false);
        Assert.That(page.Find("#log-terminal").TextContent, Does.Contain(LogContents));
        var download = await DownloadAsync(host, pipeline, path, AdminRoles.Administrator).ConfigureAwait(false);
        Assert.That(download, Is.EqualTo((StatusCodes.Status404NotFound, string.Empty)));
    }

    /// <summary>An unusable configured path fails startup without exposing fallback files.</summary>
    /// <param name="standalone">Whether to use the standalone service registration.</param>
    [TestCase(false)]
    [TestCase(true)]
    public async Task InvalidConfiguredDirectoryDoesNotFallBackAsync(bool standalone)
    {
        var filePath = Path.Combine(this._sandbox.FullName, "regular-file.txt");
        File.WriteAllText(filePath, "not a directory");
        Environment.SetEnvironmentVariable(LogDirectoryVariable, filePath);
        await using var host = this.CreateHost(standalone);

        Assert.Catch<IOException>(() => BuildLogPipeline(host));
        Assert.That(Directory.Exists(Path.Combine(this._sandbox.FullName, "logs")), Is.False);
    }

    /// <summary>The host disposes a real provider once; a Blazor circuit only borrows it.</summary>
    [Test]
    public async Task ProviderIsDisposedByHostNotViewerAsync()
    {
        var provider = new TrackedProvider(this._sandbox.FullName);
        var host = this.CreateHost(false, services => services.AddKeyedSingleton<PhysicalFileProvider>(
            WebApplicationExtensions.LogFileProviderServiceKey, (_, _) => provider));
        try
        {
            var pipeline = BuildLogPipeline(host);
            File.WriteAllText(Path.Combine(this._sandbox.FullName, LogFileName), LogContents);
            using (var context = CreateViewer(GetProvider(host)))
            {
                Assert.That(context.Render<LogFiles>().FindAll("tbody tr"), Has.Count.EqualTo(1));
            }

            Assert.That(provider.DisposalCount, Is.Zero);
            var afterViewer = await DownloadAsync(host, pipeline, $"/logs/{LogFileName}", AdminRoles.Administrator)
                .ConfigureAwait(false);
            Assert.That(afterViewer, Is.EqualTo((StatusCodes.Status200OK, LogContents)));
        }
        finally
        {
            await host.DisposeAsync().ConfigureAwait(false);
        }

        Assert.That(provider.DisposalCount, Is.EqualTo(1));
    }

    private static PhysicalFileProvider GetProvider(WebApplication host)
        => host.Services.GetRequiredKeyedService<PhysicalFileProvider>(
            WebApplicationExtensions.LogFileProviderServiceKey);

    private static BunitContext CreateViewer(PhysicalFileProvider provider)
    {
        var context = new BunitContext();
        context.JSInterop.Mode = JSRuntimeMode.Loose;
        context.Services.AddLogging();
        context.Services.AddScoped<NavigationHistory>();
        context.Services.AddKeyedSingleton(WebApplicationExtensions.LogFileProviderServiceKey, provider);
        return context;
    }

    private static RequestDelegate BuildLogPipeline(WebApplication host)
    {
        var builder = new ApplicationBuilder(host.Services);
        builder.UseAdminLogFiles();
        return builder.Build();
    }

    private static async Task AssertProtectedAsync(WebApplication host, RequestDelegate pipeline, string path)
    {
        var anonymous = await DownloadAsync(host, pipeline, path, null).ConfigureAwait(false);
        var viewer = await DownloadAsync(host, pipeline, path, AdminRoles.Viewer).ConfigureAwait(false);
        Assert.That(anonymous, Is.EqualTo((StatusCodes.Status302Found, string.Empty)));
        Assert.That(viewer, Is.EqualTo((StatusCodes.Status302Found, string.Empty)));
    }

    private static async Task<(int Status, string Body)> DownloadAsync(
        WebApplication host,
        RequestDelegate pipeline,
        string path,
        string? role)
    {
        await using var scope = host.Services.CreateAsyncScope();
        var identity = role is not null
            ? new ClaimsIdentity([new Claim(ClaimTypes.Role, role)], "TestSession")
            : new ClaimsIdentity();
        var request = new DefaultHttpContext { RequestServices = scope.ServiceProvider, User = new(identity) };
        request.Request.Method = HttpMethods.Get;
        request.Request.Scheme = "http";
        request.Request.Host = new HostString("localhost");
        request.Request.Path = path;
        using var writer = new MemoryStream();
        request.Response.Body = writer;
        await pipeline(request).ConfigureAwait(false);
        return (request.Response.StatusCode, Encoding.UTF8.GetString(writer.ToArray()));
    }

    private string ConfigureLogDirectory(string mode)
    {
        var baseName = mode is "default" or "whitespace" ? "logs" : "configured-logs";
        var expected = Path.Combine(this._sandbox.FullName, baseName);
        var setting = mode switch
        {
            "default" => null,
            "whitespace" => "  ",
            "relative" => baseName,
            "absolute" => expected,
            _ => throw new ArgumentOutOfRangeException(nameof(mode)),
        };
        Environment.SetEnvironmentVariable(LogDirectoryVariable, setting);
        return expected;
    }

    private void WriteLogFixtures(string expectedDirectory)
    {
        File.WriteAllText(Path.Combine(expectedDirectory, LogFileName), LogContents);
        var nestedDirectory = Directory.CreateDirectory(Path.Combine(expectedDirectory, "rotated"));
        File.WriteAllText(Path.Combine(nestedDirectory.FullName, "nested.txt"), "not a top-level log file");
        var defaultDirectory = Path.Combine(this._sandbox.FullName, "logs");
        if (expectedDirectory != defaultDirectory)
        {
            Directory.CreateDirectory(defaultDirectory);
            File.WriteAllText(Path.Combine(defaultDirectory, LogFileName), "wrong default-directory content");
        }
    }

    private WebApplication CreateHost(bool standalone, Action<IServiceCollection>? configure = null)
    {
        var contentRoot = Directory.CreateDirectory(Path.Combine(this._sandbox.FullName, "content-root"));
        var builder = WebApplication.CreateBuilder(new WebApplicationOptions
        {
            ContentRootPath = contentRoot.FullName,
            EnvironmentName = Environments.Production,
        });

        // Data-protection writes stay inside the fixture; no production configuration or logs are read.
        builder.Configuration.Sources.Clear();
        builder.Configuration.AddInMemoryCollection(new Dictionary<string, string?>
        {
            ["AdminPanel:Auth:DataProtectionKeyPath"] = Path.Combine(this._sandbox.FullName, "keys"),
        });
        if (standalone)
        {
            new Startup(builder.Configuration).ConfigureServices(builder.Services);
        }
        else
        {
            builder.AddAdminPanel();
        }

        configure?.Invoke(builder.Services);
        return builder.Build();
    }

    private sealed class TrackedProvider(string root) : PhysicalFileProvider(root)
    {
        public int DisposalCount { get; private set; }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                this.DisposalCount++;
            }

            base.Dispose(disposing);
        }
    }
}
