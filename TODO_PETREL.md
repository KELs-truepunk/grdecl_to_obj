# TODO: GRDECL → печатная модель + плагин Petrel 2018

Ветка: `feature/grdecl-core-petrel-plugin`
Папка нового ядра: `libs/grdecl_core/`
Дата: 2026-11-28, обновлено 2026-12-01

Старый `TODO.md` не удалять — он остаётся историческим списком.

## 0. Контекст и принятые решения

- Текущее приложение: C++17 / Qt6 / VTK, читает GRDECL, показывает corner-point
  сетку и экспортирует OBJ / STL / PLY / VTK / VTU.
- `js_version/tyumen-petrel-stl/` — эталон печатного пайплайна:
  `petrel_to_stl.py` + .NET/WebView2 просмотрщик STL.
- Импорт в новом приложении — **только `.GRDECL`**. STL / OBJ / PLY / VTK / VTU —
  это экспорт.
- Второй режим импорта: «Импорт .GRDECL (для 3D-печати)». Тот же deck, но через
  печатный пайплайн: единое watertight-тело вместо набора кубиков.
- Свойства берём автоматически из папки `paramaters/` рядом с deck
  (варианты написания: `paramaters`, `parameters`, `Paramaters` — сравнивается
  без учёта регистра).
  Для `ach/ach.GRDECL` это `ach/paramaters/sat_zones.GRDECL`, keyword `FLUIDS`.
  Поддерживаются также `SAT_ZONES` (Mel), `SATNUM`, `PORO`: если запрошенный
  keyword отсутствует, используется первый найденный из этого списка.
- Печатный пайплайн делаем в C++ core library, без Qt/VTK.
- Редактор нужен и для обычной сетки, и для печатного меша:
  - обычная сетка: transform, clip по плоскости (через ACTNUM), удаление связных
    частей активных ячеек;
  - печатный меш: transform, clip с крышкой, удаление связных компонентов.
- Плагин Petrel: C# Ocean 2018, dockable-панель внутри Petrel, 3D-превью,
  вызов `grdecl_core.dll` через P/Invoke, сохранение STL / OBJ / PLY на диск.
- Qt-окно в Petrel не переносим. Standalone-просмотрщик остаётся отдельным.
- `ach/` только читаем, не изменяем.
- Petrel 2018 SDK и VM пока отсутствуют; плагин готовим кодом и инструкцией,
  сборка/тест — позже на Windows.
- Золотые STL (`ach_code5_main_body.stl`, `ach_code5.stl`, `jurasic_code5.stl`,
  `mel_code5.stl`) в репозитории отсутствуют — лежат в релизном ZIP в папке
  `STL`. **Решение пользователя (2026-11-30): не нужны.** Строгую метрическую
  проверку заменяем self-check: `ctest`, watertight, объём, детерминизм и
  round-trip собственного STL.

## 1. Структура репозитория

```
libs/grdecl_core/              — новое ядро без Qt/VTK
  include/                — публичные заголовки (parser, grid, print, editor, c_api)
  src/                    — реализация
apps/qt_viewer/src/main_window/          — Qt6 + VTK приложение (режимы «Сетка» и «Печать»)
apps/cli/                      — grdecl_cli
libs/grdecl_core/src/c_api/    — extern "C" API для P/Invoke
apps/petrel_plugin/GrdeclPlugin/      — Ocean 2018 C# solution (скелет + standalone-харнесс)
tests/                    — CTest: zcorn, parser, print, editor, c_api, ach
```

## 2. Этап 0. Ядро и исправление геометрии

- [x] Вынести `Parser`, `GridBuilder`, экспортёры в `grdecl_core` без Qt/VTK.
- [x] Сохранить публичное поведение текущего GUI.
- [x] Исправить индексацию ZCORN в `src/grid_builder/grid_builder.cpp`:
  - [x] убрать `cell_idx * 8`;
  - [x] использовать `idx = ((2*k + dz) * (2*ny) + 2*j + dy) * (2*nx) + 2*i + dx`;
  - [x] явно зафиксировать привязку углов к пилларам;
  - [x] привести порядок 8 вершин к `vtkHexahedron`.
