<#
.SYNOPSIS
    EasyDesk Windows Host & EasyTier Background Service Manager.
    Invoked by the NSIS installer or elevated from the EasyDesk Qt6 GUI.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("install-easytier", "stop-easytier", "configure-host", "uninstall")]
    [string]$Action,

    [string]$VpsUrl = "",
    [string]$NetworkName = "",
    [string]$NetworkSecret = "",
    [string]$Hostname = $env:COMPUTERNAME,
    [string]$BinDir = $PSScriptRoot,
    [string]$HostUser = "easydesk",
    [string]$HostPass = "",
    [int]$RpcPort = 15898
)

$ErrorActionPreference = "Stop"

$TaskName = "EasyDesk-EasyTier"
$DataDir = Join-Path $env:ProgramData "EasyDesk"
$ConfigPath = Join-Path $DataDir "easytier.toml"
$FwRulePrefix = "EasyDesk-Host"

function Ensure-Admin {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]$identity
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw "Administrator privileges are required."
    }
}

function Normalize-VpsUrl([string]$Url) {
    $u = $Url.Trim()
    if (-not $u) { return "" }
    if ($u -notmatch "^[a-zA-Z0-9]+://") {
        $u = "tcp://$u"
    }
    if ($u -notmatch ":\d+(/.*)?$") {
        $u = "${u}:11010"
    }
    return $u
}

