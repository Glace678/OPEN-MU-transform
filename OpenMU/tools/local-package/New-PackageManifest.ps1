param(
    [Parameter(Mandatory = $true)]
    [string]$PackageRoot,

    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[0-9]+\.[0-9]+\.[0-9]+(?:\.[0-9]+)?(?:-[0-9A-Za-z.-]+)?$')]
    [string]$Version,

    [Parameter(Mandatory = $true)]
    [string]$PostgreSqlVersion,

    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[0-9A-Fa-f]{64}$')]
    [string]$PostgreSqlArchiveSha256,

    [Parameter(Mandatory = $true)]
    [ValidatePattern('^https://get\.enterprisedb\.com/postgresql/.+\.zip$')]
    [string]$PostgreSqlSourceUrl
)

$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($PackageRoot)
$manifestPath = Join-Path $root 'manifest.json'
$signaturePath = $manifestPath + '.sig'
$signer = Join-Path $PSScriptRoot '..\ManifestSigner\Sign-Manifest.ps1'
$requiresSignature = Test-Path -LiteralPath $signaturePath -PathType Leaf
$hasSigningKey = -not [string]::IsNullOrWhiteSpace($env:OPENMU_MANIFEST_SIGNING_KEY)
if ($requiresSignature -and -not $hasSigningKey) {
    throw "Existing package is signed ($signaturePath), but OPENMU_MANIFEST_SIGNING_KEY is not set. Refusing to overwrite manifest.json without re-signing."
}
if ($hasSigningKey) {
    if (-not (Test-Path -LiteralPath $env:OPENMU_MANIFEST_SIGNING_KEY -PathType Leaf)) {
        throw "OPENMU_MANIFEST_SIGNING_KEY does not exist: $($env:OPENMU_MANIFEST_SIGNING_KEY)"
    }
    if (-not (Test-Path -LiteralPath $signer -PathType Leaf)) {
        throw "Manifest signer script not found: $signer"
    }
}

$excludedFiles = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
[void]$excludedFiles.Add([IO.Path]::GetFullPath((Join-Path $root 'App\Game\config.ini')))
$excludedRoots = @(
    [IO.Path]::GetFullPath((Join-Path $root 'Data\PostgreSQL')),
    [IO.Path]::GetFullPath((Join-Path $root 'Data\Keys')),
    [IO.Path]::GetFullPath((Join-Path $root 'Data\Logs')),
    [IO.Path]::GetFullPath((Join-Path $root 'Data\Backups'))
)

$files = Get-ChildItem -LiteralPath $root -File -Recurse | Where-Object {
    $fullName = $_.FullName
    $name = $_.Name
    $fullName -ne $manifestPath -and
    $fullName -ne $signaturePath -and
    -not $name.StartsWith('manifest.json.', [StringComparison]::OrdinalIgnoreCase) -and
    -not $excludedFiles.Contains($fullName) -and
    -not ($excludedRoots | Where-Object { $fullName.StartsWith($_ + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase) })
} | Sort-Object FullName | ForEach-Object {
    [ordered]@{
        path = [IO.Path]::GetRelativePath($root, $_.FullName).Replace('\', '/')
        size = $_.Length
        sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
    }
}

$manifest = [ordered]@{
    formatVersion = 1
    version = $Version
    generatedAtUtc = [DateTime]::UtcNow.ToString('O')
    components = [ordered]@{
        postgresql = [ordered]@{
            version = $PostgreSqlVersion
            archiveSha256 = $PostgreSqlArchiveSha256.ToUpperInvariant()
            sourceUrl = $PostgreSqlSourceUrl
        }
    }
    files = @($files)
}

# F5 (W2-01): detached signature over manifest.json. Write and sign via temporary
# files before replacing the live manifest so a signed package never ends up with
# a mismatched manifest.json / manifest.json.sig pair.
$tmpManifestPath = $manifestPath + '.tmp'
$tmpSignaturePath = $tmpManifestPath + '.sig'
try {
    $manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $tmpManifestPath -Encoding utf8NoBOM
    if ($hasSigningKey) {
        if (Test-Path -LiteralPath $tmpSignaturePath) {
            Remove-Item -LiteralPath $tmpSignaturePath -Force
        }
        & $signer -ManifestPath $tmpManifestPath -PrivateKeyXmlPath $env:OPENMU_MANIFEST_SIGNING_KEY | Out-Null
        if (-not (Test-Path -LiteralPath $tmpSignaturePath -PathType Leaf)) {
            throw "manifest signing failed: $manifestPath"
        }
    }
    else {
        Write-Warning "OPENMU_MANIFEST_SIGNING_KEY not set; manifest.json is UNSIGNED. Distribution builds must set it."
    }

    Move-Item -LiteralPath $tmpManifestPath -Destination $manifestPath -Force
    if ($hasSigningKey) {
        Move-Item -LiteralPath $tmpSignaturePath -Destination $signaturePath -Force
    }
}
catch {
    foreach ($leftover in @($tmpManifestPath, $tmpSignaturePath)) {
        if (Test-Path -LiteralPath $leftover) {
            Remove-Item -LiteralPath $leftover -Force -ErrorAction SilentlyContinue
        }
    }
    throw
}

Write-Output $manifestPath
