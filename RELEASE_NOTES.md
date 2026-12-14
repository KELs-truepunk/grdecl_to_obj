# GRDECL 1.0.0

Печатная модель из `.GRDECL` для 3D-печати и плагин Petrel 2018.2.

## Что внутри

- Ядро C++17 без Qt/VTK: потоковый парсер GRDECL (INCLUDE, RLE, `D`-экспонента),
  валидация размеров против `SPECGRID`, corner-point геометрия.
- Печатный пайплайн: выбор ячеек по коду свойства или все активные ячейки
  (`ACTNUM`), сэмплинг, marching tetrahedra, единое watertight-тело
  в миллиметрах, проверка объёма и рёбер.
- Редактор: transform, clip, удаление связных тел, Taubin-сглаживание
  печатной поверхности, undo/redo/reset.
- Экспорт STL/OBJ/PLY (печать), OBJ/PLY/VTK/VTU (обычная сетка).
- Консольные утилиты `grdecl_cli`, `grdecl_bench`, `grdecl_export`.
- Ocean-плагин Petrel 2018.2: dockable-панель «GRDECL», 4 вкладки, 3D-превью,
  прогресс и отмена, экспорт STL/OBJ/PLY.
- Установщик Inno Setup с мастером, проверкой Petrel и корректным удалением.
- Отдельный per-user установщик Qt-приложения для Windows 10/11 и portable ZIP.
- Открытие `.GRDECL` двойным кликом: путь аргументом, `--print` для вкладки
  печати, ассоциация файлов в per-user установщике.

## Установка плагина

1. Скачать `GRDECL-Petrel2018-1.0.0-setup.exe`.
2. Закрыть Petrel.
3. Запустить установщик от имени администратора и указать каталог Petrel 2018.
4. Открыть проект в Petrel → **View → Window → GRDECL**.

Альтернатива: распаковать `GrdeclPlugin.pip` в
`<Petrel>\Extensions\GrdeclPlugin` и выполнить
`apps\petrel_plugin\install_plugin.ps1`.

## Установка Qt-приложения (Windows 10/11)

1. Скачать `GRDECL-Viewer-1.0.0-setup.exe` и запустить (права администратора
   не нужны).
2. Либо распаковать `GRDECL-Viewer-1.0.0-win64-portable.zip` и запустить
   `grdecl_viewer.exe`.
3. Приложение не требует Petrel и установленных Qt/VTK.

## Быстрая проверка

```sh
grdecl_export ach/ach.GRDECL body.stl
grdecl_export ach/ach.GRDECL body_all.stl --all --pitch 0.5 --vertical 30
grdecl_bench ach/ach.GRDECL
```

Ожидаемо: 211 664 треугольника, объём 175.767 мм³, `watertight = yes`.
Режим `--all` на `ach` даёт 466 936 активных ячеек и ~1.14 млн треугольников
при `--pitch 0.5 --vertical 30` (watertight).

## Известные ограничения

- Импорт только `.GRDECL`; STL/OBJ/PLY/VTK/VTU — только экспорт.
- Petrel-плагин работает с файлами на диске, а не с data model Petrel.
- Qt-просмотрщик в Petrel не переносится.
- Золотые эталонные STL не используются; контроль — `ctest`, watertight,
  объём, детерминированная контрольная сумма и round-trip STL.
- Требуется Petrel 2018.2 x64 и .NET Framework 4.7.2+.

Полная документация: `README.md`, `apps/petrel_plugin/README.md`,
`docs/PROJECT_MAP.md`.
