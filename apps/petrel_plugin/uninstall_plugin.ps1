# Uninstalls the GRDECL Ocean plugin from Petrel 2018.2.
# Called by installer\GrdeclPlugin.iss, but also usable directly:
#
#   powershell -ExecutionPolicy Bypass -File .\uninstall_plugin.ps1
#
# The plugin id is reported by PluginPackager as "//GrdeclPlugin/1.0.0".

param(
    [string]$PetrelHome = "C:\Program Files\Schlumberger\Petrel 2018",
    [string]$InstallDir = "",
    [string]$MachineSettings = "C:\ProgramData\Schlumberger\Petrel\2018\PluginManagerSettings.xml",
    [string]$UserSettings = "$env:APPDATA\Schlumberger\Petrel\2018\PluginManagerSettings.xml"
)

$ErrorActionPreference = "Stop"
$PluginId = "//GrdeclPlugin/1.0.0"

function Fail($msg) { Write-Host "ERROR: $msg" -ForegroundColor Red; exit 1 }

if (-not $InstallDir) {
    $InstallDir = Join-Path $PetrelHome "Extensions\GrdeclPlugin"
}

# Administrator rights are needed for Program Files and ProgramData.
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Fail "run PowerShell as administrator."
}

if (Get-Process Petrel -ErrorAction SilentlyContinue) {
    Fail "close Petrel before uninstalling the plugin."
}

function Unregister($settingsPath) {
    if (-not (Test-Path $settingsPath)) { return }
    [xml]$doc = Get-Content $settingsPath -Raw
    $installed = $doc.SelectSingleNode("//InstalledPlugins")
    if (-not $installed) { return }

    $removed = $false
    foreach ($old in @($installed.SelectNodes("Plugin"))) {
        $id = $old.SelectSingleNode("PluginId")
        if ($id -and $id.InnerText -eq $PluginId) {
            [void]$installed.RemoveChild($old)
            $removed = $true
        }
    }
    if ($removed) {
        Copy-Item $settingsPath "$settingsPath.bak-$(Get-Date -Format yyyyMMdd-HHmmss)"
        $doc.Save($settingsPath)
        Write-Host "Unregistered $PluginId from $settingsPath"
    }
}

if (Test-Path $InstallDir) {
    Remove-Item $InstallDir -Recurse -Force
    Write-Host "Removed $InstallDir"
}

Unregister $UserSettings
Unregister $MachineSettings

Write-Host "GRDECL plugin uninstalled." -ForegroundColor Green
