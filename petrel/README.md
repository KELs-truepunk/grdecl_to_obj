# Плагин Petrel 2018.2 (Ocean) — GRDECL → STL

Статус: ядро, standalone-харнесс и `.pip` собраны на Windows VM.
Плагин устанавливается в Petrel через `petrel/install_plugin.ps1`; осталось
проверить появление окна в Petrel.

## Проверенное окружение

- Petrel 2018.2, build `18.2.0.5333`,
  `C:\Program Files\Schlumberger\Petrel 2018`.
- Ocean-сборки: `Public\Slb.Ocean.*.dll` (отдельный Ocean SDK не нужен).
- Целевой .NET: **v4.7.2**. Petrel.exe собран под v4.6.1, но targeting pack
  v4.6.1 на VM неполный (MSB3644), а рантайм — .NET 4.8; сборка под 4.7.2
  корректно грузится в Petrel.
- VS 2022 Build Tools 17.14, MSVC 19.44 x64, MSBuild 17.14, CMake 4.5.1.

## Состав

- `GrdeclPlugin/NativeCore.cs` — P/Invoke в `grdecl_core.dll` (x64, cdecl),
  включая callback прогресса/отмены.
- `GrdeclPlugin/GrdeclPanel.cs` — панель: deck, свойство, код, параметры печати,
  кнопки «Построить», «Отмена» и «Сохранить STL», прогрессбар, лог.
- `GrdeclPlugin/MeshPreview.cs` — 3D-превью меша (GDI+, вращение мышью).
- `GrdeclPlugin/GrdeclWindow.cs` — dockable-окно Petrel (`ToggleWindow`),
  внутри — `GrdeclPanel`.
- `GrdeclPlugin/GrdeclModule.cs` — Ocean-модуль (`PetrelModule`); в `OnLoad`
  добавляет `ToggleWindowManifest` в `ModuleManifest` — Petrel сам регистрирует
  окно на фазах Initialize / Integrate / IntegratePresentation.
- `GrdeclPlugin/PluginEntity.cs` — метаданные плагина для `Plugin.xml`
  (`Slb.Ocean.Core.Plugin`).
- `GrdeclPlugin/PluginLog.cs` — лог в `%TEMP%\GrdeclPlugin.log` (диагностика
  загрузки модуля и создания панели).
- `GrdeclPlugin/Program.cs` — standalone-харнесс без Petrel (без `OCEAN_SDK`).

## Сборка ядра (Windows, MSVC x64)

```bat
cmake -S . -B build-win -A x64 -DGRDECL_BUILD_GUI=OFF
cmake --build build-win --config Release --target grdecl_core_shared grdecl_cli
dumpbin /exports build-win\Release\grdecl_core.dll
```

Результат: `build-win/Release/grdecl_core.dll`. DLL экспортирует 5 символов:

- `grdecl_build_print_mesh`
- `grdecl_find_property_file`
- `grdecl_free_mesh`
- `grdecl_last_error`
- `grdecl_write_stl`

Структура `GrdeclPrintOptionsC` и C#-тип `NativeCore.PrintOptions` должны совпадать:
поля `layer_pitch_mm`, `progress`, `user_data` добавлены в конец. `progress` —
указатель на `int (double fraction, const char* stage, void* user_data)`;
возврат `0` отменяет сборку, C API возвращает `0` с ошибкой `cancelled`.

## Standalone-харнесс (без Petrel)

```bat
msbuild petrel\GrdeclPlugin\GrdeclPlugin.csproj /p:Configuration=Release /p:Platform=x64
copy /Y build-win\Release\grdecl_core.dll petrel\GrdeclPlugin\bin\x64\Release\
petrel\GrdeclPlugin\bin\x64\Release\GrdeclPlugin.exe
```

## Сборка Ocean-плагина

```bat
msbuild petrel\GrdeclPlugin\GrdeclPlugin.csproj ^
  /p:Configuration=Release /p:Platform=x64 /p:OceanBuild=true
```

