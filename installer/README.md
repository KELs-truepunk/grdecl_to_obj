# Установщики GRDECL

Два независимых установщика Inno Setup 6:

| Скрипт | Продукт | Права | Результат |
|---|---|---|---|
| `GrdeclPlugin.iss` | плагин Petrel 2018.2 | администратор | `artifacts\GRDECL-Petrel2018-1.0.0-setup.exe` |
| `GrdeclViewer.iss` | Qt6/VTK-приложение | пользователь | `artifacts\GRDECL-Viewer-1.0.0-setup.exe` |

# Установщик плагина GRDECL для Petrel 2018.2

Inno Setup 6 собирает `setup.exe` с мастером, выбором каталога Petrel,
прогрессом и корректным удалением.

## Что положить в корень репозитория на VM

| Файл | Откуда взять |
|---|---|
| `GrdeclPlugin.pip` | собрать на VM: `apps\petrel_plugin\package.cmd` |

`package.cmd` уже упаковывает внутрь `.pip` оба DLL: `GrdeclPlugin.dll` и
`grdecl_core.dll`. Отдельно класть их не нужно. Petrel должен быть закрыт,
команда — из консоли администратора.

Полный цикл на VM:

```bat
cd /d C:\work\grdecl
cmake -S . -B build-win -A x64 -DGRDECL_BUILD_GUI=OFF
cmake --build build-win --config Release --target grdecl_core_shared grdecl_export
apps\petrel_plugin\package.cmd
```

## Сборка установщика

Нужен Inno Setup 6 (`winget install JRsoftware.InnoSetup`):

```bat
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\GrdeclPlugin.iss
```

Результат: `artifacts\GRDECL-Petrel2018-1.0.0-setup.exe`.

## Что делает установщик

- спрашивает каталог Petrel 2018 (по умолчанию
  `C:\Program Files\Schlumberger\Petrel 2018`) и проверяет наличие `Petrel.exe`;
- требует закрытого Petrel и прав администратора;
- распаковывает `.pip` в `<Petrel>\Extensions\GrdeclPlugin`;
- регистрирует плагин в пользовательском
  `%APPDATA%\Schlumberger\Petrel\2018\PluginManagerSettings.xml`;
- удаляет дубль в machine-wide настройках;
- сохраняет выбранный путь в `PetrelHome.txt` для корректного uninstall.

Удаление: «Установка и удаление программ» или
`powershell -ExecutionPolicy Bypass -File uninstall_plugin.ps1`.

## Ресурсы мастера

`Resources\wizard.bmp` (164×314) и `Resources\wizard-small.bmp` (55×55) —
простые изображения, сгенерированные с градиентом и wireframe-кубом. Их можно
заменить на фирменные, сохранив размеры и формат BMP.

# Установщик Qt-приложения (GRDECL Viewer)

Ставится **без прав администратора** в
`%LOCALAPPDATA%\Programs\GRDECL Viewer`, Petrel не требуется.

## Подготовка файлов

```bat
set QT_DIR=C:\Qt\6.8.0\msvc2022_64
set VTK_DIR=C:\work\vtk-install
cmake --preset viewer-windows
cmake --build --preset viewer-windows
scripts\deploy_viewer_windows.cmd
```

Скрипт создаёт `artifacts\GRDECL-Viewer\` (exe + Qt + VTK + MSVC runtime) и
`artifacts\GRDECL-Viewer-1.0.0-win64-portable.zip`.

## Сборка установщика

```bat
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\GrdeclViewer.iss
```

Результат: `artifacts\GRDECL-Viewer-1.0.0-setup.exe`.

## Что делает установщик

- копирует `artifacts\GRDECL-Viewer\*` в пользовательский каталог;
- создаёт ярлык в меню «Пуск» и (опционально) на рабочем столе;
- предлагает запустить приложение после установки;
- удаляется штатным uninstaller'ом Inno Setup.

Ассоциация `.GRDECL` пока не создаётся: приложение не принимает путь к файлу
аргументом командной строки (см. `TODO_PETREL.md`).
