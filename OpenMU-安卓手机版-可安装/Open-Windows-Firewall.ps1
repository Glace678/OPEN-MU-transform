# param() MUST be the first statement in a PowerShell script; the previous
# version set $ErrorActionPreference above it, which made the parser fail before
# the firewall rule could ever be created (finding A-01).
param(
    [Alias('Force')]
    [switch]$AllowPublicNetwork
)

$ErrorActionPreference = 'Stop'
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]::new($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run this script from an Administrator PowerShell window.'
}

$ruleName = 'OpenMU Mobile LAN'
$mobilePorts = @('5080', '44405', '44406', '55901', '55902', '55980')

# P-04: keep exposure minimal -- Private profile + local subnet only. Refuse to
# install a rule that cannot apply while Windows labels every active network
# Public, unless the operator explicitly opts in via -AllowPublicNetwork (-Force).
# Get-NetConnectionProfile exposes the category as NetworkCategory; inspect all
# profiles because a multi-NIC host can have several interfaces at once.
$connectionProfiles = @(Get-NetConnectionProfile)
$privateProfile = $connectionProfiles |
    Where-Object { $_.NetworkCategory -eq 'Private' } |
    Select-Object -First 1
if ($null -eq $privateProfile) {
    $categories = if ($connectionProfiles.Count -gt 0) {
        ($connectionProfiles | ForEach-Object { "$($_.InterfaceAlias): $($_.NetworkCategory)" }) -join ', '
    } else {
        'none'
    }
    if (-not $AllowPublicNetwork) {
        throw ("No network interface is classified as Private ($categories). The mobile ports " +
            'stay firewalled. Set the relevant network to Private (Settings > Network > ' +
            'Properties > Private) and re-run, or pass -AllowPublicNetwork to opt in explicitly. ' +
            'Do not run on an untrusted public network.')
    }

    Write-Warning ("WARNING: no network interface is classified as Private ($categories). " +
        "The rule below allows inbound mobile ports ($($mobilePorts -join ',')) from LocalSubnet " +
        'on any network profile, so ANY device on the same Wi-Fi can reach them. Only continue ' +
        'on a trusted network you control.')
}

# F1 (M1-04 / M1-07): never default to the Any profile. The rule is scoped to the
# Private profile unless the operator explicitly passes -AllowPublicNetwork (-Force),
# and the remote address is always LocalSubnet (never Any).
$firewallProfile = if ($AllowPublicNetwork) { 'Any' } else { 'Private' }

# P-03: make the rule update transactional. Snapshot the existing rule set so that
# if New-NetFirewallRule fails after removal, we restore the previous rule instead
# of leaving the machine with no rule at all.
$existing = @(Get-NetFirewallRule -DisplayName $ruleName -ErrorAction SilentlyContinue)
$previousProfile = if ($existing.Count -gt 0) { $existing[0].Profile } else { 'Private' }
if (-not $previousProfile -or "$previousProfile" -eq 'NotConfigured') {
    $previousProfile = 'Private'
}

$removedExisting = $false
try {
    if ($existing.Count -gt 0) {
        $existing | Remove-NetFirewallRule
        $removedExisting = $true
    }
    $created = New-NetFirewallRule `
        -DisplayName $ruleName `
        -Direction Inbound `
        -Action Allow `
        -Protocol TCP `
        -LocalPort $mobilePorts `
        -RemoteAddress LocalSubnet `
        -Profile $firewallProfile
    if (-not $created) {
        throw "Failed to create firewall rule '$ruleName'."
    }
} catch {
    if ($removedExisting) {
        New-NetFirewallRule `
            -DisplayName $ruleName `
            -Direction Inbound `
            -Action Allow `
            -Protocol TCP `
            -LocalPort $mobilePorts `
            -RemoteAddress LocalSubnet `
            -Profile $previousProfile | Out-Null
        throw "Firewall rule update failed and the previous rule was restored: $($_.Exception.Message)"
    }
    throw "Firewall rule update failed: $($_.Exception.Message)"
}

if ($firewallProfile -eq 'Any') {
    Write-Output 'OpenMU mobile ports are allowed from the local subnet on any network profile (-AllowPublicNetwork).'
} else {
    Write-Output 'OpenMU mobile ports are allowed only from the local subnet on Private networks.'
}
