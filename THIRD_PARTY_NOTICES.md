# Third-party notices

`grdecl_viewer` использует следующие сторонние библиотеки. Они поставляются
в виде динамических библиотек (DLL/SO) и не изменяются.

## Qt 6

- Лицензия: **LGPLv3** (используется динамическая линковка).
- Требования LGPLv3: пользователь должен иметь возможность заменить
  библиотеки Qt на совместимые. В поставке это обеспечивается тем, что
  `Qt6*.dll` лежат отдельными файлами рядом с `grdecl_viewer.exe`.
- Текст лицензии: https://www.gnu.org/licenses/lgpl-3.0.html
- Исходники Qt: https://download.qt.io/official_releases/qt/
- Копия текста LGPLv3 прикладывается установщиком в каталог `licenses\`.

## VTK

- Лицензия: **BSD 3-Clause**.
- Текст: https://vtk.org/license/
- Копия текста прикладывается установщиком в каталог `licenses\`.

## MSVC runtime

При поставке через `windeployqt --compiler-runtime` рядом кладутся
`vcruntime140.dll`, `vcruntime140_1.dll` и `msvcp140.dll`. Распространение
разрешено лицензией Visual Studio (redistributable files).

## Прочие

- CMake, компилятор и SDK в поставку не входят.
