# Отчёт по итерации: прогресс и отмена печатного пайплайна

Дата: 2026-11-29
Ветка: `feature/grdecl-core-petrel-plugin`

> Исторический документ. Пути ниже (`grdecl_core/`, `src/`, `petrel/`)
> соответствуют структуре **до переезда 2026-11-30**. Актуальная карта —
> `docs/PROJECT_MAP.md`.

Коммит итерации: `378f822` (предыдущие: `dea9d71`, `f9fed7d`, `f5fb5cf`)

---

## 1. Что было до начала итерации

Проект — C++17 / Qt6 / VTK просмотрщик GRDECL с отдельным без-Qt ядром `grdecl_core`.
На предыдущих итерациях уже было сделано:

- корректная геометрия corner-point сетки (индексация ZCORN, `z = -depth`);
- потоковый парсер GRDECL с `INCLUDE`, RLE и locale-independent числами;
- печатный пайплайн (`FLUIDS`/`SAT_ZONES` → 6 тетраэдров на ячейку → marching
  tetrahedra → watertight STL в мм);
- GUI с одной кнопкой импорта и переключателем «Обычная сетка / Модель для печати»,
  отдельной кнопкой «Построить печатную модель», списками keyword и кодов,
  `layer_pitch_mm`, экспортом отредактированной сетки и печатного меша в OBJ/PLY/STL;
- редактор для обоих режимов (transform, clip, удаление частей, undo/redo);
- скелет C# плагина Petrel 2018 (Ocean): P/Invoke, dockable-панель, 3D-превью.

**Проблема:** и разбор больших deck (Mel — ~100 с), и сборка меша шли синхронно
в GUI-потоке и в фоновом `Task` Petrel без ANY обратной связи. Пользователь видел
«зависший» интерфейс и не мог прервать длинную операцию. В `PrintResult`, C API
и в C#-панели не было механизма прогресса/отмены.

Состояние перед итерацией: `virsh 12.9.0`, модули `kvm_amd` загружены, VM нет;
Windows ISO / Petrel 2018 / Ocean SDK 2018 отсутствуют. Поэтому VM не поднималась,
а задача выполнена полностью на Linux.

---

## 2. Что сделали

### 2.1. Общий механизм в ядре — новый файл

**`grdecl_core/include/core/progress.hpp`** (новый)
- `using ProgressCallback = std::function<bool(const char* stage, double fraction)>;`
  (`false` = отмена).
- `class Cancelled : public std::runtime_error` с сообщением `"cancelled"`.
- Хелперы `cancelled()` / `advance()`.

Зависимостей от Qt/VTK нет — ядро осталось «чистым».

### 2.2. Парсер

**`grdecl_core/include/parser/parser.hpp`**
- Подключён `core/progress.hpp`, `<utility>`.
- `set_progress(callback, expected_values = 0)`; `expected_values` используется
  для расчёта доли внутри keyword.
- Поля `progress_`, `progress_expected_`.

**`grdecl_core/src/parser/parser.cpp`**
- `for_each_token()` получил необязательный `cancelled` predicate; проверка
  каждые 4096 токенов внутри секции keyword, при отмене — `throw Cancelled`.
- `Parser::load()` проверяет callback при разборе `INCLUDE` (каждые 4096 строк)
  и в конце (`fraction = 1.0`).
- `parse_keyword()` формирует стадию `"parse <KEYWORD>"`, считает долю по
  `data.size() / expected_values`, вызывает callback в конце даже для короткого
  keyword (чтобы стадия доходила до 100%).

### 2.3. Печатный пайплайн

**`grdecl_core/include/print/print_pipeline.hpp`**
- `PrintOptions::progress`.
- `list_property_codes(..., progress = {})`.

**`grdecl_core/src/print/print_pipeline.cpp`**
- Хелпер `report(progress, stage, lo, hi, fraction)` — mappings стадии в диапазон
  [0,1] и проверка отмены.
- `make_monotonic()` — wrapper, не дающий индикатору «откатиться» назад при
  переборе альтернативных keyword.