- [x] Зафиксировать соглашение по Z: `z = -depth`, как в `petrel_to_stl.py`.
- [x] Проверить/поправить ориентацию камеры в обычном просмотре после смены знака
      (пользователь подтвердил корректный вид).
- [x] Добавить тесты:
  - [x] контрольные пиллары `(0,0)`, `(10,10)`, `(20,20)`, `(50,30)`, `(100,100)`
        с точностью `1e-2` (исходные данные округлены, `1e-3` слишком строго);
  - [x] сетка 1×1×1;
  - [x] синтетическая сетка 2×1×1 — ловит старую индексацию `cell_idx * 8`;
  - [x] RLE `n*value` и `n*` (повтор предыдущего значения);
  - [x] `D`/`d`-экспонента;
  - [x] INCLUDE, вложенность и защита от циклов.
- [x] Добавить CLI-цель `grdecl_cli` для проверки ядра без GUI.
- [x] Валидация размеров массивов против `SPECGRID`
      (`parser/deck_validation.hpp`): `COORD = 6*(NX+1)*(NY+1)`,
      `ZCORN = 8*NX*NY*NZ`, `ACTNUM/property = NX*NY*NZ`. Ошибка называет
      keyword, ожидаемое/фактическое число значений и файл. Отсутствующий
      `ACTNUM` для обычной сетки допустим. Тесты — в `parser` и `print`;
      проверено на сокращённом `ZCORN` в CLI.
- [x] Проверить на `ach/ach.GRDECL`, что сетка строится без ошибок.
- [ ] Полный перебор всех пилларов для проверки top ZCORN не использовать:
      на границе top ZCORN может быть ниже верха пиллара из COORD.

## 3. Этап 1. Печатный пайплайн в C++

- [x] Порт логики `petrel_to_stl.py`:
  - [x] выбор активных ячеек по коду свойства (`ACTNUM > 0 && property == code`);
  - [x] режим «все активные ячейки» (`--all`, `PrintOptions::all_cells`):
        печать всей сетки по `ACTNUM`, без файла свойства и кода;
  - [x] построение 8 углов выбранных ячеек;
  - [x] масштаб `size-mm`, `vertical-scale`, `pitch-mm`, `layer-pitch-mm`;
  - [x] voxel-сэмплинг по 6 тетраэдрам на ячейку;
  - [x] полигонизация level 0.55 (marching tetrahedra вместо marching cubes —
        замкнутая поверхность без внешних таблиц);
  - [x] сдвиг в минимум и перевод в мм;
  - [x] бинарный STL;
  - [x] проверка watertight / winding / объёма;
  - [x] опция «только наибольшее связное тело»;
  - [x] round-trip проверка STL: `read_binary_stl()` читает записанный файл
        обратно; тест `print` сравнивает треугольники, координаты (с точностью
        до float), watertight и объём. Внешние инструменты и золотые STL
        не используются по решению пользователя.
- [x] Прогресс и отмена: `libs/grdecl_core/include/core/progress.hpp`,
      callback в `PrintOptions` и `Parser`, C API
      `GrdeclProgressCallback` (0 = отмена), Qt `QProgressDialog` + `QtConcurrent`
      и Petrel `ProgressBar` + «Отмена». teсты: `print`, `c_api`.
- [x] Производительность (2026-11-30):
  - [x] Замер по стадиям — цель `grdecl_bench` (включая контрольную сумму
        вершин для проверки детерминизма).
  - [x] Парсер читает `COORD`/`ZCORN`/`ACTNUM` и свойство за **один проход**
        вместо четырёх; `pow10` заменяет `std::pow` на 11M чисел ZCORN.
  - [x] `polygonize` распараллелен по z-слоям (`std::thread`, до 8 потоков),
        буферы склеиваются строго по порядку слоёв; `GRDECL_NO_THREADS=1`
        отключает потоки для отладки.
  - [x] `validate_mesh` использует плоскую хэш-таблицу рёбер вместо `std::map`.
  - [x] `ach`: 1.24 s → ~0.85–0.92 s; 211 664 треугольника, объём 175.767 мм³,
        watertight; контрольная сумма одинакова в последовательном и
        параллельном режиме. `ctest` 7/7.
  - [ ] `GridBuilder` не распараллеливали: он занимает ~0.04 s (4 % времени).
  - [ ] `rasterize` не трогали: ~0.03 s.
