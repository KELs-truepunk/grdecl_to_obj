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

### Windows 10/11 (MSVC x64)

Нужны Qt 6.8 LTS (x64 MSVC 2022) и VTK, собранный из исходников с
`-DVTK_MODULE_ENABLE_VTK_GUISupportQt=YES`. Затем:

```bat
set QT_DIR=C:\Qt\6.8.0\msvc2022_64
set VTK_DIR=C:\work\vtk-install
cmake --preset viewer-windows
cmake --build --preset viewer-windows
scripts\deploy_viewer_windows.cmd
```

`deploy_viewer_windows.cmd` собирает `artifacts\GRDECL-Viewer` (exe + Qt + VTK +
MSVC runtime) и portable ZIP. Установщик — `installer\GrdeclViewer.iss`
(per-user, без прав администратора).

Требования: desktop OpenGL 3.2+. На RDP и в VM без GPU возможен медленный
софтверный рендер.

## Запуск

```sh
grdecl_viewer                    # пустое окно, открыть deck через кнопку
grdecl_viewer model.GRDECL       # сразу открыть сетку
grdecl_viewer --print model.GRDECL  # вкладка «Печать», сборка — по кнопке
```

Путь к `.GRDECL` можно передавать двойным кликом по файлу, если при установке
включён пункт «Связать файлы .GRDECL» (per-user установщик).

## Интерфейс

Главный экран 1600×900: слева синяя панель с кнопками 320×100 («Данные»,
«Печать», «Редактор», «Экспорт», «Выйти»), справа — стартовая область. Кнопка
открывает полноэкранный раздел: стартовая боковая панель скрывается, сверху
появляются крупная кнопка «Назад» и название раздела. `Esc` также возвращает
на главный экран. Элементы управления рассчитаны на касание: поля и кнопки
высотой 44–48 px, крупные чекбоксы и выпадающие списки. Оформление вынесено в
`resources/style.qss`, шрифт Nunito Sans вшит в `resources/fonts` (SIL OFL 1.1).

## Возможности

- Импорт только `.GRDECL`, автоопределение свойства рядом с deck.
- Вкладки «Данные», «Печать», «Редактор», «Экспорт» — как в панели Petrel.
- Режимы «Обычная сетка» и «Модель для печати».
- Выбор keyword и кода с числом активных ячеек, параметры печати.
- Редактор: transform, clip, удаление связных частей, undo/redo/reset.
- Сглаживание печатной поверхности (Taubin), итерации и сила, с сохранением
  watertight.
- Экспорт: STL/OBJ/PLY/VTK/VTU (сетка) и STL/OBJ/PLY (печать).
- Диалог прогресса с отменой.
- Триада осей XYZ в углу вьюпорта (включается/выключается в панели).

Инвентарь контролов для дизайнера — `../../docs/UI_INVENTORY.md`.