- Веса стадий сборки:
  - `load` 0–5%, `parse COORD` 5–7%, `parse ZCORN` 7–20%, `parse ACTNUM` 20–25%;
  - `load property` 25–26%, `parse property` 26–30%;
  - `select` 30–40%, `rasterize` 40–75%, `components` 75–90%,
    `polygonize` 90–100%.
- Проверки отмены добавлены в `build_cells` (каждые 65536 ячеек), `rasterize`
  (примерно 1000 раз за проход), поиск компонент и `keep_largest_component`.
- `list_property_codes`: `load` 0–50%, `parse ACTNUM` 50–60%,
  `load property` 60–70%, `parse property` 70–100%.

**`grdecl_core/include/print/marching_tetrahedra.hpp` / `.cpp`**
- `using VoxelProgress = std::function<bool(double)>`.
- `polygonize(..., level, progress)` — проверка на каждом слое Z и финальный
  вызов с `1.0`.

### 2.4. C API для Petrel

**`grdecl_core/include/c_api/grdecl_c_api.hpp`**
```c
typedef int (*GrdeclProgressCallback)(double progress, const char* stage,
                                      void* user_data);

struct GrdeclPrintOptionsC {
    int code;
    double size_mm;
    double pitch_mm;
    double vertical_scale;
    int largest_body_only;
    /* новые поля в конце */
    double layer_pitch_mm;        // 0 → pitch_mm
    GrdeclProgressCallback progress;
    void* user_data;
};
```

**`grdecl_core/src/c_api/grdecl_c_api.cpp`**
- `to_options()` пробрасывает `layer_pitch_mm`.
- В `grdecl_build_print_mesh` callback оборачивается в `std::function`;
  при `Cancelled` → `set_error("cancelled")`, return `0`.
- `g_last_error` остался `thread_local`.