function Escape-Toml([string]$Value) {
    return $Value.Replace("\", "\\").Replace('"', '\"')
}

function Stop-EasyTierTask {
    $existing = Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue
    if ($existing) {
        Stop-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue
    }
    # Only stop EasyDesk's isolated easydesk-et-core process; never touch pre-existing easytier-core!
    Get-Process -Name "easydesk-et-core" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
}

function Install-EasyTierService {
    Ensure-Admin
    if (-not $NetworkName -or -not $NetworkSecret) {
        throw "NetworkName and NetworkSecret are required."
    }

    $etCore = Join-Path $BinDir "easydesk-et-core.exe"
    if (-not (Test-Path $etCore)) {
        $etCore = Join-Path $BinDir "easytier-core.exe"
    }
    if (-not (Test-Path $etCore)) {
        $etCore = Join-Path (Split-Path $BinDir -Parent) "easydesk-et-core.exe"
    }
    if (-not (Test-Path $etCore)) {
        throw "easydesk-et-core.exe / easytier-core.exe not found near $BinDir"
    }

    if (-not (Test-Path $DataDir)) {
        New-Item -ItemType Directory -Path $DataDir -Force | Out-Null
    }

    $normVps = Normalize-VpsUrl $VpsUrl
    $peerBlock = ""
    if ($normVps) {
        $peerBlock = @"
[[peer]]
uri = "$(Escape-Toml $normVps)"
"@
    }

    $toml = @"
instance_name = "easydesk"
hostname = "$(Escape-Toml $Hostname)"
dhcp = true
rpc_portal = "127.0.0.1:$RpcPort"
listeners = [
    "tcp://0.0.0.0:0",
    "udp://0.0.0.0:0"
]

[network_identity]
network_name = "$(Escape-Toml $NetworkName)"
network_secret = "$(Escape-Toml $NetworkSecret)"

$peerBlock

[flags]
dev_name = "easydesk0"
latency_first = true
"@

    [System.IO.File]::WriteAllText($ConfigPath, $toml, (New-Object System.Text.UTF8Encoding($false)))

    # Restrict config ACL to SYSTEM + Administrators only
    icacls $ConfigPath /inheritance:r /grant:r "SYSTEM:(F)" "Administrators:(F)" | Out-Null

    Stop-EasyTierTask

    $actionObj = New-ScheduledTaskAction -Execute $etCore -Argument "--rpc-portal 127.0.0.1:$RpcPort --config-file `"$ConfigPath`"" -WorkingDirectory (Split-Path $etCore -Parent)
    $triggerObj = New-ScheduledTaskTrigger -AtStartup
    $principalObj = New-ScheduledTaskPrincipal -UserId "NT AUTHORITY\SYSTEM" -LogonType ServiceAccount -RunLevel Highest
    $settingsObj = New-ScheduledTaskSettingsSet `
        -AllowStartIfOnBatteries `
        -DontStopIfGoingOnBatteries `
        -ExecutionTimeLimit ([TimeSpan]::Zero) `
        -RestartCount 999 `
        -RestartInterval (New-TimeSpan -Seconds 10) `
        -MultipleInstances IgnoreNew `
        -StartWhenAvailable

    Register-ScheduledTask -TaskName $TaskName -Action $actionObj -Trigger $triggerObj -Principal $principalObj -Settings $settingsObj -Force | Out-Null
    Start-ScheduledTask -TaskName $TaskName
    Write-Output "OK: EasyTier SYSTEM service started ($ConfigPath)"
}

function Find-HostInstall {
    $candidates = @(
        @{ Name = "Apollo";   Exe = "$env:ProgramFiles\Apollo\apollo.exe";     Svc = "ApolloService";   CfgDir = "$env:ProgramFiles\Apollo\config";   CfgFile = "sunshine.conf" },
        @{ Name = "Apollo";   Exe = "$env:ProgramFiles\Apollo\sunshine.exe";   Svc = "ApolloService";   CfgDir = "$env:ProgramFiles\Apollo\config";   CfgFile = "sunshine.conf" },
        @{ Name = "Sunshine"; Exe = "$env:ProgramFiles\Sunshine\sunshine.exe"; Svc = "SunshineService"; CfgDir = "$env:ProgramFiles\Sunshine\config"; CfgFile = "sunshine.conf" }
    )
    foreach ($c in $candidates) {
        if (Test-Path $c.Exe) {
            return $c
        }
    }
    return $null
}

function Configure-HostService {
    Ensure-Admin
    if (-not $HostPass) {
        throw "HostPass is required."
    }

    $hostApp = Find-HostInstall
    if (-not $hostApp) {
        Write-Warning "Neither Apollo nor Sunshine is installed in Program Files."
        return
    }

    # Ensure config allows LAN/EasyTier virtual subnet API access (for silent /api/pin pairing)
    if (-not (Test-Path $hostApp.CfgDir)) {
        New-Item -ItemType Directory -Path $hostApp.CfgDir -Force | Out-Null
    }
    $confPath = Join-Path $hostApp.CfgDir $hostApp.CfgFile
    $lines = @()
    if (Test-Path $confPath) {
        $lines = Get-Content -Path $confPath -Encoding UTF8
    }

    $updatedOrigin = $false
    $updatedName = $false
    $newLines = foreach ($line in $lines) {
        if ($line -match "^\s*origin_web_ui_allowed\s*=") {
            $updatedOrigin = $true
            "origin_web_ui_allowed = lan"
        } elseif ($line -match "^\s*sunshine_name\s*=") {
            $updatedName = $true
            "sunshine_name = $Hostname"
        } else {
            $line
        }
    }
    if (-not $updatedOrigin) { $newLines += "origin_web_ui_allowed = lan" }
    if (-not $updatedName)   { $newLines += "sunshine_name = $Hostname" }
    [System.IO.File]::WriteAllLines($confPath, [string[]]$newLines, (New-Object System.Text.UTF8Encoding($false)))

    # Set credentials via CLI
    $svc = Get-Service -Name $hostApp.Svc -ErrorAction SilentlyContinue
    if ($svc -and $svc.Status -eq "Running") {
        Stop-Service -Name $hostApp.Svc -Force -ErrorAction SilentlyContinue
        Start-Sleep -Seconds 1
    }

    & $hostApp.Exe --creds $HostUser $HostPass | Out-Null

    if ($svc) {
        Set-Service -Name $hostApp.Svc -StartupType Automatic -ErrorAction SilentlyContinue
        Start-Service -Name $hostApp.Svc -ErrorAction SilentlyContinue
    }

    # Allow Apollo/Sunshine ports over EasyTier private range (10.126.126.0/24 & 10.144.0.0/16)
    Get-NetFirewallRule -DisplayName "$FwRulePrefix*" -ErrorAction SilentlyContinue | Remove-NetFirewallRule -ErrorAction SilentlyContinue
    New-NetFirewallRule -DisplayName "$FwRulePrefix-TCP" -Direction Inbound -Action Allow -Protocol TCP -LocalPort 47984-48010 -RemoteAddress "10.0.0.0/8" -Profile Any | Out-Null
    New-NetFirewallRule -DisplayName "$FwRulePrefix-UDP" -Direction Inbound -Action Allow -Protocol UDP -LocalPort 47998-48010 -RemoteAddress "10.0.0.0/8" -Profile Any | Out-Null

    Write-Output "OK: $($hostApp.Name) configured and restarted."
}

switch ($Action) {
    "install-easytier" { Install-EasyTierService }
    "stop-easytier"    { Ensure-Admin; Stop-EasyTierTask; Write-Output "OK: EasyTier stopped." }
    "configure-host"   { Configure-HostService }
    "uninstall" {
        Ensure-Admin
        Stop-EasyTierTask
        Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false -ErrorAction SilentlyContinue
        Get-NetFirewallRule -DisplayName "$FwRulePrefix*" -ErrorAction SilentlyContinue | Remove-NetFirewallRule -ErrorAction SilentlyContinue
        Remove-Item -Path $DataDir -Recurse -Force -ErrorAction SilentlyContinue
        Write-Output "OK: EasyDesk background services cleaned up."
    }
}
