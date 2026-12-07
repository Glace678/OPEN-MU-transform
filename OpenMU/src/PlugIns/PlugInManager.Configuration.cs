// <copyright file="PlugInManager.Configuration.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Load stored configuration and authenticate external assemblies.
// Entry points: ConfigurePlugIn and the manager initialization path.
// Collaborators: The assembly registry, configuration events, and local integrity pins.
// Invariant: External assembly loading preserves the existing path and integrity rules.

namespace MUnique.OpenMU.PlugIns;

using System.IO;
using System.Reflection;
using Microsoft.Extensions.Logging;

/// <summary>
/// The manager for plugins.
/// </summary>
public partial class PlugInManager
{
    /// <summary>
    /// Configures the plugin.
    /// </summary>
    /// <param name="plugInId">The plugin identifier.</param>
    /// <param name="configuration">The configuration.</param>
    public void ConfigurePlugIn(Guid plugInId, PlugInConfiguration configuration)
    {
        if (this._knownPlugIns.TryGetValue(plugInId, out var plugInType))
        {
            this.ConfigurePlugIn(plugInType, configuration);
        }
    }

    private static bool IsWithinDirectory(string directory, string candidatePath)
    {
        var normalizedDirectory = directory.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)
            + Path.DirectorySeparatorChar;

