# grdecl_viewer (Qt6 + VTK)

Standalone-просмотрщик: обычная corner-point сетка и отдельный режим «Модель
для печати» (единое watertight-тело в мм). В Petrel Qt-окно не переносится —
там используется Ocean-плагин из `../petrel_plugin`.

## Сборка

Нужны Qt6 (`Widgets`, `Concurrent`) и VTK с модулем `GUISupportQt`:

```sh
cmake -S ../.. -B ../../build-viewer -DGRDECL_BUILD_GUI=ON -DCMAKE_BUILD_TYPE=Release
cmake --build ../../build-viewer -j
```

Или пресет: `cmake --preset viewer && cmake --build --preset viewer`.

## Возможности

- Импорт только `.GRDECL`, автоопределение свойства рядом с deck.
- Режимы «Обычная сетка» и «Модель для печати».
- Выбор keyword и кода с числом активных ячеек, параметры печати.
- Редактор: transform, clip, удаление связных частей, undo/redo/reset.
- Экспорт: STL/OBJ/PLY/VTK/VTU (сетка) и STL/OBJ/PLY (печать).
- Диалог прогресса с отменой.

Инвентарь контролов для дизайнера — `../../docs/UI_INVENTORY.md`.
