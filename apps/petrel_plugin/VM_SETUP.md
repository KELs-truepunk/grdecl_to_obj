# Что поставить на Windows VM для сборки плагина Petrel 2018

Это минимальный набор. **Qt6 и VTK НЕ нужны**: собираем только ядро + DLL
(`-DGRDECL_BUILD_GUI=OFF`). GUI остаётся на Linux.

VM: Windows x64, 8+ ГБ RAM, 60+ ГБ на диске, сеть для GitHub и winget.

---

## 1. Обязательный софт

| # | Программа | Зачем | Проверка |
|---|---|---|---|
| 1 | **Git for Windows** | `git clone` репозитория с GitHub | `git --version` |
| 2 | **CMake ≥ 3.16** | конфигурация и сборка `grdecl_core.dll` | `cmake --version` |
| 3 | **Visual Studio 2022 Build Tools** | MSVC x64 + C++17 + MSBuild для C# | `cl`, `msbuild -version` |
| 4 | **MSVC v143 + Windows 10 SDK** | компиляция C++ ядра | входит в п.3 |
| 5 | **MSVC v141** (toolset VS 2017) | на случай требований Ocean SDK 2018 | доп. компонент п.3 |
| 6 | **.NET Framework 4.7.2 targeting pack** | сборка C#-плагина | доп. компонент п.3 |
| 7 | **Petrel 2018 x64** (официальный) | среда плагина | `Help → About` |
| 8 | **Ocean SDK 2018** той же версии | API, примеры, упаковка `.pip` | папка с `Ocean.Core.dll` |
| 9 | **7-Zip** | распаковка дистрибутивов и `.pip` | `7z` в контекстном меню |

### Не ставь (не понадобится)
- Qt6, VTK — только для desktop-viewer, на VM не собираем;
- MinGW / MSYS2 — используем MSVC;
- Python — не нужен: сравнение с золотыми STL снято, контроль идёт через
  `ctest` и round-trip собственного STL.

---

## 2. Установка через winget (PowerShell от имени администратора)

```powershell
winget install --id Git.Git -e --accept-source-agreements --accept-package-agreements
winget install --id Kitware.CMake -e --accept-package-agreements
winget install --id 7zip.7zip -e --accept-package-agreements

winget install --id Microsoft.VisualStudio.2022.BuildTools -e --accept-package-agreements `
  --override "--wait --quiet --norestart `
    --add Microsoft.VisualStudio.Workload.VCTools `
    --add Microsoft.VisualStudio.Workload.ManagedDesktopBuildTools `
    --add Microsoft.VisualStudio.Component.VC.v141.x86.x64 `
    --add Microsoft.Net.Component.4.7.2.TargetingPack `
    --add Microsoft.VisualStudio.Component.Windows10SDK.19041 `
    --includeRecommended"
```

Если `winget` не работает, ставь вручную:
- Git: https://git-scm.com/download/win
- CMake: https://cmake.org/download/
- Build Tools: https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022
  в installer отметь **Desktop development with C++** и **.NET desktop build tools**,
  а во вкладке «Individual components» — **MSVC v141**, **.NET Framework 4.7.2 targeting pack**, **Windows 10 SDK**.

> Если Ocean SDK 2018 потребует именно Visual Studio 2017 — доставим
> **VS 2017 Build Tools** дополнительно. Это определим по документации SDK.

---

## 3. Petrel и Ocean SDK

1. Поставить **официальный Petrel 2018** с рабочей лицензией.
2. Поставить **официальный Ocean SDK 2018**, точно совпадающий с билдом Petrel.
   Скачивать только из официального источника (SLB Software Center / то, что дал куратор).
   С взломанными сборками плагин может не загрузиться — нужна настоящая версия SDK.
3. Узнать точную версию:
   ```powershell
   (Get-Item "C:\Program Files\Schlumberger\Petrel 2018\Petrel.exe").VersionInfo | Format-List
   ```
   или `Help → About` в Petrel. Записать номер билда.
4. Найти SDK: обычно `C:\Program Files\Schlumberger\Ocean 2018\`,
   рядом с Petrel или отдельная папка. Должны быть `Ocean.Core.dll`,
   `Petrel.Core.dll`, `Petrel.GuiFramework.dll`, `samples/`, `templates/`
   и утилита упаковки плагина.

---

## 4. Проверка toolchain

Открой **「Developer PowerShell for VS 2022」** (или `x64 Native Tools Command Prompt`):

```powershell
git --version
cmake --version
cl
msbuild -version
```

`cl` и `msbuild` должны запускаться. Если `cl` не найден — ты не в том терминале.

---

## 5. Доставка кода и первая сборка

```powershell
git clone -b feature/grdecl-core-petrel-plugin https://github.com/KELs-truepunk/grdecl_to_obj.git C:\work\grdecl
cd C:\work\grdecl
cmake -S . -B build-win -A x64 -DGRDECL_BUILD_GUI=OFF
cmake --build build-win --config Release --target grdecl_core_shared grdecl_cli
dumpbin /exports build-win\Release\grdecl_core.dll
```

Ожидаемые экспорты (19 символов, полный список — в `apps/petrel_plugin/README.md`):

- `grdecl_find_property_file`, `grdecl_build_print_mesh`, `grdecl_free_mesh`,
  `grdecl_last_error`, `grdecl_write_stl`, `grdecl_write_obj`, `grdecl_write_ply`;
- `grdecl_list_property_keywords`, `grdecl_list_property_codes`;
- `grdecl_model_create`, `grdecl_model_destroy`, `grdecl_model_load_print`,
  `grdecl_model_mesh`, `grdecl_model_edit`, `grdecl_model_undo`,
  `grdecl_model_redo`, `grdecl_model_reset`, `grdecl_model_stats`,
  `grdecl_model_export`.

Для замера производительности можно дополнительно собрать цель `grdecl_bench`:

```powershell
cmake --build build-win --config Release --target grdecl_bench
```

> `ach/` в репозиторий не входит. Для первого smoke-теста можно взять любой
> небольшой `.GRDECL` или синтетический deck из `tests/test_c_api.cpp`.

---

## 6. Дальше (после п.5)

1. Собрать standalone-харнесс `GrdeclPlugin.csproj` без `OCEAN_SDK`.
2. Проверить P/Invoke, прогресс, отмену и запись STL.
3. Подключить Ocean SDK, дописать `GrdeclModule.cs`, собрать `.pip`, поставить в Petrel.
4. Зафиксировать версии в `apps/petrel_plugin/README.md`.
