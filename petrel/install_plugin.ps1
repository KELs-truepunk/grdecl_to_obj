# Устанавливает GrdeclPlugin в Petrel 2018.2 без Plugin Manager.
#
# Что делает:
#   1) распаковывает GrdeclPlugin.pip во временный каталог;
#   2) копирует DLL/манифест/Plugin.xml в <Petrel>\Extensions\GrdeclPlugin;
#   3) добавляет <Plugin> в PluginManagerSettings.xml (ProgramData), с бэкапом.
#
# Запускать в PowerShell от имени администратора, Petrel должен быть закрыт.
#
#   powershell -ExecutionPolicy Bypass -File C:\work\grdecl\petrel\install_plugin.ps1
#
# Параметры можно переопределить:
#   -PipPath D:\build\GrdeclPlugin.pip
#   -InstallDir "C:\work\grdecl\petrel\GrdeclPlugin\bin\x64\Release\GrdeclPlugin"
#
# Почему InstallDir по умолчанию НЕ в Petrel\Extensions: PluginPackager.exe
# отказывается собирать .pip, если такая же сборка уже лежит в Extensions и
# отличается от новой. Для разработки держим CodeBase вне каталога Petrel.
#
param(
    [string]$PetrelHome = "C:\Program Files\Schlumberger\Petrel 2018",
    [string]$PipPath    = "C:\work\grdecl\petrel\GrdeclPlugin\bin\x64\Release\GrdeclPlugin.pip",
    [string]$InstallDir = "C:\work\grdecl\petrel\GrdeclPlugin\bin\x64\Release\GrdeclPlugin",
    [string]$Settings   = "C:\ProgramData\Schlumberger\Petrel\2018\PluginManagerSettings.xml"
)

$ErrorActionPreference = "Stop"

function Fail($msg) { Write-Host "ОШИБКА: $msg" -ForegroundColor Red; exit 1 }

if (-not $InstallDir) {
    $InstallDir = Join-Path $PetrelHome "Extensions\GrdeclPlugin"
}

# 0. Права администратора (пишем в Program Files и ProgramData).
$identity  = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Fail "запусти PowerShell от имени администратора."
}

# 1. Проверки путей.
if (-not (Test-Path $PetrelHome)) { Fail "нет каталога Petrel: $PetrelHome" }
if (-not (Test-Path $PipPath))    { Fail "нет пакета: $PipPath (собери .pip через PluginPackager)" }
if (-not (Test-Path $Settings))   { Fail "нет $Settings" }

# 2. Бэкап настроек.
$stamp  = Get-Date -Format "yyyyMMdd-HHmmss"
$backup = "$Settings.bak-$stamp"
Copy-Item $Settings $backup
Write-Host "Бэкап: $backup"

# 3. Распаковка .pip (это zip) во временный каталог.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$tmp = Join-Path $env:TEMP ("grdecl_pip_" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $tmp | Out-Null

try {
    [System.IO.Compression.ZipFile]::ExtractToDirectory($PipPath, $tmp)

    $pluginXmlPath = Join-Path $tmp "Plugin.xml"
    if (-not (Test-Path $pluginXmlPath)) { Fail "в .pip нет Plugin.xml" }

    # 4. Копируем содержимое пакета в каталог расширения Petrel.
    New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
    Copy-Item (Join-Path $tmp "*") $InstallDir -Recurse -Force
    Write-Host "Файлы скопированы в: $InstallDir"
    Get-ChildItem $InstallDir | ForEach-Object {
        Write-Host ("  {0}  {1}" -f $_.Name, $_.Length)
    }

    # 5. Читаем Plugin.xml. Упаковщик кладёт <InstalledPlugins><Plugin>...
    [xml]$pluginDoc = Get-Content $pluginXmlPath -Raw
    $pluginNode =
        if ($pluginDoc.DocumentElement.Name -eq "Plugin") { $pluginDoc.DocumentElement }
        else { $pluginDoc.SelectSingleNode("//Plugin") }
    if (-not $pluginNode) { Fail "в Plugin.xml нет элемента <Plugin>" }

    $idNode = $pluginNode.SelectSingleNode("PluginId")
    if (-not $idNode) { Fail "в Plugin.xml нет <PluginId>" }
    $pluginId = $idNode.InnerText
    Write-Host "PluginId: $pluginId"

    # Trust: у GPM/RokDoc атрибут PublicKeyToken присутствует всегда.
    $trust = $pluginNode.SelectSingleNode("Trust")
    if ($trust -and -not $trust.HasAttribute("PublicKeyToken")) {
        $trust.SetAttribute("PublicKeyToken", "")
    }

    # CodeBase -> каталог, куда скопированы файлы (как у GPM/RokDoc).
    # Ставим перед StartMode, чтобы порядок элементов совпадал с записями Petrel.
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

    # StartMode/StartupAction, если упаковщик их не добавил.
    if (-not $startModeNode) {
        $node = $pluginDoc.CreateElement("StartMode"); $node.InnerText = "Startup"
        [void]$pluginNode.AppendChild($node)
    }
    if (-not $pluginNode.SelectSingleNode("StartupAction")) {
        $node = $pluginDoc.CreateElement("StartupAction"); $node.InnerText = "None"
        [void]$pluginNode.AppendChild($node)
    }

    # 6. Регистрируем в настройках, заменяя прежнюю запись с тем же PluginId.
    [xml]$settingsDoc = Get-Content $Settings -Raw
    $installed = $settingsDoc.SelectSingleNode("//InstalledPlugins")
    if (-not $installed) { Fail "в $Settings нет <InstalledPlugins>" }

    foreach ($old in @($installed.SelectNodes("Plugin"))) {
        $oldId = $old.SelectSingleNode("PluginId")
        if ($oldId -and $oldId.InnerText -eq $pluginId) {
            [void]$installed.RemoveChild($old)
            Write-Host "Старая запись $pluginId удалена."
        }
    }

    $imported = $settingsDoc.ImportNode($pluginNode, $true)
    [void]$installed.AppendChild($imported)
    $settingsDoc.Save($Settings)

    Write-Host ""
    Write-Host "OK: $pluginId зарегистрирован." -ForegroundColor Green
    Write-Host "Настройки: $Settings"
    Write-Host "Лог плагина после запуска: $env:TEMP\GrdeclPlugin.log"
    Write-Host "Открой Petrel -> View -> Windows (или меню Window) -> GRDECL."
    Write-Host ""
    Write-Host "Откат: copy `"$backup`" `"$Settings`""
}
finally {
    Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