        // XC-14: paths on Linux are case-sensitive -- OrdinalIgnoreCase there
        // would treat a differently-cased external path as inside the plugins
        // directory.
        var comparison = OperatingSystem.IsWindows()
            ? StringComparison.OrdinalIgnoreCase
            : StringComparison.Ordinal;
        return candidatePath.StartsWith(normalizedDirectory, comparison);
    }

    // XC-14: GetFullPath canonicalizes "."/".."/relative parts but does NOT
    // resolve symlinks (Linux) or junctions/reparse points (Windows). A
    // junction placed inside the plugins directory can therefore point at an
    // assembly outside it while still passing the prefix check. Resolve to the
    // final link target before comparing.
    private static string ResolveFinalPath(string path)
    {
        try
        {
            var target = TryResolveFinalLinkTarget(path);
            if (target is not null)
            {
                return Path.GetFullPath(target.FullName);
            }
        }
        catch
        {
            // Some reparse point variants make ResolveLinkTarget throw; fall
            // back to the non-resolved full path -- the prefix check still
            // applies.
        }

        return Path.GetFullPath(path);
    }

    private static FileSystemInfo? TryResolveFinalLinkTarget(string path)
    {
        if (File.Exists(path))
        {
            return File.ResolveLinkTarget(path, returnFinalTarget: true);
        }

        return Directory.Exists(path) ? Directory.ResolveLinkTarget(path, returnFinalTarget: true) : null;
    }

    private static string? TryReadSidecarHash(string assemblyPath)
    {
        var sidecar = assemblyPath + ".sha256";
        if (!File.Exists(sidecar))
        {
            return null;
        }

        var text = File.ReadAllText(sidecar);
        var hash = text.Split([' ', '\t', '\r', '\n'], StringSplitOptions.RemoveEmptyEntries).FirstOrDefault();
        return string.IsNullOrWhiteSpace(hash) ? null : hash.Trim();
    }

    private static string? TryReadHashesEntry(string pluginsRoot, string assemblyPath)
    {
        var hashesFile = Path.Combine(pluginsRoot, "hashes.txt");
        if (!File.Exists(hashesFile))
        {
            return null;
        }

        var relative = Path.GetRelativePath(pluginsRoot, assemblyPath).Replace('\\', '/');
        foreach (var line in File.ReadAllLines(hashesFile))
        {
            var parts = line.Split([' ', '\t'], StringSplitOptions.RemoveEmptyEntries);
            if (parts.Length >= 2 && parts[1].Replace('\\', '/').Equals(relative, StringComparison.OrdinalIgnoreCase))
            {
                return parts[0].Trim();
            }
        }

        return null;
    }

    /// <summary>
    /// Verifies the integrity of an external plugin assembly. An optional
    /// sidecar file "<paramref name="assemblyPath"/>.sha256" (or a per-file entry in
    /// an optional "plugins/hashes.txt": "&lt;hex-sha256&gt;  &lt;relative-file-name&gt;")
    /// pins the expected hash. When a pin exists, a missing/mismatched assembly is
    /// rejected. When no pin exists, the assembly is rejected by default (fail-closed);
    /// set OPENMU_ALLOW_UNPINNED_PLUGINS=true to override, because external plugins
    /// execute with full server privileges.
    /// </summary>
    private bool VerifyExternalAssemblyIntegrity(string pluginsRoot, string assemblyPath)
    {
        string? expectedHash = TryReadSidecarHash(assemblyPath) ?? TryReadHashesEntry(pluginsRoot, assemblyPath);
        if (expectedHash is null)
        {
            // Fail closed by default: external plugin assemblies run with full server privileges,
            // so an unpinned DLL must not be loaded. Operators who deliberately want to load an
            // unverified plugin may opt in by setting OPENMU_ALLOW_UNPINNED_PLUGINS=true.
            var allowUnpinned = Environment.GetEnvironmentVariable("OPENMU_ALLOW_UNPINNED_PLUGINS");
            if (string.Equals(allowUnpinned, "true", StringComparison.OrdinalIgnoreCase))
            {
                this._logger.LogWarning(
                    "Loading external plugin assembly '{Assembly}' without a SHA-256 integrity pin because "
                    + "OPENMU_ALLOW_UNPINNED_PLUGINS=true. Provide a .sha256 sidecar or a plugins/hashes.txt entry.",
                    Path.GetFileName(assemblyPath));
                return true;
            }

            this._logger.LogError(
                "Rejected external plugin assembly '{Assembly}': no SHA-256 integrity pin "
                + "(.sha256 sidecar or plugins/hashes.txt entry). Add a pin or set "
                + "OPENMU_ALLOW_UNPINNED_PLUGINS=true to override.",
                Path.GetFileName(assemblyPath));
            return false;
        }

        try
        {
            using var stream = File.OpenRead(assemblyPath);
            using var sha = System.Security.Cryptography.SHA256.Create();
            var actual = Convert.ToHexString(sha.ComputeHash(stream));
            if (!string.Equals(actual, expectedHash, StringComparison.OrdinalIgnoreCase))
            {
                this._logger.LogError(
                    "Rejected external plugin assembly '{Assembly}': "
                    + "SHA-256 mismatch (expected {Expected}, actual {Actual}).",
                    Path.GetFileName(assemblyPath),
                    expectedHash,
                    actual);
                return false;
            }

            return true;
        }
        catch (Exception e)
        {
            this._logger.LogError(
                e,
                "Could not verify integrity of external plugin assembly '{Assembly}'.",
                assemblyPath);
            return false;
        }
    }

    private void ReadConfiguration(PlugInConfiguration configuration, HashSet<string> loadedAssemblies)
    {
        if (!this._knownPlugIns.ContainsKey(configuration.TypeId))
        {
            if (!string.IsNullOrEmpty(configuration.ExternalAssemblyName)
                && !loadedAssemblies.Contains(configuration.ExternalAssemblyName.ToLowerInvariant()))
            {
                loadedAssemblies.Add(configuration.ExternalAssemblyName.ToLowerInvariant());

                if (!this.TryLoadConfiguredAssembly(configuration))
                {
                    return;
                }
            }
            else if (!string.IsNullOrEmpty(configuration.CustomPlugInSource))
            {
                this._logger.LogWarning(
                    "Custom plugin source found at plugin configuration: {Configuration}",
                    configuration);
                /* TODO: Implement code signing, if we really need this feature.
                Assembly customPlugInAssembly = this.CompileCustomPlugInAssembly(configuration);
                this.DiscoverAndRegisterPlugIns(customPlugInAssembly);*/
            }
            else
            {
                // nothing we can do
            }
        }

        if (this._knownPlugIns.TryGetValue(configuration.TypeId, out var plugInType))
        {
            if (!configuration.IsActive)
            {
                this.DeactivatePlugIn(plugInType);
            }

            this.ConfigurePlugIn(plugInType, configuration);

            // When the IsActive property changed, we activate/deactivate accordingly.
            // Currently, property changes are only fired for IsActive, so we don't need to check it.
            configuration.PropertyChanged += (_, args) =>
                this.OnConfigurationChanged(configuration, plugInType, args.PropertyName);
        }
        else
        {
            this._logger.LogWarning("Unknown plugin type for id {TypeId}", configuration.TypeId);
        }
    }

    private bool TryLoadConfiguredAssembly(PlugInConfiguration configuration)
    {
        try
        {
            var pluginsRoot = ResolveFinalPath(Path.GetFullPath("plugins"));
            var assemblyPath = ResolveFinalPath(Path.Combine(pluginsRoot, configuration.ExternalAssemblyName!));
            if (!IsWithinDirectory(pluginsRoot, assemblyPath))
            {
                this._logger.LogError(
                    "Rejected external plugin assembly '{ExternalAssemblyName}': "
                    + "it resolves outside the plugins directory.",
                    configuration.ExternalAssemblyName);
                return false;
            }

            if (!this.VerifyExternalAssemblyIntegrity(pluginsRoot, assemblyPath))
            {
                return false;
            }

            this.DiscoverAndRegisterPlugIns(Assembly.LoadFile(assemblyPath));
            return true;
        }
        catch (Exception ex)
        {
            this._logger.LogError(
                ex,
                "Error while loading external plugin assembly {ExternalAssemblyName} for plugin {TypeId}.",
                configuration.ExternalAssemblyName,
                configuration.TypeId);
            return false;
        }
    }

    private void OnConfigurationChanged(PlugInConfiguration configuration, Type plugInType, string? propertyName)
    {
        if (propertyName == nameof(PlugInConfiguration.IsActive))
        {
            if (configuration.IsActive)
            {
                this.ActivatePlugIn(plugInType);
                this.ConfigurePlugIn(plugInType, configuration);
            }
            else
            {
                this.DeactivatePlugIn(plugInType);
            }
        }

        if (propertyName == nameof(PlugInConfiguration.CustomConfiguration))
        {
            this.ConfigurePlugIn(plugInType, configuration);
        }
    }

    private void ConfigurePlugIn(Type plugInType, PlugInConfiguration configuration)
    {
        var args = new PlugInConfigurationChangedEventArgs(plugInType, configuration);
        this.PlugInConfigurationChanged?.Invoke(this, args);
    }
}
