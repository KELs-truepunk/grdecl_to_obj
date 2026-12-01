# Зафиксированные версии окружения

Дата: 2026-11-30. Версии, на которых проект собирался/проверялся.

## Ядро, CLI, тесты (Linux)

| Компонент | Версия |
|---|---|
| CMake | 4.5.0 (на Windows VM — 4.5.1; минимум в `CMakeLists.txt` — 3.16) |
| Компилятор | GCC 16.2.1 (SUSE Linux) |
| Стандарт | C++17 |
| Threads | `find_package(Threads)`, `-pthread` на Linux |

## GUI (Qt6 + VTK)

| Компонент | Версия |
|---|---|
| Qt | 6.12.0 (`pkg-config Qt6Widgets`) |
| VTK | 9.7 (`/usr/lib64/cmake/vtk-9.7/vtk-config.cmake`) |
| Модули VTK | CommonCore, CommonDataModel, RenderingCore, RenderingOpenGL2, RenderingAnnotation, InteractionStyle, InteractionWidgets, GUISupportQt |

GUI собирается только при `-DGRDECL_BUILD_GUI=ON`; headless-сборка и DLL для
Petrel Qt/VTK не требуют.

## GUI (Qt6 + VTK, Windows 10/11)

| Компонент | Версия |
|---|---|
| Qt | 6.8 LTS, x64 MSVC 2022 (`QT_DIR`) |
| VTK | 9.x, собран из исходников с `VTK_MODULE_ENABLE_VTK_GUISupportQt=YES` (`VTK_DIR`) |
| Компилятор | MSVC 19.44 (VS 2022 Build Tools 17.14) |
| Пресет | `cmake --preset viewer-windows` |
| Деплой | `scripts\deploy_viewer_windows.cmd` (`windeployqt --compiler-runtime`) |

Готовые бинарники VTK с vtk.org не содержат `GUISupportQt`, поэтому VTK
собирается локально. Требуется desktop OpenGL 3.2+.

## Petrel 2018 (Windows VM)

| Компонент | Версия |
|---|---|
| Petrel | 2018.2, build `18.2.0.5333` (`Build 277161`) |
| Установка | `C:\Program Files\Schlumberger\Petrel 2018` |
| Ocean | сборки из `Public\Slb.Ocean.*.dll`, отдельный SDK не нужен |
| Target framework плагина | .NET **v4.7.2** |
| Petrel.exe / Ocean | собраны под .NET v4.6.1; рантайм — .NET 4.8 |
| MSVC | 19.44 (VS 2022 Build Tools 17.14) |
| MSBuild | 17.14 |
| Упаковщик | `PluginPackager.exe` из каталога Petrel |

Подробности подготовки VM и известных граблей — `apps/petrel_plugin/VM_SETUP.md` и
`apps/petrel_plugin/README.md`.