- `PetrelHome` по умолчанию `C:\Program Files\Schlumberger\Petrel 2018`;
  при другом пути: `/p:PetrelHome=D:\...\Petrel 2018`.
- Ссылки на `Slb.Ocean.*` идут из `Public` с `Private=false` — в плагин их
  копировать нельзя.
- Результат: `petrel\GrdeclPlugin\bin\x64\Release\GrdeclPlugin.dll`.
  Рядом положить `grdecl_core.dll`.

## Упаковка `.pip`

`.pip` — это zip: `Plugin.xml` + `<Assembly>_Manifest.xml` + DLL.
Упаковщик ищет DLL **внутри папки с именем сборки**, поэтому сначала
раскладываем файлы:

```bat
cd petrel\GrdeclPlugin\bin\x64\Release
mkdir GrdeclPlugin
copy /Y GrdeclPlugin.dll GrdeclPlugin\
copy /Y grdecl_core.dll GrdeclPlugin\
"C:\Program Files\Schlumberger\Petrel 2018\PluginPackager.exe" ^
  /p GrdeclPlugin\GrdeclPlugin.dll GrdeclPlugin.pip ^
  "C:\Program Files\Schlumberger\Petrel 2018\Petrel.exe"
```

Ожидаемый вывод: `Added plug-in GRDECL print, Id ://GrdeclPlugin/1.0.0.`
Предупреждения про `api-ms-win-crt-*` безобидны (UCRT есть в Windows 10/11).

Справка: `PluginPackager.exe /h` (`/p` pack, `/g` meta, `/m` merge).

## Установка в Petrel (без Plugin Manager)

`PluginPackager.exe /m` на этой VM не находит путь назначения, поэтому
используем скрипт: он распаковывает `.pip`, кладёт файлы в
`<Petrel>\Extensions\GrdeclPlugin` и регистрирует плагин в
`C:\ProgramData\Schlumberger\Petrel\2018\PluginManagerSettings.xml`
(с бэкапом, повторный запуск безопасен).

> Важно: Petrel грузит плагины только из своего каталога `Extensions`.
> При этом `PluginPackager.exe` **не собирает** `.pip`, если такая же сборка
> уже лежит в `Extensions` и отличается от новой. Поэтому для пересборки
> используй `petrel\package.cmd` — он сам удаляет старую установленную копию
> перед упаковкой.

Полный цикл пересборки:

```cmd
C:\work\grdecl\petrel\package.cmd
powershell -ExecutionPolicy Bypass -File C:\work\grdecl\petrel\install_plugin.ps1
```

`package.cmd` требует консоль администратора (удаляет папку в Program Files);
Petrel должен быть закрыт.

Параметры установщика: `-PipPath`, `-InstallDir`, `-PetrelHome`, `-Settings`.

После запуска Petrel открой **View → Windows** (или меню **Window**) → `GRDECL`
(пункт может называться `GrdeclPrintWindow` — это `ToggleWindowManifest.Id`).
Если окна нет, смотри лог:

```bat
type %TEMP%\GrdeclPlugin.log
```

Откат: в каталоге настроек рядом лежит `PluginManagerSettings.xml.bak-<дата>`.

## Проверка

- Standalone: `ach/ach.GRDECL`, свойство подставится автоматически
  (`ach/paramaters/sat_zones.GRDECL`, keyword `FLUIDS`), код `5`, «Построить» →
  211 664 треугольника, «Сохранить STL».
- В Petrel: окно `GRDECL` должно появиться в меню Window / View → Windows.
  Лог загрузки: `%TEMP%\GrdeclPlugin.log`.

## Известные ограничения

- Чтение grid/property напрямую из data model Petrel не реализовано:
  плагин работает с файлами `.GRDECL` на диске.
- Кнопка на ribbon пока не добавлена: нужен `CommandManifest` + `ICommandManager`;
  окно открывается через меню Window.
- `ToggleWindowTypeSupport`: `All = 0`, `Some = 1`, `None = 2` (проверено по IL);
  используется `All` — окно доступно всегда.
