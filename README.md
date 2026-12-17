# GRDECL → сетка / печатная модель / плагин Petrel 2018

C++17-ядро для чтения `.GRDECL` (INCLUDE, RLE, `D`-экспонента), построения
corner-point сетки и отдельного **печатного пайплайна**: выбор ячеек по коду
свойства, сэмплинг, marching tetrahedra, единое watertight-тело в миллиметрах.
Есть три способа использования: Qt/VTK-просмотрщик, консольные утилиты и
Ocean-плагин для Petrel 2018.2.

- **Импорт:** только `.GRDECL`.
- **Экспорт:** STL / OBJ / PLY / VTK / VTU (обычная сетка), STL / OBJ / PLY
  (печатная модель). Плагин Petrel и Qt-просмотрщик имеют одинаковый набор
  операций над моделью; отличаются интерфейс (нативные вкладки Ocean против
  Canva-страниц Qt) и 3D-превью (программный рендер против VTK).
- **Свойства** ищутся рядом с deck: `paramaters/`, `parameters`, `Paramaters`
  (без учёта регистра). Поддерживаются `FLUIDS`, `SAT_ZONES`, `SATNUM`, `PORO`.
  Приоритет — `FLUIDS`; запрошенный keyword может быть заменён найденным.
- Значения по умолчанию (`petrel_to_stl.py`): код `5`, размер `140 мм`,
  шаг XY `0.25 мм`, шаг Z `0` (= как XY), вертикаль `1`.
- Размеры `COORD`/`ZCORN`/`ACTNUM`/свойства проверяются против `SPECGRID`; при
  несовпадении ошибка называет keyword, ожидаемое и фактическое число значений
  и файл. Отсутствующий `ACTNUM` допустим для обычной сетки.

Подробная карта каталогов — `docs/PROJECT_MAP.md`. Актуальный план и статусы —
`TODO_PETREL.md`. Инвентарь интерфейса для дизайнера — `docs/UI_INVENTORY.md`
и `docs/DESIGN_HANDOFF.md`.

## Сборка

Нужны CMake ≥ 3.16 и компилятор с C++17. Qt6 и VTK нужны **только** для GUI.

### Headless-ядро, CLI и тесты (Linux / macOS)

```sh
cmake -S . -B build -DGRDECL_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### Windows (DLL для Petrel, без Qt/VTK)

```bat
cmake -S . -B build-win -A x64 -DGRDECL_BUILD_GUI=OFF
cmake --build build-win --config Release --target grdecl_core_shared grdecl_cli grdecl_export grdecl_bench
```

`grdecl_core.dll` экспортирует 19 C-функций для P/Invoke. Полный список —
`apps/petrel_plugin/README.md`.

### С Qt/VTK-просмотрщиком

Linux/macOS:

```sh
cmake -S . -B build-viewer -DGRDECL_BUILD_GUI=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-viewer -j
```

Windows 10/11 (MSVC x64). Нужны Qt 6.8 LTS и VTK, собранный с
`-DVTK_MODULE_ENABLE_VTK_GUISupportQt=YES` (готовые бинарники VTK этот модуль
не содержат):

```bat
set QT_DIR=C:\Qt\6.8.0\msvc2022_64
set VTK_DIR=C:\work\vtk-install
cmake --preset viewer-windows
cmake --build --preset viewer-windows
scripts\deploy_viewer_windows.cmd
```

`deploy_viewer_windows.cmd` собирает самодостаточную папку
`artifacts\GRDECL-Viewer` и portable ZIP. Установщик:
`ISCC.exe installer\GrdeclViewer.iss` → `artifacts\GRDECL-Viewer-1.0.0-setup.exe`.

Установщик не подписан сертификатом, поэтому Windows SmartScreen может
показать «Неизвестный издатель» — это ожидаемо, выбирайте «Подробнее» →
«Выполнить в любом случае».

Готовые пресеты: `cmake --preset core-linux`, `core-windows`, `viewer`,
`viewer-windows`.

## Использование

```sh
# Что лежит в deck: COORD/ZCORN/ACTNUM и активные ячейки (быстро).
grdecl_cli deck.GRDECL --no-mesh

# Обычная corner-point сетка (треугольники + габариты).
grdecl_cli deck.GRDECL

# Qt-просмотрщик: открыть deck сразу при запуске (ассоциация .GRDECL).
grdecl_viewer deck.GRDECL
grdecl_viewer --print deck.GRDECL   # сразу вкладка «Печать», без сборки

# Печатная модель в файл (как кнопки «Построить» + «Сохранить» в Petrel).
grdecl_export deck.GRDECL body.stl
grdecl_export deck.GRDECL body.obj --keyword FLUIDS --code 5 --size 140
grdecl_export deck.GRDECL body.ply --pitch 0.25 --layer 0 --all-bodies

# Вся активная сетка (ACTNUM), без привязки к коду свойства.
grdecl_export deck.GRDECL body.stl --all --size 140 --pitch 0.5 --vertical 30

# Замер стадий и контрольная сумма вершин (проверка детерминизма).
grdecl_bench deck.GRDECL
GRDECL_NO_THREADS=1 grdecl_bench deck.GRDECL   # последовательно
```

Если файл свойства не находится рядом с deck, укажите его явно:
`--property path/to/property.GRDECL`.

### Параметры печатного режима

| Параметр | По умолчанию | Смысл |
|---|---|---|
| `--size` | 140 | самая длинная горизонтальная размерность готовой модели, мм |
| `--pitch` | 0.25 | шаг сэмплирования по X/Y, мм |
| `--layer` | 0 | шаг по Z, мм; `0` означает «как `--pitch`» |
| `--vertical` | 1 | вертикальный масштаб |
| `--code` | 5 | код свойства; активные ячейки — `ACTNUM > 0 && property == code` |
| `--all` | выкл | печатать все активные ячейки (`ACTNUM`), свойство и код не нужны |
| `--all-bodies` | выкл | оставить все связные тела; по умолчанию — только largest |

Слишком крупный `pitch`/`layer` приводит к пустой выборке: сообщение об ошибке
содержит число клеток, размеры сетки и шаги, чтобы было понятно, что крутить.
`Шаг Z = 5` при `ach` — типичный пример: сетка становится 3–4 слоя вместо ~560.

## Тесты

`ctest` проверяет индексацию ZCORN, парсер (RLE/INCLUDE/`D`-экспонента),
печатный пайплайн, редактор, C API и экспорт. При наличии `ach/ach.GRDECL`
добавляются smoke-тесты на реальном deck, включая round-trip STL.

`ach/` только читается; каталог в репозиторий не входит.

## Petrel

Плагин Ocean 2018 (C# /.NET 4.7.2, P/Invoke в `grdecl_core.dll`), сборка `.pip`,
установка и проверка в Petrel 2018.2 описаны в `apps/petrel_plugin/README.md`; подготовка
VM — в `apps/petrel_plugin/VM_SETUP.md`. Qt-окно в Petrel не переносится.

Готовый `setup.exe` с мастером Inno Setup собирается из `installer/GrdeclPlugin.iss`:
нужно положить `GrdeclPlugin.pip` в корень репозитория и запустить `ISCC.exe`.
Подробности — `installer/README.md`.

Qt-приложение ставится отдельным per-user установщиком
`installer/GrdeclViewer.iss` (Petrel не нужен); он собирается после
`scripts\deploy_viewer_windows.cmd`.
