# Карта проекта: где что лежит

Дата: 2026-11-29, обновлено 2026-11-30 после переезда в `libs/` + `apps/`.
Ветка: `feature/grdecl-core-petrel-plugin`.

## Дерево

```
grdecl_to_obj/
├─ libs/
│  └─ grdecl_core/                 # Библиотека ядра (C++17, без Qt/VTK)
│     ├─ include/
│     │  ├─ parser/                # потоковый парсер + валидация размеров
│     │  ├─ grid_builder/          # corner-point → треугольники
│     │  ├─ print/                 # печатный пайплайн: voxel → marching tetrahedra
│     │  ├─ editor/                # редактор меша: transform / clip / undo
│     │  ├─ core/progress.hpp      # ProgressCallback + Cancelled
│     │  └─ c_api/                 # плоский C API для P/Invoke
│     ├─ src/                      # реализация, зеркально include/
│     └─ README.md
│
├─ apps/
│  ├─ cli/                         # grdecl_cli / bench / export
│  │  ├─ grdecl_cli.cpp            # разбор deck + обычная сетка
│  │  ├─ grdecl_bench.cpp          # время по стадиям + контрольная сумма
│  │  └─ grdecl_export.cpp         # печать → STL/OBJ/PLY без Petrel
│  ├─ qt_viewer/                   # Qt6 + VTK приложение
│  │  ├─ main.cpp
│  │  └─ src/main_window/
│  └─ petrel_plugin/               # Плагин Petrel 2018.2
│     ├─ GrdeclPlugin/             # C#: панель, P/Invoke, Ocean-модуль
│     ├─ README.md                 # сборка/упаковка плагина
│     ├─ VM_SETUP.md               # установка окружения на Windows
│     ├─ package.cmd               # сборка .pip
│     └─ install_plugin.ps1        # установка без Plugin Manager
│
├─ tests/                          # CTest: zcorn, parser, print, editor, c_api, ach
├─ docs/                           # документация
│  ├─ PROJECT_MAP.md               # этот файл
│  ├─ UI_INVENTORY.md              # список контролов для дизайнера
│  ├─ DESIGN_HANDOFF.md            # что передать дизайнеру
│  └─ ENVIRONMENT.md               # зафиксированные версии
├─ README.md                       # быстрый старт, сборка, параметры печати
├─ CMakeLists.txt                  # сборка ядра, CLI, GUI, тестов
├─ CMakePresets.json               # core-linux / core-windows / viewer
├─ TODO_PETREL.md                  # актуальный план и статусы
└─ PROGRESS_REPORT.md              # исторический отчёт (пути до переезда)
```

## Артефакты и как их получить

| Артефакт | Что это | Как собрать |
|---|---|---|
| `libgrdecl_core.a` / `grdecl_core.lib` | статическая библиотека ядра | `cmake --build ... --target grdecl_core` |
| `grdecl_core.dll` | C API для Petrel (19 экспортов) | `--target grdecl_core_shared` (только Windows) |
| `grdecl_cli.exe` | консольная проверка ядра | `--target grdecl_cli` |
| `grdecl_bench.exe` | замер стадий + контрольная сумма вершин | `--target grdecl_bench` |
| `grdecl_export.exe` | печатная модель → STL/OBJ/PLY | `--target grdecl_export` |
| `grdecl_viewer.exe` | Qt6+VTK приложение | `--target grdecl_viewer` (Qt/VTK) |
| `GrdeclPlugin.dll` | Ocean-модуль | `msbuild apps\petrel_plugin\... /p:OceanBuild=true` |
| `GrdeclPlugin.pip` | пакет для Petrel | `apps\petrel_plugin\package.cmd` |
| `GRDECL-Viewer` | самодостаточная папка Qt-приложения | `scripts\deploy_viewer_windows.cmd` |
| `GRDECL-Viewer-*-setup.exe` | установщик Qt-приложения | `ISCC.exe installer\GrdeclViewer.iss` |

Части независимы: CLI и плагин не требуют Qt/VTK; Qt-приложение не требует
Petrel; ядро не требует ни того, ни другого.

## Быстрый поиск

| Вопрос | Куда смотреть |
|---|---|
| Как парсится GRDECL | `libs/grdecl_core/src/parser/parser.cpp` |
| Валидация размеров массивов | `libs/grdecl_core/include/parser/deck_validation.hpp` |
| Как строится обычная сетка | `libs/grdecl_core/src/grid_builder/grid_builder.cpp` |
| Как делается печатный меш | `libs/grdecl_core/src/print/print_pipeline.cpp` |
| Как считается прогресс/отмена | `libs/grdecl_core/include/core/progress.hpp` |
| C API и структуры | `libs/grdecl_core/include/c_api/grdecl_c_api.hpp` |
| P/Invoke из C# | `apps/petrel_plugin/GrdeclPlugin/NativeCore.cs` |
| Панель плагина | `apps/petrel_plugin/GrdeclPlugin/GrdeclPanel.cs` |
| Ocean-модуль | `apps/petrel_plugin/GrdeclPlugin/GrdeclModule.cs` |
| Dockable-окно | `apps/petrel_plugin/GrdeclPlugin/GrdeclWindow.cs` |
| Qt-интерфейс | `apps/qt_viewer/src/main_window/main_window.cpp` |
| Тесты | `tests/` |

## Переезд в `libs/` + `apps/`

- [x] `libs/grdecl_core/` ← `grdecl_core/`
- [x] `apps/qt_viewer/` ← `src/` + `main.cpp`
- [x] `apps/cli/` ← `cli/`
- [x] `apps/petrel_plugin/` ← `petrel/`
- [x] `tests/` оставлен в корне
- [x] Пути в CMake, scripts и документации обновлены

Переезд сделан одним коммитом «move only», чтобы `git log --follow` работал;
правки CMake и документации — отдельным коммитом.
