# Плагин Petrel 2018.2 (Ocean) — GRDECL → STL/OBJ/PLY/VTK/VTU

Статус: ядро, standalone-харнесс, `.pip` и установка в Petrel работают.
Плагин загружается в Petrel 2018.2, dockable-панель `GRDECL` открывается через
**View → Window**.

## Проверенное окружение

- Petrel 2018.2, build `18.2.0.5333` (`Build 277161`),
  `C:\Program Files\Schlumberger\Petrel 2018`.
- Ocean-сборки: `Public\Slb.Ocean.*.dll` (отдельный Ocean SDK не нужен).
- Целевой .NET: **v4.7.2**. Petrel.exe собран под v4.6.1, но targeting pack
  v4.6.1 на VM неполный (MSB3644), а рантайм — .NET 4.8; сборка под 4.7.2
  корректно грузится в Petrel.
- VS 2022 Build Tools 17.14, MSVC 19.44 x64, MSBuild 17.14, CMake 4.5.1.
- Windows 10 x64 (VM под QEMU/KVM).

### Что выяснено про загрузку плагина

- Petrel читает **пользовательский** `%APPDATA%\Schlumberger\Petrel\2018\PluginManagerSettings.xml`,
  а не `ProgramData`.
- `<CodeBase>` должен быть **абсолютным**. `PluginPackager /m` пишет
  относительный путь с обратными слэшами — Petrel падает с
  `UriFormatException` в `ValidatePluginAssemblies`.
- Две регистрации (user + machine) → предупреждение Plug-in Manager
  «registered in more than one provider».
- Окно доступно только при открытом проекте. Подпись вкладки задаётся
  в `ToggleWindow.ToString()` и в `Text` панели.

## Состав

- `GrdeclPlugin/NativeCore.cs` — P/Invoke в `grdecl_core.dll` (x64, cdecl),
  включая callback прогресса/отмены и API обычной сетки (`grdecl_grid_model_*`).
- `GrdeclPlugin/GrdeclPanel.cs` — панель с вкладками «Данные», «Параметры»,
  «Редактор», «Экспорт». Режим «Обычная сетка» загружает corner-point сетку
  (Z-Scale, фильтр FLUIDS=5, FLUIDS/PORO), режим «Модель для печати» строит
  watertight-тело по коду свойства или всем активным ячейкам. Редактор:
  undo/redo/сброс, сдвиг/поворот/на стол/центр/отсечение/largest/удаление
  мелких, Taubin-сглаживание печати. Статистика, прогрессбар и лог.
- `GrdeclPlugin/MeshPreview.cs` — 3D-превью: программный Z-буфер для печатного
  меша (`Bitmap`/`LockBits`, кэш проекции), прореженный каркас гексаэдров для
  обычной сетки, оси XYZ, вращение мышью, зум колесом, сброс двойным щелчком.
  Для большой сетки каркас прореживается до ~6000 ячеек, чтобы не тормозить Petrel.
- `GrdeclPlugin/GrdeclWindow.cs` — dockable-окно Petrel (`ToggleWindow`),
  внутри — `GrdeclPanel`.
- `GrdeclPlugin/GrdeclModule.cs` — Ocean-модуль (`PetrelModule`); в `OnLoad`
  добавляет `ToggleWindowManifest` в `ModuleManifest` — Petrel сам регистрирует
  окно на фазах Initialize / Integrate / IntegratePresentation. В `OnIntegrate`
  регистрирует команду `GrdeclPlugin.ShowWindow`, в `OnIntegratePresentation`
  подгружает embedded `PetrelConfig.xml` (кнопка `GRDECL` на ribbon).
- `GrdeclPlugin/GrdeclCommand.cs` — `SimpleCommandHandler`, открывает
  `GrdeclWindow` повторно.
- `GrdeclPlugin/PetrelConfig.xml` — UX-конфигурация: команда и её место
  в группе `Platform.CommandGroups.InsertObjects`.
- `GrdeclPlugin/PluginEntity.cs` — метаданные плагина для `Plugin.xml`
  (`Slb.Ocean.Core.Plugin`).
- `GrdeclPlugin/PluginLog.cs` — лог в `%TEMP%\GrdeclPlugin.log` (диагностика
  загрузки модуля и создания панели).
- `GrdeclPlugin/Program.cs` — standalone-харнесс без Petrel (без `OCEAN_SDK`).

