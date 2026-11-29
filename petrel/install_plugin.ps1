# Installs GrdeclPlugin into Petrel 2018.2 without the Plugin Manager.
#
# What it does:
#   1) extracts GrdeclPlugin.pip into a temp folder;
#   2) copies DLL / manifest / Plugin.xml into <Petrel>\Extensions\GrdeclPlugin;
#   3) registers the <Plugin> entry in BOTH plugin settings files:
#        - %APPDATA%\Schlumberger\Petrel\2018\PluginManagerSettings.xml   (per-user)
#        - C:\ProgramData\Schlumberger\Petrel\2018\PluginManagerSettings.xml (machine)
#      (backups are created, re-running is safe)
#
# Run in PowerShell as administrator, Petrel must be closed:
#
#   powershell -ExecutionPolicy Bypass -File C:\work\grdecl\petrel\install_plugin.ps1
#
# Parameters:
#   -PipPath  path to GrdeclPlugin.pip
#   -InstallDir  plugin folder (default <Petrel>\Extensions\GrdeclPlugin)
#
# Why Extensions: Petrel loads plug-ins only from its own Extensions folder.
# Before re-packing run petrel\package.cmd: it removes the installed copy,
# otherwise PluginPackager fails with
# "conflicts with the same library in .\Extensions\GrdeclPlugin".
#
param(
    [string]$PetrelHome    = "C:\Program Files\Schlumberger\Petrel 2018",
    [string]$PipPath       = "C:\work\grdecl\petrel\GrdeclPlugin\bin\x64\Release\GrdeclPlugin.pip",
    [string]$InstallDir    = "",
    [string]$MachineSettings = "C:\ProgramData\Schlumberger\Petrel\2018\PluginManagerSettings.xml",
    [string]$UserSettings    = "$env:APPDATA\Schlumberger\Petrel\2018\PluginManagerSettings.xml"
)

$ErrorActionPreference = "Stop"

function Fail($msg) { Write-Host "ERROR: $msg" -ForegroundColor Red; exit 1 }

if (-not $InstallDir) {
    $InstallDir = Join-Path $PetrelHome "Extensions\GrdeclPlugin"
}

# 0. Administrator rights (we write to Program Files and ProgramData).
$identity  = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Fail "run PowerShell as administrator."
}

# 1. Sanity checks.
if (-not (Test-Path $PetrelHome)) { Fail "Petrel folder not found: $PetrelHome" }
if (-not (Test-Path $PipPath))    { Fail "package not found: $PipPath (build it with PluginPackager)" }

# 2. Extract the .pip (a zip) into a temp folder.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$tmp = Join-Path $env:TEMP ("grdecl_pip_" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $tmp | Out-Null

function Register-Plugin($settingsPath, $pluginNode, $pluginId) {
    if (-not (Test-Path $settingsPath)) {
        $dir = Split-Path $settingsPath -Parent
        if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
        $skeleton = @"
<?xml version="1.0" encoding="utf-8"?>
<OceanApplicationShell>
  <ApplicationShell>
    <Name>Petrel</Name>
    <Version>2018.2 </Version>
    <InstallPath>$PetrelHome</InstallPath>
    <InstalledPlugins />
    <DefaultDirectory Name="Default" Location="$PetrelHome\Extensions" />
  </ApplicationShell>
</OceanApplicationShell>
"@
        Set-Content -Path $settingsPath -Value $skeleton -Encoding UTF8
        Write-Host "Created $settingsPath"
    }

    $stamp  = Get-Date -Format "yyyyMMdd-HHmmss"
    Copy-Item $settingsPath "$settingsPath.bak-$stamp"
    Write-Host "Backup: $settingsPath.bak-$stamp"

    [xml]$settingsDoc = Get-Content $settingsPath -Raw
    $installed = $settingsDoc.SelectSingleNode("//InstalledPlugins")
    if (-not $installed) { Fail "no <InstalledPlugins> in $settingsPath" }

    foreach ($old in @($installed.SelectNodes("Plugin"))) {
        $oldId = $old.SelectSingleNode("PluginId")
        if ($oldId -and $oldId.InnerText -eq $pluginId) {
            [void]$installed.RemoveChild($old)
            Write-Host "  removed old entry $pluginId"
        }
    }

    $imported = $settingsDoc.ImportNode($pluginNode, $true)
    [void]$installed.AppendChild($imported)
    $settingsDoc.Save($settingsPath)
    Write-Host "  registered $pluginId in $settingsPath"
}

