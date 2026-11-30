# Collects diagnostics for GrdeclPlugin loading in Petrel 2018.2.
#
# Run in a normal PowerShell (administrator not required):
#
#   powershell -ExecutionPolicy Bypass -File C:\work\grdecl\apps\petrel_plugin\diagnose_plugin.ps1
#
# Result: %USERPROFILE%\Desktop\grdecl_diag.txt
#
# If Petrel is running, the script also reports whether GrdeclPlugin.dll
# is loaded into the Petrel process.
#
param(
    [string]$PetrelHome = "C:\Program Files\Schlumberger\Petrel 2018",
    [string]$Out = "$env:USERPROFILE\Desktop\grdecl_diag.txt"
)

$ErrorActionPreference = "SilentlyContinue"
Remove-Item $Out -Force

function W($t) { $t | Out-File $Out -Append -Encoding utf8 }

function Dump-File($path, $maxBytes = 20000) {
    if (-not (Test-Path $path)) { W "<missing: $path>"; return }
    $len = (Get-Item $path).Length
    W ("--- {0}  ({1} bytes)" -f $path, $len)
    if ($len -gt $maxBytes) { W "<too big, skipped>"; return }
    Get-Content $path | ForEach-Object { W $_ }
}

W "== 1. GrdeclPlugin.log =="
Dump-File (Join-Path $env:TEMP "GrdeclPlugin.log")

W "`n== 2. Is Petrel running / is our DLL loaded =="
$petrel = Get-Process Petrel -ErrorAction SilentlyContinue
if (-not $petrel) {
    W "<Petrel is not running: start it, then run this script again>"
} else {
    W ("Petrel PID {0}, started {1}" -f $petrel.Id, $petrel.StartTime)
    $mods = $petrel.Modules
    W ("loaded modules: {0}" -f $mods.Count)
    foreach ($m in $mods) {
        if ($m.ModuleName -match "grdecl|Ocean" ) {
            W ("  {0}  {1}" -f $m.ModuleName, $m.FileName)
        }
    }
}

W "`n== 3. Plugin settings files =="
$machine = "C:\ProgramData\Schlumberger\Petrel\2018\PluginManagerSettings.xml"
$user    = "$env:APPDATA\Schlumberger\Petrel\2018\PluginManagerSettings.xml"

foreach ($f in @($machine, $user)) {
    W "`n--- $f"
    if (-not (Test-Path $f)) { W "<missing>"; continue }
    [xml]$x = Get-Content $f -Raw
    foreach ($p in $x.SelectNodes("//InstalledPlugins/Plugin")) {
        $n = $p.SelectSingleNode("Name")
        $i = $p.SelectSingleNode("PluginId")
        $c = $p.SelectSingleNode("CodeBase")
        $s = $p.SelectSingleNode("StartMode")
        W ("  Name={0} | Id={1} | StartMode={2} | CodeBase={3}" -f `
            $n.InnerText, $i.InnerText, $s.InnerText, $c.InnerText)
    }
    W ("  <InstalledPlugins> count = {0}" -f $x.SelectNodes("//InstalledPlugins/Plugin").Count)
}

W "`n== 4. Full user settings file =="
Dump-File $user

W "`n== 5. Our plugin folder =="
$dir = Join-Path $PetrelHome "Extensions\GrdeclPlugin"
Get-ChildItem $dir | ForEach-Object { W ("  {0}  {1}" -f $_.Name, $_.Length) }
W ""
Dump-File (Join-Path $dir "Plugin.xml")
W ""
Dump-File (Join-Path $dir "GrdeclPlugin_Manifest.xml")

W "`n== 6. Extensions\Manifests =="
$man = Join-Path $PetrelHome "Extensions\Manifests"
Get-ChildItem $man -Recurse | ForEach-Object { W ("  {0}  {1}" -f $_.FullName, $_.Length) }
Get-ChildItem $man -Recurse -Include *.xml,*.manifest | ForEach-Object {
    W ""
    Dump-File $_.FullName 6000
}

W "`n== 7. Plugin tooling in Petrel folder =="
Get-ChildItem $PetrelHome -Filter "*Plugin*" | ForEach-Object { W ("  {0}  {1}" -f $_.Name, $_.Length) }

W "`n== 8. Petrel.exe.config (plugin/security lines) =="
$cfg = Join-Path $PetrelHome "Petrel.exe.config"
if (Test-Path $cfg) {
    Select-String -Path $cfg -Pattern "plugin|security|trust|assembly" -Context 2,6 |
        ForEach-Object { W $_.ToString() }
} else {
    W "<missing>"
}

W "`n== 9. Registry: plugin / security settings =="
foreach ($root in @("HKCU:\Software\Schlumberger\Petrel\2018", "HKLM:\SOFTWARE\Schlumberger\Petrel\2018", "HKLM:\SOFTWARE\WOW6432Node\Schlumberger\Petrel\2018")) {
    if (-not (Test-Path $root)) { W "<no $root>"; continue }
    W "--- $root"
    Get-ChildItem $root -Recurse | ForEach-Object { W ("  key: " + $_.Name) }
    Get-ItemProperty $root | Out-String -Width 400 | ForEach-Object { W $_ }
}

W "`n== 10. PetrelConfiguration.xml (plugin/security lines) =="
$pc = "$env:APPDATA\Schlumberger\Petrel\2018\PetrelConfiguration.xml"
if (Test-Path $pc) {
    Select-String -Path $pc -Pattern "plugin|security|trust" -Context 1,3 |
        ForEach-Object { W $_.ToString() }
} else {
    W "<missing>"
}

W "`n== 11. OceanPetrel.log (last 80 lines) =="
$ocean = "$env:LOCALAPPDATA\Schlumberger\Petrel\2018\OceanPetrel.log"
if (Test-Path $ocean) {
    Get-Content $ocean -Tail 80 | ForEach-Object { W $_ }
} else {
    W "<missing: $ocean>"
}

W "`n== 11b. Local app data folder =="
Get-ChildItem "$env:LOCALAPPDATA\Schlumberger\Petrel\2018" |
    ForEach-Object { W ("  {0}  {1}" -f $_.Name, $_.Length) }

W "`n== 12. Application event log (2 days) =="
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; StartTime = (Get-Date).AddDays(-2) } |
    Where-Object { $_.ProviderName -match "\.NET Runtime|Application Error|Petrel" } |
    Select-Object -First 15 | ForEach-Object {
        W ("--- {0}  {1}  {2}" -f $_.TimeCreated, $_.ProviderName, $_.LevelDisplayName)
        W $_.Message
    }

W "`n== DONE =="
Write-Output "Saved: $Out"