Важно: обе стороны (C++ и C#) обновлены синхронно; при пересборке DLL из старых
исходников нужно пересобрать и C#-плагин.

### 2.5. Qt GUI

**`CMakeLists.txt`**
- `find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)`;
- `Qt6::Concurrent` в `target_link_libraries(grdecl_viewer ...)`.

**`src/main_window/main_window.hpp`**
- Новые типы `PrintBuildOutcome`, `CodeListOutcome` (исключения ловятся в
  рабочем потоке, `QFuture` их не выбрасывает).
- Слоты `print_build_finished()`, `codes_finished()`.
- Хелперы `start_codes_load()`, `update_pending_status()`, `make_progress_dialog()`,
  `cleanup_progress()`, `cancel_pending_operation()`, `report_progress()`.
- Поля `progressDialog`, `printBuildWatcher`, `codeWatcher`, `operationCancel`,
  `pending_code`. Деструктор теперь объявлен явно и дожидается watcher'ов.
- Заголовок `print/print_pipeline.hpp` подключён напрямую (вместо forward-declaration).

**`src/main_window/main_window.cpp`**
- `stage_label()` — русские подписи стадий («Чтение deck...», «Дискретизация...», …).
- Деструктор: выставляет флаг отмены и `waitForFinished()` для обоих watcher'ов.
- `make_progress_dialog()` / `cleanup_progress()` / `cancel_pending_operation()`:
  единый диалог с кнопкой «Отмена», `Qt::WindowModal`, связь `canceled` → atomic flag.
- `report_progress()` вызывается **только в GUI-потоке** через
  `QMetaObject::invokeMethod(this, functor, Qt::QueuedConnection)`.
- `open_print_dialog()` больше не блокируется на `list_property_codes`: он
  сохраняет `pending_deck/property/keyword` и запускает `start_codes_load()`.
- `refresh_print_codes()` теперь обновляет `pending_keyword` (раньше сборка
  использовала устаревший keyword при смене комбобокса) и перезапускает загрузку.
- `build_print_model()` запускает `QtConcurrent::run`, блокирует кнопку «Построить»
  и подключает `finished` → `print_build_finished()`.
- `codes_finished()` / `print_build_finished()` закрывают диалог и либо применяют
  результат, либо показывают ошибку; при отмене — только статус «Отменено», без
  сообщения об ошибке.

### 2.6. Плагин Petrel 2018 (C#)

**`petrel/GrdeclPlugin/NativeCore.cs`**
- `[UnmanagedFunctionPointer(Cdecl)] delegate int ProgressCallback(double, string LPStr, IntPtr)`.
- `PrintOptions` дополнен полями `layer_pitch_mm`, `progress`, `user_data`.
- `BuildCancelledException : OperationCanceledException`.
- `BuildMesh(..., ProgressCallback progress = null)` получает указатель через
  `Marshal.GetFunctionPointerForDelegate`, держит делегат через `GC.KeepAlive`
  в `finally`, при ошибке `"cancelled"` бросает `BuildCancelledException`.

**`petrel/GrdeclPlugin/GrdeclPanel.cs`**
- Импорт `System.Threading`; поля `cancelButton`, `progressBar`, `cancellation`.
- UI: прогрессбар (0–100) и кнопка «Отмена» под кнопками «Построить»/«Сохранить STL».
- `BuildClick`: `CancellationTokenSource`, callback проверяет токен прямо в
  рабочем потоке (быстрая отмена ядра), троттлит обновления (≥1% или смена стадии).
- `CancelClick`: `cancellation.Cancel()`.
- `PostToUi(Action)` — безопасная отправка в UI с проверкой `IsDisposed` и
  перехватом `ObjectDisposedException`/`InvalidOperationException`.
- Обработка `BuildCancelledException` пишет в лог «Отменено.», не показывая ошибку.

### 2.7. Тесты

**`tests/test_print.cpp`**
- Полный прогон собирает стадии и fractions, проверяет монотонность, финальный
  `fraction > 0.999` и наличие стадий `load`, `rasterize`, `polygonize`.
- Отдельный тест: callback возвращает `false` → выбрасывается `grdecl_core::Cancelled`.

**`tests/test_c_api.cpp`**
- Все поля структуры инициализируются явно (`layer_pitch_mm = 0`, callback = nullptr).
- `count_progress` проверяет, что callback вызывается и получает `stage`.
- `cancel_progress` проверяет возврат `0`, `last_error == "cancelled"` и отсутствие меша.
- Добавлен `<cstddef>` для `uintmax_t`.

### 2.8. Документация

- **`TODO_PETREL.md`**: пункт прогресса отмечен выполненным; в панели отмечены
  прогрессбар и «Отмена»; добавлен пункт визуальной проверки в настоящем GUI.
- **`petrel/README.md`**: описаны callback и структура `GrdeclPrintOptionsC`
  (синхронность C++/C#), поведение при отмене; снято ограничение «прогресс не передаётся».

---

## 3. Что получили

### Сборка
```
cmake -S . -B build
cmake --build build -j 8
```
Без ошибок и предупреждений, все цели собраны: `grdecl_core`, `grdecl_viewer`,
`grdecl_cli`, `test_zcorn`, `test_parser`, `test_print`, `test_editor`, `test_c_api`,
`test_print_ach`.

### Тесты
```
ctest --test-dir build --output-on-failure
1/7 zcorn ...... Passed
2/7 parser ..... Passed
3/7 print ...... Passed
4/7 editor ..... Passed
5/7 c_api ...... Passed
6/7 cli_ach .... Passed
7/7 print_ach .. Passed
100% tests passed, 7 tests total
```

### Запуск GUI
```
QT_QPA_PLATFORM=offscreen timeout 5 ./build/grdecl_viewer
```
`exit=124` (таймаут) — процесс жил, без crash/Assertion.

### Проверка на реальных данных (раньше итерации)
- `ach`: `FLUIDS` коды `0` (358759 активных), `5` (108177); печать при дефолтах —
  211664 треугольника, watertight OK.
- `jurasic/j2-9.GRDECL` (246 МБ): разбор 12.73 с / 275 МБ, печать 31.09 с.
- `Mel/mel_ups_200.GRDECL` (1.6 ГБ): разбор 98.56 с / 2.1 ГБ, печать 130.6 с.
- После итерации монотонный прогресс и отмена проверены на `ach` в `test_print`.

### Состояние репозитория
```
378f822 feat: add progress reporting and cancellation to print pipeline
dea9d71 feat(gui): single import mode, print build step, edited-mesh export
f9fed7d perf(parser): stream GRDECL tokens instead of buffering whole deck
```
Untracked (не трогались): `TODO.md`, `ach/`, `js_version/`.

---

## 4. Ограничения и риски

- **C# не компилировался**: нет Windows VM, Petrel 2018 и Ocean SDK 2018.
  Код P/Invoke и registration-код `GrdeclModule.cs` требуют проверки на VM.
- **Визуальная проверка Qt не выполнялась**: под offscreen проверен только запуск;
  вид диалога и поведение кнопки «Отмена» нужно посмотреть в настоящем GUI.
- **Золотых STL нет** (`ach_code5_main_body.stl`, `ach_code5.stl`,
  `jurasic_code5.stl`, `mel_code5.stl`) — лежат в релизном ZIP в папке `STL`.
- **Petrel data model не подключена**: плагин читает `.GRDECL` с диска.
- `ach/` только читать; `TODO.md` и `js_version/` не удалять.
- Большие decks на внешнем HDD (`/run/media/kels/Data1/novatek/...`) только читать.
- Locale `ru_RU.UTF-8` раньше ломал `strtof`; парсер теперь независим от локали.

---

## 5. Следующие шаги

> Обновление 2026-11-30: пп. 1–2 и 5 закрыты (плагин загружается в Petrel 2018.2,
> полный цикл подтверждён, round-trip делает собственный `read_binary_stl()`),
> п. 3 снят пользователем — золотые STL не нужны. Актуальный список —
> `TODO_PETREL.md` и `docs/DESIGN_HANDOFF.md`.

1. Пользователь визуально проверяет GUI: диалог прогресса и «Отмена» на `ach`
   и на большом deck.
2. Когда появятся Windows ISO + Petrel 2018 + Ocean SDK 2018:
   поднять VM, сверить registration-код `GrdeclModule.cs`, `.pip`, P/Invoke
   `grdecl_core.dll`, dockable-панель и сохранение STL.
3. Получить путь к ZIP с золотыми STL и сравнить треугольники, габариты,
   объём, watertight и число тел.
4. Подключить чтение grid/property напрямую из Petrel data model.
5. По возможности — внешний round-trip STL через `trimesh` (сейчас модуль не установлен).

---

## 6. Полный список затронутых файлов

| Файл | Что изменилось |
|---|---|
| `grdecl_core/include/core/progress.hpp` | **новый**: `ProgressCallback`, `Cancelled`, хелперы |
| `grdecl_core/include/parser/parser.hpp` | `set_progress`, поля прогресса |
| `grdecl_core/src/parser/parser.cpp` | проверки отмены в `load`/`for_each_token`/`parse_keyword` |
| `grdecl_core/include/print/print_pipeline.hpp` | `PrintOptions::progress`, прогресс в `list_property_codes` |
| `grdecl_core/src/print/print_pipeline.cpp` | стадии, `report`, `make_monotonic`, проверки в rasterize/components |
| `grdecl_core/include/print/marching_tetrahedra.hpp` | `VoxelProgress`, параметр `progress` |
| `grdecl_core/src/print/marching_tetrahedra.cpp` | проверка по слоям Z и финальный 100% |
| `grdecl_core/include/c_api/grdecl_c_api.hpp` | `GrdeclProgressCallback`, новые поля опций |
| `grdecl_core/src/c_api/grdecl_c_api.cpp` | проброс callback, обработка `Cancelled` |
| `src/main_window/main_window.hpp` | outcome-структуры, watchers, слоты, хелперы |
| `src/main_window/main_window.cpp` | асинхронная загрузка кодов и сборка, диалог прогресса |
| `CMakeLists.txt` | Qt6 Concurrent |
| `petrel/GrdeclPlugin/NativeCore.cs` | delegate, поля структуры, `BuildCancelledException` |
| `petrel/GrdeclPlugin/GrdeclPanel.cs` | прогрессбар, «Отмена», `PostToUi` |
| `tests/test_print.cpp` | тесты монотонности и отмены |
| `tests/test_c_api.cpp` | тесты callback и отмены |
| `TODO_PETREL.md` | обновлённые статусы |
| `petrel/README.md` | описание C API и ограничений |
| `PROGRESS_REPORT.md` | **этот файл** |

Спокойной ночи.
