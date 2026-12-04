param([string]$LocalizationDirectory = (Join-Path $PSScriptRoot "..\..\src\Localization"))
$ErrorActionPreference = "Stop"
# Checks the actual in-game font pack instead of font files from untracked external Data.
$checker = Join-Path $PSScriptRoot "..\fonts\check_coverage.py"
if (Get-Command python3 -ErrorAction SilentlyContinue) {
    & python3 $checker --locales $LocalizationDirectory --language zh-CN
} else {
    & python $checker --locales $LocalizationDirectory --language zh-CN
}
if ($LASTEXITCODE -ne 0) { throw "MU Grid 16 glyph coverage failed." }