- [x] Лимит размера sampling-сетки (80M вокселей — ниже 250M в Python,
      чтобы уложить метки связности в память).
- [x] Параметры по умолчанию как в эталоне:
  `size-mm=140`, `vertical-scale=1`, `pitch-mm=0.25`,
  `layer-pitch-mm = pitch-mm`, код `5`.
- [x] Сравнение с золотыми STL **снято по решению пользователя (2026-11-30)**.
  Вместо этого: `ctest` 7/7, watertight + consistent winding, объём, тела,
  детерминированная контрольная сумма меша и round-trip собственного STL.
- [ ] Визуально проверить в настоящем GUI диалог прогресса и кнопку «Отмена»
  (under offscreen проверен только запуск).

## 4. Этап 2. Вкладка «Модель для печати»

- [x] Переключатель режима импорта («Обычная сетка» / «Модель для печати»)
      и одна кнопка «Открыть .GRDECL».
- [x] Диалог импорта:
  - [x] deck;
  - [x] автоопределение папки `paramaters/` и файлов свойств;
  - [x] список найденных keyword (FLUIDS/SAT_ZONES/SATNUM/PORO) с ручным выбором;
  - [x] список кодов с числом активных ячеек, код 5 по умолчанию;
  - [x] чекбокс «Все активные ячейки (ACTNUM)»: печать всей сетки без выбора
        свойства и кода (Qt, Petrel, C API);
  - [x] `size-mm`, `vertical-scale`, `pitch-mm`;
  - [x] `layer-pitch-mm` в GUI (по умолчанию равен `pitch-mm`);
  - [x] «только наибольшее тело»;
  - [x] отдельная кнопка «Построить печатную модель»: импорт только готовит
        deck/свойство, тяжёлая сборка запускается отдельно.
- [x] Показ единого triangle-меша в VTK.
- [x] Статистика: треугольники, габариты в мм, объём, watertight, число тел
      (сейчас ещё не показывается сетка сэмплирования — она есть в `PrintResult`).
- [x] Экспорт STL из этого режима.
- [x] Экспорт OBJ/PLY из этого режима (с учётом правок редактора).
- [x] Сохранить обычный режим «Открыть .GRDECL» без изменений.

## 5. Этап 3. Редактор 3D-модели

Общее:

- [x] Undo/redo (глубина 10 шагов).
- [x] Сброс к исходному состоянию.
- [x] Проверка watertight/объёма после операций (в тесте ядра).

Обычная сетка:

- [x] Transform: move/rotate/scale, «на стол», центрирование.
- [x] Clip по плоскости: скрытие ячеек через ACTNUM.
- [x] Удаление связных частей активных ячеек.
- [x] Экспорт результата: OBJ/STL/PLY/VTK/VTU пишут только видимые ячейки
      (Z-Scale, clip, удаление частей); для OBJ добавлен `export_cells()` без dims/actnum.

Печатный меш:

- [x] Transform: move/rotate/scale, «на стол», центрирование.
- [x] Clip с крышкой (собственная реализация в ядре, без VTK).
- [x] Удаление связных компонентов, «оставить наибольшее тело».
- [x] Экспорт STL/OBJ/PLY с учётом правок.

Редактор вынесен в `libs/grdecl_core/include/editor/mesh_editor.hpp` и подключён
к обоим режимам GUI; тест `editor` проверяет transform/clip/undo/redo и то,
что после clip поверхность остаётся watertight.

## 6. Этап 4. Плагин Petrel 2018 (Ocean)

