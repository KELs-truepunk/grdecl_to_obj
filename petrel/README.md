# Плагин Petrel 2018.2 (Ocean) — GRDECL → STL

Статус: ядро и standalone-харнесс собраны и проверены на Windows VM.
Ocean-сборка подготовлена под реальные API Petrel 2018.2; осталось собрать `.pip`.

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
- `GrdeclPlugin/GrdeclModule.cs` — Ocean-модуль (`PetrelModule`), регистрирует
  окно через `IToggleWindowService`.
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
Штатный упаковщик:

```bat
"C:\Program Files\Schlumberger\Petrel 2018\PluginPackager.exe" ^
  /p petrel\GrdeclPlugin\bin\x64\Release\GrdeclPlugin.dll ^
  GrdeclPlugin.pip ^
  "C:\Program Files\Schlumberger\Petrel 2018\Petrel.exe"
```

Справка: `PluginPackager.exe /h` (`/p` pack, `/g` meta, `/m` merge).

## Проверка

- Standalone: `ach/ach.GRDECL`, свойство подставится автоматически
  (`ach/paramaters/sat_zones.GRDECL`, keyword `FLUIDS`), код `5`, «Построить» →
  211 664 треугольника, «Сохранить STL».
- В Petrel: окно `GRDECL` должно появиться в меню Window / View → Windows.

## Известные ограничения

- Чтение grid/property напрямую из data model Petrel не реализовано:
  плагин работает с файлами `.GRDECL` на диске.
- Кнопка на ribbon пока не добавлена: нужен `CommandManifest` + `ICommandManager`;
  окно открывается через меню Window.
- Точные значения `ToggleWindowTypeSupport` не выяснены — используется `0`
  («показывать всегда», поведение проверено по IL `ToggleWindow.CanShowObject`).
