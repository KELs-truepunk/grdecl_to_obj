# Собирает диагностику загрузки GrdeclPlugin в Petrel 2018.2.
# Запускать в обычном PowerShell (администратор не нужен):
#
#   powershell -ExecutionPolicy Bypass -File C:\work\grdecl\petrel\diagnose_plugin.ps1
#
# Результат: %USERPROFILE%\Desktop\grdecl_diag.txt
#
param(
    [string]$PetrelHome = "C:\Program Files\Schlumberger\Petrel 2018",
    [string]$Out = "$env:USERPROFILE\Desktop\grdecl_diag.txt"
)

$ErrorActionPreference = "SilentlyContinue"
Remove-Item $Out -Force

function W($t) { $t | Out-File $Out -Append -Encoding utf8 }

W "== GrdeclPlugin.log =="
$log = Join-Path $env:TEMP "GrdeclPlugin.log"
if (Test-Path $log) {
    Get-Content $log | ForEach-Object { W $_ }
} else {
    W "<нет файла: $log>"
}

W "`n== Запись в ProgramData =="
$settings = "C:\ProgramData\Schlumberger\Petrel\2018\PluginManagerSettings.xml"
if (Test-Path $settings) {
    [xml]$x = Get-Content $settings -Raw
    foreach ($n in $x.SelectNodes("//Plugin")) {
        if ($n.PluginId -like "*Grdecl*") { W $n.OuterXml }
    }
} else {
    W "<нет $settings>"
}

W "`n== Запись в AppData =="
$app = "$env:APPDATA\Schlumberger\Petrel\2018\PluginManagerSettings.xml"
if (Test-Path $app) {
    Get-Content $app | ForEach-Object { W $_ }
} else {
    W "<нет>"
}

W "`n== Файлы плагина (CodeBase) =="
$dir = "C:\work\grdecl\petrel\GrdeclPlugin\bin\x64\Release\GrdeclPlugin"
if (Test-Path $dir) {
    Get-ChildItem $dir | ForEach-Object { W ("{0}  {1}" -f $_.Name, $_.Length) }
} else {
    W "<нет $dir>"
}

W "`n== Extensions =="
Get-ChildItem "$PetrelHome\Extensions" -Directory | ForEach-Object { W $_.FullName }

W "`n== Petrel logs (последние 2 дня) =="
foreach ($root in @("$env:LOCALAPPDATA\Schlumberger", "$env:APPDATA\Schlumberger", "C:\ProgramData\Schlumberger")) {
    if (-not (Test-Path $root)) { continue }
    Get-ChildItem $root -Recurse -Depth 5 -File -Include *.log,*.txt |
        Where-Object { $_.LastWriteTime -gt (Get-Date).AddDays(-2) } |
        Select-Object -First 15 | ForEach-Object {
            W ("--- " + $_.FullName)
            Select-String -Path $_.FullName -Pattern "Grdecl|Plugin|Exception|Error" |
                Select-Object -First 50 | ForEach-Object { W $_.Line }
        }
}

W "`n== DONE =="
Write-Output "Saved: $Out"