- [x] Создать `apps/petrel_plugin/GrdeclPlugin` (C#): csproj, P/Invoke, панель, превью, харнесс.
- [x] Целевой framework: **v4.7.2** (v4.6.1 targeting pack на VM неполный →
  MSB3644), Ocean-сборки из `C:\Program Files\Schlumberger\Petrel 2018\Public`.
- [x] Ocean module (`PetrelModule`, `[assembly: ModuleAttribute]`) и dockable-окно
  (`ToggleWindow` → `GrdeclWindow`). `ToggleWindowManifest` добавляется в
  `ModuleManifest` в `OnLoad` — Petrel регистрирует окно сам.
  Окно открывается через **View → Window** → `GRDECL` (только при открытом
  проекте).
- [x] Ribbon-команда `GrdeclPlugin.ShowWindow`:
  - `GrdeclCommand.cs` — `SimpleCommandHandler`, открывает `GrdeclWindow`;
  - регистрация в `OnIntegrate` через `PetrelSystem.CommandManager`;
  - `PetrelConfig.xml` (embedded resource) добавляет кнопку `GRDECL` в
    `Platform.CommandGroups.InsertObjects` в `OnIntegratePresentation`.
  - [x] Проверено в Petrel 2018.2: кнопка на ribbon работает. Если в другой
        сборке группа `InsertObjects` называется иначе — fallback
        **View → Window → GRDECL**; при необходимости правится
        `PetrelConfig.xml`.
- [x] Dockable-панель (WinForms UserControl) с вкладками:
  - [x] «Данные»: deck, файл свойства, keyword (список из файла), код
        (список с активными/всего ячейками), «Построить»;
  - [x] «Параметры»: размер, шаг XY, шаг Z, вертикаль, largest;
  - [x] «Редактор»: undo/redo/сброс, сдвиг Z, поворот 90°, «на стол»,
        «центр XY», отсечение Z, largest, удаление мелких, статистика;
  - [x] «Экспорт»: STL/OBJ/PLY текущего состояния после правок;
  - [x] лог (ошибки красным), `ProgressBar`, подпись стадии и кнопка «Отмена»;
  - [x] статус как в Qt: свойство/код, клетки, треугольники, тела, габариты,
        объём, `watertight`;
  - [x] код по умолчанию 5, иначе самый крупный по активным ячейкам (как в Qt);
  - [x] «Построить» неактивна, пока не выбраны deck/свойство/keyword/код;
  - [x] 3D-превью: программный Z-буфер + кэш проекции вместо 200k GDI+-вызовов
        и сортировки списка объектов (вращение, зум, сброс, адаптивный размер).
- [x] Handle-API в `grdecl_core` для панели: списки keyword/кодов, модель с
      редактором (`grdecl_model_*`), статистика (`GrdeclStatsC`: код, клетки,
      тела, объём, watertight, keyword) и экспорт.
- [x] Тест `c_api` проверяет новые поля статистики; CTest 7/7 проходит.
- [ ] Чтение grid/property напрямую из Petrel data model (сейчас файлы на диске).
- [x] P/Invoke `grdecl_core.dll` (x64, cdecl) — цель `grdecl_core_shared` в CMake.
- [x] Экспорт меша на диск: STL, OBJ, PLY (`grdecl_write_stl/obj/ply` в C API).
- [x] Сборка `.pip` (`PluginPackager.exe /p`, 87 КБ, `Plugin.xml` + manifest + DLL).
- [x] Скрипт установки без Plugin Manager: `apps/petrel_plugin/install_plugin.ps1`
      (распаковка `.pip`, копирование в `Extensions\GrdeclPlugin`, запись в
      пользовательский `PluginManagerSettings.xml` с бэкапом).
- [x] Проверить появление окна `GRDECL` внутри Petrel 2018.2 — окно открывается
      через **View → Window**, панель пристыковывается (лог
      `%TEMP%\GrdeclPlugin.log`).
- [x] Проверен в Petrel полный цикл: deck → свойство → «Построить» → STL/OBJ/PLY
      (подтверждено пользователем 2026-11-30).
- [x] Инструкция для VM: `apps/petrel_plugin/README.md`.
- [x] Fallback: standalone-харнесс `Program.cs` позволяет проверить панель без Petrel.

## 7. Этап 5. Сборка, упаковка, документация

- [x] CMake presets для Linux и Windows: `CMakePresets.json`
      (`core-linux`, `core-windows`, `viewer`).
- [x] Отдельные цели: `grdecl_core`, `grdecl_core_shared` (Windows), `grdecl_cli`,
      `grdecl_bench`, `grdecl_export`, `grdecl_viewer`.
- [x] Корневой `README.md`: сборка, запуск, параметры печатного режима.
- [x] README для Petrel-плагина (`apps/petrel_plugin/README.md`).
- [x] Тесты в CTest (8 тестов, включая `ach` и пакетный экспорт).
- [x] Зафиксировать версии Qt/VTK/MSVC/Ocean: `docs/ENVIRONMENT.md`.

## 8. Критерии готовности

- [x] `ach/ach.GRDECL` загружается, ZCORN-тесты проходят.
- [x] Печатный режим даёт watertight STL в мм.
- [x] Метрики проходят согласованные проверки: watertight, объём, тела,
      детерминизм, round-trip STL. Сравнение с золотыми STL снято пользователем.
- [x] Редактор не ломает watertight печатного меша (проверено в тесте).
- [x] Ocean-плагин собирается на Windows с Ocean SDK 2018
      (сборки `Public\Slb.Ocean.*`, отдельный SDK не нужен).
- [x] Плагин загружается в Petrel и открывает панель.
- [x] Плагин внутри Petrel проходит цикл deck → свойство → STL/OBJ/PLY.
- [x] Есть инструкция для повторной сборки на VM (`apps/petrel_plugin/README.md`).

## 9. Риски

- [x] Petrel SDK/VM отсутствуют — сборка плагина откладывается. (VM есть, SDK не нужен.)
- [x] 3D-превью внутри Petrel может конфликтовать с OpenGL/Petrel UI:
      превью на GDI+ (`Bitmap` + Z-буфер), без OpenGL. Производительность на
      200k треугольников обеспечена кэшем проекции и растеризацией одним Bitmap.
- [x] Ломаный Petrel может не загрузить самописный модуль. (Загружает.)
- [x] Золотые STL отсутствуют — строка снята пользователем 2026-11-30;
      контроль через self-check (watertight, объём, round-trip, ctest).
- [x] Парсер переписан на потоковый: deck и токены не собираются в память,
      RLE расширяется сразу в `vector<float>` (проверено на `jurasic` 246 МБ
      и `Mel` 1.6 ГБ).
- [ ] Большие сетки: память обычного режима (`24 float` на активную ячейку)
      и скорость voxel-сэмплинга.
- [ ] `ach/` нельзя изменять.

## 10. Проверено на Windows VM (2026-11-29)

- Petrel 2018.2 (build `18.2.0.5333`), `C:\Program Files\Schlumberger\Petrel 2018`.
- Ocean-сборки лежат в `Public\`: `Slb.Ocean.Core.dll`, `Slb.Ocean.Petrel.dll`,
  `Slb.Ocean.Petrel.UI.Controls.dll`, `Slb.Ocean.Petrel.UI.Wpf.Controls.dll`,
  `Slb.Ocean.Petrel.Configuration.dll`.
- Целевой .NET: `Slb.Ocean.Core` → v4.5, `Slb.Ocean.Petrel`/`Petrel.exe` → **v4.6.1**.
  Targeting pack v4.6.1 установлен.
- Toolchain: MSVC 19.44 (VS 2022 Build Tools 17.14), MSBuild 17.14, CMake 4.5.1,
  Git 2.56.
- `cmake -DGRDECL_BUILD_GUI=OFF` собирает `grdecl_core.dll` и `grdecl_cli.exe`
  без правок исходников (POSIX-заголовков в ядре нет).
- `dumpbin /exports` → **19 символов** (полный список в `apps/petrel_plugin/README.md`);
  имена совпадают с `NativeCore.cs`.
- Standalone-харнесс собран (`msbuild ... /p:OutputPath=bin\x64\Release\`),
  открывается и строит `ach`: 211 664 треугольника.
- Упаковщик: `PluginPackager.exe` (`/p` pack, `/g` meta, `/m` merge, `/h` help).
  `.pip` = zip: `Plugin.xml` + `<Assembly>_Manifest.xml` + DLL.
- Ocean API: `ModuleAttribute(Type)` на уровне assembly, `PetrelModule.OnLoad`,
  `ModuleManifest.Add(Manifest)`, `ToggleWindowManifest { Id, Factory }`,
  `IToggleWindowService.Add/Remove`, `CommandManifest.Create(...)`.
- [x] Уточнено: `ToggleWindowTypeSupport` (`All=0`, `Some=1`, `None=2`),
      `PluginEntity` — наследник `Slb.Ocean.Core.Plugin`, `IPlugin` не нужен,
      типы `PluginIdentifier`/`ModuleReference`/`ModuleTrust` сверены по IL.
- [x] Плагин пишет `%TEMP%\GrdeclPlugin.log`; `NativeCore` явно грузит
      `grdecl_core.dll` из каталога сборки через `LoadLibrary`.
- [x] Целевой .NET: **v4.7.2** (v4.6.1 targeting pack на VM неполный → MSB3644).
- [x] Добавлены `docs/PROJECT_MAP.md` (карта репозитория),
      `docs/UI_INVENTORY.md` (список контролов для дизайнера, актуализирован
      2026-11-30 по `GrdeclPanel.cs`) и `docs/DESIGN_HANDOFF.md`.
- [x] Плагин загружается в Petrel 2018.2, окно `GRDECL` открывается.
      Найденные причины прошлых неудач:
  - Petrel читает **пользовательский** `%APPDATA%\Schlumberger\Petrel\2018\
    PluginManagerSettings.xml`, а не `ProgramData`;
  - `<CodeBase>` должен быть абсолютным: `PluginPackager /m` пишет
    `Extensions\GrdeclPlugin`, и Petrel падает с `System.UriFormatException`
    в `PluginRuntimeManager.ValidatePluginAssemblies`;
  - регистрация в двух провайдерах (user + machine) даёт предупреждение
    «Plug-in is registered in more than one provider»;
  - окно видно только при открытом проекте; вкладка подписывается через
    `ToggleWindow.ToString()`.
- [x] Переезд в `libs/` + `apps/` выполнен досрочно по просьбе пользователя
      (2026-11-30): `libs/grdecl_core`, `apps/{cli,qt_viewer,petrel_plugin}`,
      тесты остались в корне. Пути в CMake, скриптах и документации обновлены,
      README добавлены в каждый каталог. Шапки-комментарии — частично
      (см. `docs/PROJECT_MAP.md`).

## 11. UI-стиль (макет Canva) — только Qt-приложение

**Решение 2026-12-01:** по макету Canva оформляем **только** `apps/qt_viewer`.
Dockable-панель Petrel остаётся в нативном стиле хоста и не перекрашивается —
так она не конфликтует с темой Petrel. `docs/DESIGN_HANDOFF.md` остаётся
полезен как перечень контролов.

Макета пока нет; до его получения стилизацию не начинаем.

- [ ] Получить макет Canva (ссылка/экспорт) и зафиксировать палитру: hex-цвета,
      шрифты, радиусы, отступы, состояния кнопок.
- [ ] Вынести токены стиля в одно место (`resources/style.qss` + константы),
      чтобы смена палитры была правкой одного файла.
- [ ] Стилизовать Qt-окно: сайдбар/вкладки, поля, кнопки, чекбоксы, спинбоксы,
      прогресс, статусбар, диалоги.
- [ ] VTK-область: фон, рамка и оверлеи (прогресс, подписи) — QSS сам рендер
      не красит.
- [ ] Проверить шрифт: разрешена ли лицензией поставка вместе с приложением.
- [ ] Сверить скриншоты с макетом по цветам и отступам.

Отложено (вне текущего объёма): стилизация панели плагина, `Theme.xaml`,
`ElementHost`, standalone-харнесс со стилем — ~~пункты прежнего плана~~.

## 12. Qt-версия до уровня плагина (2026-12-01)

### 12.1 Вкладки как в плагине

Сейчас Qt-окно — `QTabWidget` с четырьмя вкладками, как в `GrdeclPanel.cs`.

- [x] Заменить сайдбар на `QTabWidget`: «Данные», «Печать», «Редактор»,
      «Экспорт» — состав и порядок как в `GrdeclPanel.cs`.
- [x] 3D-вьюпорт оставить постоянным справа; вкладки — только параметры.
- [x] Сохранить текущее поведение: импорт `.GRDECL`, режимы «Сетка»/«Печать»,
      прогресс и отмена, горячие клавиши. Смена режима переключает вкладку.
- [x] Обновить `docs/UI_INVENTORY.md`.
- [ ] Снять скриншоты вкладок для документации (на VM с нормальным GPU).

### 12.2 Сглаживание в редакторе

- [x] Добавить сглаживание меша в `libs/grdecl_core/src/editor` +
      заголовок в `include/editor`: `MeshEditor::smooth(iterations, strength)`.
- [x] Алгоритм: Taubin (λ-проход + μ-проход), сварка совпадающих вершин по
      координате, усреднение по рёбрам. Топология не меняется.
- [x] Параметры в UI: число итераций и сила; кнопка «Сгладить поверхность»
      во вкладке «Редактор».
- [x] Watertight сохраняется по построению; тест в `tests/test_editor.cpp`
      проверяет число треугольников, watertight, winding и объём (±10%).
- [x] Undo/redo: сглаживание кладёт снимок в общий стек.
- [ ] Применять к обычной сетке (сейчас сознательно только печатный меш:
      corner-point геометрия должна оставаться точной).
- [ ] Добавить в C API и панель Petrel (по возможности).

### 12.3 Оси XYZ со стрелками

- [x] Qt: `vtkAxesActor` + `vtkOrientationMarkerWidget` в левом нижнем углу
      вьюпорта (viewport 0.18), подписи X/Y/Z, синхронизация с камерой.
      Создаётся в `showEvent`, когда интерактор уже готов.
- [x] Переключатель «Показывать оси XYZ» в панели (по умолчанию включён).
- [ ] Плагин Petrel: триада осей со стрелками в углу GDI+ превью, поворот по
      текущей камере.
- [ ] Учесть ориентацию `z = -depth` (Z вверх) и масштаб сцены в плагине.

## 13. Установщики: два независимых продукта (2026-12-01)

Решение: плагин и Qt-приложение распространяются **отдельными** установщиками.
Объединять нельзя: плагину нужны Petrel и права администратора, приложению —
нет; обновляются они независимо.

| | Плагин Petrel | Qt-приложение |
|---|---|---|
| Скрипт | `installer/GrdeclPlugin.iss` | `installer/GrdeclViewer.iss` |
| Права | администратор | обычный пользователь |
| Каталог | `<Petrel>\Extensions` | `%LOCALAPPDATA%\Programs\GRDECL Viewer` |
| Зависимость | Petrel 2018.2 | нет |
| Размер | единицы МБ | ~80–150 МБ (Qt + VTK) |

### 13.1 Плагин — готов, ждёт артефакт

- [x] `installer/GrdeclPlugin.iss`: мастер, выбор каталога Petrel, проверка
      `Petrel.exe`, требование закрытого Petrel, регистрация, uninstall.
- [x] `apps/petrel_plugin/uninstall_plugin.ps1`.
- [ ] Получить от пользователя `GrdeclPlugin.pip` (собирается на VM через
      `apps\petrel_plugin\package.cmd`).
- [ ] Собрать `artifacts\GRDECL-Petrel2018-1.0.0-setup.exe` через `ISCC.exe`.
- [ ] Проверить установку/удаление на чистой VM с Petrel 2018.2.
- [ ] Загрузить `setup.exe` в draft Release `v1.0.0`.

### 13.2 Qt-приложение — делать с нуля

- [x] Добавить `install()`-правила в `CMakeLists.txt`: `grdecl_viewer` в
      корень префикса + `README.md` и `THIRD_PARTY_NOTICES.md`.
- [x] Новый пресет `viewer-windows` (`Visual Studio 17 2022`, x64,
      `GRDECL_BUILD_GUI=ON`, `CMAKE_PREFIX_PATH` из `QT_DIR`/`VTK_DIR`).
- [x] Скрипт `scripts/deploy_viewer_windows.cmd`:
      `cmake --install` → копирование `vtk*.dll` → `windeployqt --release
      --no-translations --compiler-runtime` → portable ZIP. Проверяет наличие
      `platforms\qwindows.dll` и `Qt6Widgets.dll`.
- [x] `installer/GrdeclViewer.iss`: per-user установка в
      `%LOCALAPPDATA%\Programs`, ярлык в «Пуск», опциональный ярлык на рабочем
      столе, uninstaller, мастер и иконки.
- [x] MSVC runtime: `windeployqt --compiler-runtime` (без прав администратора).
- [x] Лицензии: `THIRD_PARTY_NOTICES.md` (Qt LGPLv3, VTK BSD, MSVC runtime).
      Полный текст LGPLv3 приложить отдельным файлом в `licenses\` перед
      публичным релизом.
- [x] Подпись кода: сертификата нет → выпускаем без подписи, предупреждение
      про SmartScreen — в README.
- [ ] Проверить установку/удаление на чистой Win10/Win11 без Qt и VTK.
- [x] Научить приложение принимать путь к `.GRDECL` аргументом командной
      строки (нужно для ассоциации файлов): `grdecl_viewer deck.GRDECL`,
      `grdecl_viewer --print deck.GRDECL`.
- [x] Ассоциация `.GRDECL` в per-user установщике: HKCU
      `Software\Classes`, пункт «Связать файлы .GRDECL», `ChangesAssociations`.
- [ ] Проверить ассоциацию и открытие двойным кликом на чистой Win10/Win11.
- [ ] Загрузить `setup.exe` и portable ZIP в draft Release `v1.0.0`.

## 14. Порт Qt-приложения на Windows 10/11 (2026-12-01)

Сейчас Qt-вариант **на Windows не собирался ни разу**: пресет `viewer` —
`Unix Makefiles`, `docs/ENVIRONMENT.md` фиксирует Qt/VTK только для Linux,
README описывает Windows-сборку только с `-DGRDECL_BUILD_GUI=OFF`.

### 14.1 Сборка

- [ ] Зафиксировать версии: **Qt 6.8 LTS** (x64 MSVC 2022) и **VTK 9.x**,
      собранный из исходников с `-DVTK_MODULE_ENABLE_VTK_GUISupportQt=YES`.
      Готовые бинарники VTK с vtk.org этот модуль не содержат.
- [ ] Обновить `docs/ENVIRONMENT.md`: раздел «GUI (Windows)» с версиями
      Qt/VTK/MSVC и командами сборки VTK.
- [ ] Проверить `CMakeLists.txt` на MSVC: `/permissive-`, `/utf-8`,
      предупреждения, `WIN32` для `grdecl_viewer` (без консольного окна).
- [ ] Собрать `grdecl_viewer.exe` на VM и запустить на `ach/ach.GRDECL`.
- [ ] Прогнать `ctest` в Windows-сборке (ядро + GUI-тесты, если есть).

### 14.2 Совместимость и проверка

- [ ] Матрица: Windows 10 22H2 и Windows 11 23H2/24H2, чистые VM без Qt/VTK.
- [ ] Проверить OpenGL: VTK требует desktop OpenGL 3.2+. На RDP и VM без GPU
      возможен софтверный рендер — замерить скорость на `ach` и записать
      результат в `docs/ENVIRONMENT.md`.
- [ ] HiDPI: масштаб 100/125/150/200%, проверить вьюпорт и панели.
- [ ] Пути с кириллицей и пробелами: импорт, экспорт, property рядом с deck.
- [ ] Проверить, что приложение не требует установленных Qt/VTK (только
      файлы из своей папки).
- [ ] Проверить `.GRDECL`-ассоциацию и открытие файла двойным кликом.

### 14.3 Документация и релиз

- [ ] README: раздел «Windows: Qt-приложение» — сборка, portable ZIP,
      установщик, предупреждение SmartScreen.
- [ ] `apps/qt_viewer/README.md`: требования Windows и известные ограничения.
- [ ] Добавить `GRDECL-Viewer-1.0.0-win64-portable.zip` и
      `GRDECL-Viewer-1.0.0-setup.exe` в Release `v1.0.0`.
- [ ] Обновить `RELEASE_NOTES.md`: два установщика, поддерживаемые ОС,
      размеры, известные ограничения.
