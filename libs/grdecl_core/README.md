# grdecl_core

Ядро GRDECL без зависимостей от Qt и VTK. Используется тремя приложениями:

- `grdecl_viewer` (`apps/qt_viewer`) — standalone-просмотрщик;
- `grdecl_cli`, `grdecl_bench`, `grdecl_export` (`apps/cli`);
- `grdecl_core.dll` — Ocean-плагин Petrel 2018 (`apps/petrel_plugin`, P/Invoke).

## Состав

| Каталог | Что делает |
|---|---|
| `include/parser`, `src/parser` | потоковый `Parser` (INCLUDE, RLE `n*value`, `D`-экспонента) и валидация размеров против SPECGRID |
| `include/grid_builder`, `src/grid_builder` | corner-point геометрия, `z = -depth`, порядок вершин `vtkHexahedron` |
| `include/print`, `src/print` | печатный пайплайн: выбор ячеек по коду, сэмплинг, marching tetrahedra, STL/OBJ/PLY, watertight-проверка |
| `include/editor`, `src/editor` | transform/clip/undo/redo печатного меша и обычной сетки |
| `include/{stl,obj,ply,vtk,vtu}_exporter` | экспортёры без VTK |
| `include/c_api`, `src/c_api` | плоский C API (19 экспортов) для Petrel |

## Сборка

Ядро — объектная библиотека `grdecl_core_objects`, из которой собраны
статическая `grdecl_core` и (на Windows) `grdecl_core_shared`. Сборка не требует
Qt/VTK:

```sh
cmake -S . -B build -DGRDECL_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --target grdecl_core
```

Полигонизация по z-слоям использует `std::thread`; `GRDECL_NO_THREADS=1`
отключает потоки и даёт тот же результат последовательно.

Актуальные статусы и план — `../../TODO_PETREL.md`.
