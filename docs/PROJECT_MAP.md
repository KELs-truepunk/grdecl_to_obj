# Карта проекта: где что лежит

Дата: 2026-11-29, обновлено 2026-11-30.
Ветка: `feature/grdecl-core-petrel-plugin`.

Репозиторий уже разделён на независимые части. Ниже — что где и какой
артефакт получается.

## Дерево

```
grdecl_to_obj/
├─ grdecl_core/                  # Библиотека ядра (C++17, без Qt/VTK)
│  ├─ include/
│  │  ├─ parser/                 # потоковый парсер GRDECL + валидация размеров
│  │  │                          #   (deck_validation.hpp)
│  │  ├─ grid_builder/           # corner-point → треугольники
│  │  ├─ obj_exporter/           # экспорт OBJ (новый)
│  │  ├─ obj_exporter_legacy/    # старый экспорт OBJ
│  │  ├─ stl_exporter/           # экспорт STL (обычная сетка)
│  │  ├─ ply_exporter/           # PLY
│  │  ├─ vtk_exporter/           # legacy VTK
│  │  ├─ vtu_exporter/           # VTU
│  │  ├─ print/                  # печатный пайплайн: voxel → marching tetrahedra
│  │  ├─ editor/                 # редактор меша: transform / clip / undo
│  │  ├─ progress.hpp            # ProgressCallback + Cancelled
│  │  └─ c_api/                  # плоский C API для P/Invoke
│  └─ src/                       # реализация, зеркально include/
│
├─ cli/                          # консольные утилиты без GUI
│  ├─ grdecl_cli.cpp             # разбор deck + обычная сетка
│  ├─ grdecl_bench.cpp           # время по стадиям + контрольная сумма меша
│  └─ grdecl_export.cpp          # пакетный экспорт печати в STL/OBJ/PLY
├─ src/                          # Qt6 + VTK приложение (main_window)
├─ petrel/                       # Плагин Petrel 2018.2
│  ├─ GrdeclPlugin/              # C#: панель, P/Invoke, Ocean-модуль
│  ├─ README.md                  # сборка/упаковка плагина
│  └─ VM_SETUP.md                # установка окружения на Windows
├─ tests/                        # CTest: zcorn, parser, print, editor, c_api, ach
├─ docs/                         # эта документация
│  ├─ PROJECT_MAP.md             # этот файл
│  ├─ UI_INVENTORY.md            # список контролов для дизайнера
│  ├─ DESIGN_HANDOFF.md          # что передать дизайнеру и в каком порядке
│  └─ ENVIRONMENT.md             # зафиксированные версии Qt/VTK/MSVC/Ocean
├─ README.md                     # быстрый старт, сборка, параметры печати
├─ CMakeLists.txt                # сборка ядра, CLI, GUI, тестов
├─ CMakePresets.json             # core-linux / core-windows / viewer
├─ TODO_PETREL.md                # актуальный план и статусы
└─ PROGRESS_REPORT.md            # отчёт по итерации progress/cancel
```

## Артефакты и как их получить

| Артефакт | Что это | Как собрать |
|---|---|---|
| `libgrdecl_core.a` / `grdecl_core.lib` | статическая библиотека ядра | `cmake --build ... --target grdecl_core` |
| `grdecl_core.dll` | C API для Petrel (19 экспортов) | `--target grdecl_core_shared` (только Windows) |
| `grdecl_cli.exe` | консольная проверка ядра | `--target grdecl_cli` |
| `grdecl_bench.exe` | замер стадий + контрольная сумма вершин | `--target grdecl_bench` |
| `grdecl_export.exe` | печатная модель → STL/OBJ/PLY без Petrel | `--target grdecl_export` |
| `grdecl_viewer.exe` | Qt6+VTK приложение | `--target grdecl_viewer` (нужны Qt/VTK) |
| `GrdeclPlugin.dll` | Ocean-модуль | `msbuild ... /p:OceanBuild=true` |
| `GrdeclPlugin.pip` | пакет для Petrel | `PluginPackager.exe /p ...` |

Части независимы: CLI и плагин не требуют Qt/VTK; Qt-приложение не требует
Petrel; ядро не требует ни того, ни другого.

## Быстрый поиск

| Вопрос | Куда смотреть |
|---|---|
| Как парсится GRDECL | `grdecl_core/src/parser/parser.cpp` |
| Как строится обычная сетка | `grdecl_core/src/grid_builder/grid_builder.cpp` |
| Как делается печатный меш | `grdecl_core/src/print/print_pipeline.cpp` |
| Как считается прогресс/отмена | `grdecl_core/include/core/progress.hpp`, `print_pipeline.cpp` |
| C API и структуры | `grdecl_core/include/c_api/grdecl_c_api.hpp` |
| P/Invoke из C# | `petrel/GrdeclPlugin/NativeCore.cs` |
| Панель плагина | `petrel/GrdeclPlugin/GrdeclPanel.cs` |
| Ocean-модуль | `petrel/GrdeclPlugin/GrdeclModule.cs` |
| Dockable-окно | `petrel/GrdeclPlugin/GrdeclWindow.cs` |
| Qt-интерфейс | `src/main_window/main_window.cpp` |
| Тесты | `tests/` |

## План «прибраться» (после дедлайна 3 декабря)

Сейчас структура плоская, но уже разделённая по смыслу. Аккуратный переезд
без изменения логики:

- [ ] `libs/grdecl_core/` ← `grdecl_core/`
- [ ] `apps/qt_viewer/` ← `src/` + `main.cpp`
- [ ] `apps/cli/` ← `cli/`
- [ ] `apps/petrel_plugin/` ← `petrel/`
- [ ] `tests/` оставить в корне
- [ ] CMake-опции: `GRDECL_BUILD_CLI`, `GRDECL_BUILD_TESTS`,
      `GRDECL_BUILD_GUI`, `GRDECL_BUILD_SHARED` (сейчас GUI — одна опция).
- [ ] В каждом каталоге — короткий `README.md` (1 абзац: что это и как собрать).
- [ ] Шапки-комментарии в ключевых `.cpp`/`.hpp`: назначение, вход/выход,
      владение памятью.

Переезд делаем одним коммитом «move only», чтобы `git log --follow` работал,
и отдельно — правки CMake. До дедлайна структуру не трогаем.
