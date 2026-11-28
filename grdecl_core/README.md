# grdecl_core

Новое ядро проекта GRDECL без зависимостей от Qt и VTK.

Планируется использовать в трёх местах:

- `grdecl_viewer` — standalone-приложение на Qt6 + VTK;
- `grdecl_cli` — консольная проверка и вызов из Petrel;
- `grdecl_core.dll` — библиотека для Ocean-плагина Petrel 2018 (P/Invoke).

## Планируемая структура

```
include/grdecl/   — публичные заголовки
src/              — реализация
tests/            — юнит-тесты
```

## Что войдёт в ядро

- потоковый парсер GRDECL (INCLUDE, RLE, `D`-экспонента);
- корректная геометрия corner-point по COORD/ZCORN;
- выбор активных ячеек по свойству;
- печатный пайплайн: voxel-сэмплинг, marching cubes, watertight STL;
- импорт/экспорт mesh-форматов;
- C API для P/Invoke.

Подробный план и статус — в `../TODO_PETREL.md`.
