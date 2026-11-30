# grdecl_core

Новое ядро проекта GRDECL без зависимостей от Qt и VTK.

Планируется использовать в трёх местах:

- `grdecl_viewer` — standalone-приложение на Qt6 + VTK;
- `grdecl_cli` — консольная проверка и вызов из Petrel;
- `grdecl_core.dll` — библиотека для Ocean-плагина Petrel 2018 (P/Invoke).

## Структура

```
include/parser/                 — Parser (GRDECL, INCLUDE, RLE)
include/grid_builder/           — GridBuilder (corner-point геометрия)
include/obj_exporter/           — экспорт в OBJ (оптимизированный)
include/obj_exporter_legacy/    — экспорт в OBJ (старый вариант)
include/stl_exporter/           — экспорт в STL
include/ply_exporter/           — экспорт в PLY
include/vtk_exporter/           — экспорт в текстовый VTK
include/vtu_exporter/           — экспорт в VTU
src/<module>/                   — реализация
tests/                          — тесты (пока в корне tests/)
```

Библиотека `grdecl_core` — статическая, без Qt/VTK. GUI подключает её через
`target_link_libraries`, заголовки доступны по префиксу `<module>/<name>.hpp`.

## Что войдёт в ядро

- [x] парсер GRDECL (INCLUDE, RLE `n*value`) — `D`-экспонента и защита от циклов в работе;
- [x] корректная геометрия corner-point по COORD/ZCORN, `z = -depth`;
- [x] экспортёры OBJ/STL/PLY/VTK/VTU (текстовые, без VTK);
- [ ] выбор активных ячеек по свойству;
- [ ] печатный пайплайн: voxel-сэмплинг, marching cubes, watertight STL;
- [ ] C API для P/Invoke.

Подробный план и статус — в `../TODO_PETREL.md`.
