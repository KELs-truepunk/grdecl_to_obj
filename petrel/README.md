# Плагин Petrel 2018 (Ocean) — GRDECL → STL

Код подготовлен, но **не собран и не проверен**: на текущей машине нет Windows VM,
Petrel 2018 и Ocean SDK 2018. Ниже — что нужно сделать на VM.

## Состав

- `GrdeclPlugin/NativeCore.cs` — P/Invoke в `grdecl_core.dll` (x64, cdecl),
  включая callback прогресса/отмены.
- `GrdeclPlugin/GrdeclPanel.cs` — dockable-панель: deck, свойство, код, параметры
  печати, кнопки «Построить», «Отмена» и «Сохранить STL», прогрессбар, лог.
- `GrdeclPlugin/MeshPreview.cs` — 3D-превью меша внутри панели (GDI+, вращение мышью),
  без Qt и без внешних 3D-библиотек.
- `GrdeclPlugin/GrdeclModule.cs` — Ocean-модуль (только при определённом `OCEAN_SDK`);
  регистрацию dockable-панели и ribbon-кнопки нужно дописать по конкретной версии SDK.
- `GrdeclPlugin/Program.cs` — standalone-харнесс для проверки панели без Petrel.

## Сборка ядра (Windows, MSVC x64)

```bat
cmake -S . -B build-win -A x64
cmake --build build-win --config Release --target grdecl_core_shared
```

Результат: `build-win/Release/grdecl_core.dll`. Положить рядом с `GrdeclPlugin.dll`
(или в каталог, доступный по PATH). DLL экспортирует:

- `grdecl_find_property_file`
- `grdecl_build_print_mesh`
- `grdecl_free_mesh`
- `grdecl_write_stl`
- `grdecl_last_error`

Структура `GrdeclPrintOptionsC` и одноимённый C#-тип должны совпадать:
поля `layer_pitch_mm`, `progress`, `user_data` добавлены в конец, обе стороны
уже обновлены. `progress` — указатель на
`int (double fraction, const char* stage, void* user_data)`, возврат `0` отменяет
сборку; ядро бросает `Cancelled`, C API возвращает `0` с ошибкой `cancelled`.
При сборке DLL из старых исходников пересоберите и C#-плагин.

## Сборка плагина

1. Установить Visual Studio 2017/2019 ( tooling для .NET Framework 4.7.2, x64).
2. Установить Petrel 2018 + Ocean SDK 2018 той же версии.
3. В `GrdeclPlugin.csproj` раскомментировать блок с `OceanSdk` и заполнить
   `HintPath` на реальные DLL Ocean.
4. Уточнить и дописать registration-код в `GrdeclModule.cs` под установленный SDK.
5. Собрать: `msbuild GrdeclPlugin.csproj /p:Configuration=Release /p:OceanSdk=<path>`.
6. Упаковать `.pip` по инструкции Ocean SDK, установить через Plugin Manager.

## Проверка

- Standalone: собрать без `OCEAN_SDK`, открыть харнесс, выбрать
  `ach/ach.GRDECL`, свойство подставится автоматически
  (`ach/paramaters/sat_zones.GRDECL`, keyword `FLUIDS`), код `5`, нажать
  «Построить», сохранить STL.
- В Petrel: проверить появление dockable-панели, превью и запись STL на диск.

## Известные ограничения

- Чтение grid/property напрямую из data model Petrel ещё не реализовано:
  плагин работает с файлами `.GRDECL` на диске.
- Прогресс и отмена передаются в C API и панели, но пока не проверены
  на Windows (delegate и registration-код требуют реального SDK).
- Точные имена Ocean API нужно сверить на VM — без SDK они не могут быть
  проверены компиляцией.