## Сборка ядра (Windows, MSVC x64)

```bat
cmake -S . -B build-win -A x64 -DGRDECL_BUILD_GUI=OFF
cmake --build build-win --config Release --target grdecl_core_shared grdecl_cli grdecl_bench
dumpbin /exports build-win\Release\grdecl_core.dll
```

Результат: `build-win/Release/grdecl_core.dll`. DLL экспортирует 19 символов:

- `grdecl_build_print_mesh`
- `grdecl_find_property_file`
- `grdecl_free_mesh`
- `grdecl_last_error`
- `grdecl_write_stl`
- `grdecl_write_obj`
- `grdecl_write_ply`
- `grdecl_list_property_keywords`
- `grdecl_list_property_codes`
- `grdecl_model_create` / `grdecl_model_destroy`
- `grdecl_model_load_print` / `grdecl_model_mesh`
- `grdecl_model_edit` / `undo` / `redo` / `reset`
- `grdecl_model_stats`
- `grdecl_model_export`

`GrdeclStatsC` (и C# `NativeCore.Stats`) помимо треугольников и габаритов
возвращает: `code`, `selected_cells`, `bodies`, `volume`, `watertight` и
`property_keyword` — это та же статистика, что показывает Qt-просмотрщик.
Поля добавлены в конец структур, поэтому старые вызывающие не ломаются.

Структура `GrdeclPrintOptionsC` и C#-тип `NativeCore.PrintOptions` должны совпадать:
поля `layer_pitch_mm`, `progress`, `user_data`, `all_cells` добавлены в конец.
`all_cells = 1` печатает все активные ячейки по `ACTNUM`; `property_path` и
`keyword` в этом режиме можно передавать пустыми. `progress` —
указатель на `int (double fraction, const char* stage, void* user_data)`;
возврат `0` отменяет сборку, C API возвращает `0` с ошибкой `cancelled`.

## Пакетный экспорт без Petrel

`grdecl_export.exe` делает то же, что кнопки «Построить» + «Сохранить...»
в панели, но из командной строки — удобно для проверок и CI:

```bat
build-win\Release\grdecl_export.exe ach\ach.GRDECL body.stl
build-win\Release\grdecl_export.exe ach\ach.GRDECL body.obj --code 5 --pitch 0.25
build-win\Release\grdecl_export.exe ach\ach.GRDECL body_all.stl --all --pitch 0.5 --vertical 30
```

Поддерживаются `.stl`, `.obj`, `.ply`; по умолчанию код `5`, размер `140 мм`,
шаг XY `0.25 мм`, шаг Z `0` (= как XY) и только largest-тело. Полный список
флагов и корневой `README.md`.

## Standalone-харнесс (без Petrel)

```bat
msbuild apps\petrel_plugin\GrdeclPlugin\GrdeclPlugin.csproj /p:Configuration=Release /p:Platform=x64
copy /Y build-win\Release\grdecl_core.dll apps\petrel_plugin\GrdeclPlugin\bin\x64\Release\
apps\petrel_plugin\GrdeclPlugin\bin\x64\Release\GrdeclPlugin.exe
```

## Сборка Ocean-плагина

```bat
msbuild apps\petrel_plugin\GrdeclPlugin\GrdeclPlugin.csproj ^
  /p:Configuration=Release /p:Platform=x64 /p:OceanBuild=true
```

- `PetrelHome` по умолчанию `C:\Program Files\Schlumberger\Petrel 2018`;
  при другом пути: `/p:PetrelHome=D:\...\Petrel 2018`.
- Ссылки на `Slb.Ocean.*` идут из `Public` с `Private=false` — в плагин их
  копировать нельзя.
- Результат: `apps\petrel_plugin\GrdeclPlugin\bin\x64\Release\GrdeclPlugin.dll`.
  Рядом положить `grdecl_core.dll`.

## Упаковка `.pip`

`.pip` — это zip: `Plugin.xml` + `<Assembly>_Manifest.xml` + DLL.
Упаковщик ищет DLL **внутри папки с именем сборки**, поэтому сначала
раскладываем файлы:

```bat
cd apps\petrel_plugin\GrdeclPlugin\bin\x64\Release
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

`PluginPackager.exe /m` на этой VM непригоден: он пишет относительный
`<CodeBase>` с обратными слэшами (`Extensions\GrdeclPlugin`), и Petrel 2018
падает на загрузке с `System.UriFormatException` в
`PluginRuntimeManager.ValidatePluginAssemblies`.

Поэтому ставим скриптом: он распаковывает `.pip`, кладёт файлы в
`<Petrel>\Extensions\GrdeclPlugin` и регистрирует плагин в **пользовательском**
файле настроек:

```
%APPDATA%\Schlumberger\Petrel\2018\PluginManagerSettings.xml
```

`<CodeBase>` записывается **абсолютным** путём. Дубль из
`C:\ProgramData\Schlumberger\Petrel\2018\PluginManagerSettings.xml` удаляется:
иначе Plug-in Manager показывает «registered in more than one provider».

> Важно: Petrel грузит плагины только из своего каталога `Extensions`.
> При этом `PluginPackager.exe` **не собирает** `.pip`, если такая же сборка
> уже лежит в `Extensions` и отличается от новой. Поэтому для пересборки
> используй `apps\petrel_plugin\package.cmd` — он сам удаляет старую установленную копию
> перед упаковкой.

Полный цикл пересборки:

```cmd
C:\work\grdecl\apps\petrel_plugin\package.cmd
powershell -ExecutionPolicy Bypass -File C:\work\grdecl\apps\petrel_plugin\install_plugin.ps1
```

`package.cmd` требует консоль администратора (удаляет папку в Program Files);
Petrel должен быть закрыт.

Параметры установщика: `-PipPath`, `-InstallDir`, `-PetrelHome`,
`-UserSettings`, `-MachineSettings` (последний только для очистки дубля).

После запуска Petrel открой **View → Window** (кнопка с двумя окошками правее
`Reset layout`; не `Panes`) → `GRDECL`. Окно появляется только при открытом
проекте. Вкладка подписывается через `ToggleWindow.ToString()`.

Если окна нет, смотри лог:

```bat
type %TEMP%\GrdeclPlugin.log
```

Откат: в каталоге настроек рядом лежит `PluginManagerSettings.xml.bak-<дата>`.

## Проверка

- Standalone: `ach/ach.GRDECL`, свойство подставится автоматически
  (`ach/paramaters/sat_zones.GRDECL`, keyword `FLUIDS`), код `5`, «Построить» →
  211 664 треугольника, «Сохранить...» → STL, OBJ или PLY.
- В Petrel: кнопка `GRDECL` на ribbon (группа Insert → Objects) или
  **View → Window** → `GRDECL`; вкладка называется `GRDECL`, панель
  пристыковывается слева.
  Лог загрузки: `%TEMP%\GrdeclPlugin.log` — строки `PluginEntity`,
  `GrdeclModule.OnLoad`, `ToggleWindowManifest ... добавлен`,
  `OnInitialize`, `OnIntegrate`, `OnIntegratePresentation`,
  `команда GrdeclPlugin.ShowWindow зарегистрирована`,
  `UX-конфигурация добавлена`.
- Если кнопки на ribbon нет: Petrel 2018.2 мог переименовать группу
  `Platform.CommandGroups.InsertObjects`. Тогда поправь `CommandGroup Id`
  в `GrdeclPlugin/PetrelConfig.xml`; окно всё равно доступно через View → Window.

## Экспорт из плагина

- Печатная модель: STL / OBJ / PLY (с учётом правок редактора).
- Обычная сетка: STL / OBJ / PLY / VTK / VTU (с учётом Z-Scale, фильтра и правок).

Формат выбирается в списке на вкладке «Экспорт»; при смене режима «Данные»
список автоматически переключается между печатными и сеточными форматами.

## Известные ограничения

- Чтение grid/property напрямую из data model Petrel не реализовано:
  плагин работает с файлами `.GRDECL` на диске. Это общее ограничение с Qt.
- В плагине нет загрузки parameters из отдельного файла кнопкой — файл
  свойства находится рядом с deck автоматически (FLUIDS, затем PORO) или
  выбирается вручную в поле «Свойство». Как и в Qt, раскраска по FLUIDS
  используется для фильтра коллектора и показа превью; в каркасе сетки
  подсвечиваются ячейки FLUIDS=5.
- Если Petrel не принимает UX-конфигурацию, команда остаётся доступной
  в списке команд/поиске Petrel, а окно — через View → Window.
- `ToggleWindowTypeSupport`: `All = 0`, `Some = 1`, `None = 2` (проверено по IL);
  используется `All` — окно доступно всегда.