try {
    [System.IO.Compression.ZipFile]::ExtractToDirectory($PipPath, $tmp)

    $pluginXmlPath = Join-Path $tmp "Plugin.xml"
    if (-not (Test-Path $pluginXmlPath)) { Fail "no Plugin.xml inside the .pip" }

    # 3. Copy the package into the Petrel Extensions folder.
    New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
    Copy-Item (Join-Path $tmp "*") $InstallDir -Recurse -Force
    Write-Host "Files copied to: $InstallDir"
    Get-ChildItem $InstallDir | ForEach-Object {
        Write-Host ("  {0}  {1}" -f $_.Name, $_.Length)
    }

    # 4. Read the <Plugin> node from Plugin.xml.
    [xml]$pluginDoc = Get-Content $pluginXmlPath -Raw
    $pluginNode =
        if ($pluginDoc.DocumentElement.Name -eq "Plugin") { $pluginDoc.DocumentElement }
        else { $pluginDoc.SelectSingleNode("//Plugin") }
    if (-not $pluginNode) { Fail "no <Plugin> element in Plugin.xml" }

    $idNode = $pluginNode.SelectSingleNode("PluginId")
    if (-not $idNode) { Fail "no <PluginId> in Plugin.xml" }
    $pluginId = $idNode.InnerText
    Write-Host "PluginId: $pluginId"

    # Trust: GPM/RokDoc always carry the PublicKeyToken attribute.
    $trust = $pluginNode.SelectSingleNode("Trust")
    if ($trust -and -not $trust.HasAttribute("PublicKeyToken")) {
        $trust.SetAttribute("PublicKeyToken", "")
    }

    # CodeBase -> folder we just copied the files to.
    $startModeNode = $pluginNode.SelectSingleNode("StartMode")
    $oldCodeBase = $pluginNode.SelectSingleNode("CodeBase")
    if ($oldCodeBase) { [void]$pluginNode.RemoveChild($oldCodeBase) }
    $codeBase = $pluginDoc.CreateElement("CodeBase")
    $codeBase.InnerText = (Resolve-Path $InstallDir).Path
    if ($startModeNode) {
        [void]$pluginNode.InsertBefore($codeBase, $startModeNode)
    } else {
        [void]$pluginNode.AppendChild($codeBase)
    }

    if (-not $startModeNode) {
        $node = $pluginDoc.CreateElement("StartMode"); $node.InnerText = "Startup"
        [void]$pluginNode.AppendChild($node)
    }
    if (-not $pluginNode.SelectSingleNode("StartupAction")) {
        $node = $pluginDoc.CreateElement("StartupAction"); $node.InnerText = "None"
        [void]$pluginNode.AppendChild($node)
    }

    # 5. Register in both settings files.
    Register-Plugin $UserSettings $pluginNode $pluginId
    Register-Plugin $MachineSettings $pluginNode $pluginId

    Write-Host ""
    Write-Host "OK: $pluginId registered." -ForegroundColor Green
    Write-Host "Start Petrel, then: View -> Windows (or Window menu) -> GRDECL."
    Write-Host "Plugin log: $env:TEMP\GrdeclPlugin.log"
    Write-Host ""
    Write-Host "If the window does not appear, check the Plug-in Manager security level:"
    Write-Host "  Petrel -> File -> System -> Plug-in Manager -> Security tab,"
    Write-Host "  allow unsigned / locally developed plug-ins."
}
finally {
    Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
